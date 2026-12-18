// M0 stand-in for Reporter: takes hook input on loopback, answers 202 at once, empties the spool,
// and logs times only (never the input).
//   m0-listener --dir <state folder> [--port n] [--delay-ms n]
// Log, tab separated: arrived, via (http|spool), dup, id, event, label, created, main, read, bytes.
#include "platform.h"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#endif

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <set>
#include <thread>

namespace {
std::mutex mutex_;
std::set<std::string> seen;
std::string dir;

std::string field(const std::string &j, const std::string &name) {
    const std::string key = "\"" + name + "\":";
    size_t p = j.find(key); // our own fields come before the input
    if (p == std::string::npos)
        return {};
    p += key.size();
    const bool text = j[p] == '"';
    p += text ? 1 : 0;
    return j.substr(p, j.find_first_of(text ? "\"" : ",}", p) - p);
}

void record(const std::string &body, const char *via, std::int64_t at) {
    const std::lock_guard lock(mutex_);
    const std::string id = field(body, "id");
    const bool dup = !seen.insert(id).second;
    if (FILE *f = std::fopen((dir + "/log.tsv").c_str(), "ab")) {
        std::fprintf(f, "%lld\t%s\t%d\t%s\t%s\t%s\t%s\t%s\t%s\t%zu\n", static_cast<long long>(at), via, dup ? 1 : 0,
                     id.c_str(), field(body, "event").c_str(), field(body, "label").c_str(),
                     field(body, "created").c_str(), field(body, "main").c_str(), field(body, "read").c_str(),
                     body.size());
        std::fclose(f);
    }
}

void drain() {
    std::vector<std::filesystem::path> files;
    std::error_code ec;
    for (const auto &e : std::filesystem::directory_iterator(dir + "/spool", ec))
        if (e.path().extension() == ".json")
            files.push_back(e.path());
    std::sort(files.begin(), files.end());
    for (const auto &p : files) {
        std::ifstream in(p, std::ios::binary);
        if (!in)
            continue;
        const std::string body((std::istreambuf_iterator<char>(in)), {});
        in.close();
        record(body, "spool", platform::nowUs());
        std::filesystem::remove(p, ec);
    }
}

void serve(Socket s, const std::string &token, int delayMs) {
    std::string data;
    size_t head = std::string::npos, want = 0;
    char buf[65536];
    while (head == std::string::npos || data.size() < head + 4 + want) {
        const auto n = recv(s, buf, sizeof buf, 0);
        if (n <= 0)
            break;
        data.append(buf, static_cast<size_t>(n));
        if (head == std::string::npos && (head = data.find("\r\n\r\n")) != std::string::npos)
            if (const size_t p = data.find("Content-Length: "); p < head)
                want = std::strtoull(data.c_str() + p + 16, nullptr, 10);
    }
    const std::int64_t at = platform::nowUs();
    const bool whole = head != std::string::npos && data.size() >= head + 4 + want;
    const bool allowed = whole && data.find("Bearer " + token + "\r\n") < head;
    const bool stop = allowed && data.rfind("POST /stop ", 0) == 0;
    if (delayMs)
        std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
    const std::string answer = std::string("HTTP/1.1 ") + (allowed ? "202 Accepted" : "401 Unauthorized") +
                               "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
    send(s, answer.data(), static_cast<int>(answer.size()), 0);
    if (allowed && !stop)
        record(data.substr(head + 4), "http", at);
    platform::closeSocket(s);
    if (stop)
        std::_Exit(0);
}
} // namespace

int main(int argc, char **argv) {
    int port = 47632, delayMs = 0;
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string a = argv[i];
        if (a == "--dir") dir = argv[i + 1];
        else if (a == "--port") port = std::atoi(argv[i + 1]);
        else if (a == "--delay-ms") delayMs = std::atoi(argv[i + 1]);
    }
    if (dir.empty())
        return 2;
    platform::surviveTerm();
    platform::socketInit();
    platform::makeDirs(dir + "/spool");
    platform::makeDirs(dir + "/witness");
    const Socket l = static_cast<Socket>(socket(AF_INET, SOCK_STREAM, 0));
    const int one = 1;
#ifdef _WIN32
    setsockopt(l, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char *>(&one), sizeof one);
#else
    setsockopt(l, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
#endif
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(static_cast<unsigned short>(port));
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(l, reinterpret_cast<sockaddr *>(&a), sizeof a) != 0 || listen(l, 128) != 0)
        return 0; // another one runs
    const std::string token = platform::randomId();
    if (FILE *f = std::fopen((dir + "/listener.tmp").c_str(), "wb")) {
        std::fprintf(f, "%d %s\n", port, token.c_str());
        std::fclose(f);
        platform::renameFile(dir + "/listener.tmp", dir + "/listener");
    }
    std::thread([] {
        for (;;) {
            drain();
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
    }).detach();
    for (;;) {
        const Socket s = static_cast<Socket>(accept(l, nullptr, nullptr));
        if (s != kNoSocket)
            std::thread(serve, s, token, delayMs).detach();
    }
}
