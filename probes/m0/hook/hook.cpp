// M0 hook probe: hands its stdin to the listener on loopback, or spools it.
//   m0-hook --dir <state folder> --event <name> [--label x] [--spool-first] [--witness] [--start <listener>]
// Never writes to stdout, always exits 0.
#include "platform.h"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#endif

#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
constexpr std::int64_t kBudgetUs = 200000;

bool writeFile(const std::string &path, const std::string &data) {
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f)
        return false;
    const bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
    return std::fclose(f) == 0 && ok;
}

bool waitFor(Socket s, bool write, std::int64_t deadline) {
    const std::int64_t left = deadline - platform::nowUs();
    if (left <= 0)
        return false;
    fd_set want, bad;
    FD_ZERO(&want);
    FD_ZERO(&bad);
    FD_SET(s, &want);
    FD_SET(s, &bad);
    timeval t{};
    t.tv_usec = static_cast<decltype(t.tv_usec)>(left);
    const int n = select(static_cast<int>(s) + 1, write ? nullptr : &want, write ? &want : nullptr, &bad, &t);
    return n > 0 && FD_ISSET(s, &want);
}

// True only when the listener answered 202 in time.
bool post(int port, const std::string &token, const std::string &body, std::int64_t deadline) {
    platform::socketInit();
    const Socket s = static_cast<Socket>(socket(AF_INET, SOCK_STREAM, 0));
    if (s == kNoSocket)
        return false;
    platform::setNonBlocking(s, true);
    platform::failFastOnRefusal(s);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(static_cast<unsigned short>(port));
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    bool ok = connect(s, reinterpret_cast<sockaddr *>(&a), sizeof a) == 0 || platform::connectPending();
    ok = ok && waitFor(s, true, deadline);
    int err = 0;
    socklen_t len = sizeof err;
    ok = ok && getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char *>(&err), &len) == 0 && err == 0;
    const std::string req = "POST /hook HTTP/1.1\r\nHost: 127.0.0.1\r\nAuthorization: Bearer " + token +
                            "\r\nContent-Length: " + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
    for (size_t done = 0; ok && done < req.size();) {
        const auto n = send(s, req.data() + done, static_cast<int>(req.size() - done), 0);
        if (n > 0)
            done += static_cast<size_t>(n);
        else
            ok = platform::wouldBlock() && waitFor(s, true, deadline);
    }
    std::string answer;
    while (ok && answer.size() < 12) {
        char buf[256];
        ok = waitFor(s, false, deadline);
        const auto n = ok ? recv(s, buf, sizeof buf, 0) : 0;
        if (n <= 0)
            ok = false;
        else
            answer.append(buf, static_cast<size_t>(n));
    }
    platform::closeSocket(s);
    return ok && answer.compare(9, 3, "202") == 0;
}

// At most one start a minute: the file with the time is renamed into place.
bool mayStart(const std::string &dir) {
    const std::string mark = dir + "/started-at";
    if (FILE *f = std::fopen(mark.c_str(), "rb")) {
        char buf[32]{};
        const size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        std::fclose(f);
        if (n > 0 && platform::nowUs() - std::atoll(buf) < 60000000)
            return false;
    }
    const std::string tmp = mark + "." + platform::randomId();
    return writeFile(tmp, std::to_string(platform::nowUs())) && platform::renameFile(tmp, mark);
}
} // namespace

int main(int argc, char **argv) {
    const std::int64_t mainUs = platform::nowUs();
    platform::surviveTerm();
    std::string dir, event, label, start;
    bool spoolFirst = false, witness = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const auto next = [&] { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
        if (a == "--dir") dir = next();
        else if (a == "--event") event = next();
        else if (a == "--label") label = next();
        else if (a == "--start") start = next();
        else if (a == "--spool-first") spoolFirst = true;
        else if (a == "--witness") witness = true;
    }
    const std::string id = platform::randomId();
    if (witness) // shows a hook that started and was then killed
        writeFile(dir + "/witness/" + event + "." + id, "");
    const std::string input = platform::readStdin();
    const std::int64_t readUs = platform::nowUs();

    const std::string body = "{\"id\":\"" + id + "\",\"event\":\"" + event + "\",\"label\":\"" + label +
                             "\",\"created\":" + std::to_string(platform::processStartUs()) +
                             ",\"main\":" + std::to_string(mainUs) + ",\"read\":" + std::to_string(readUs) +
                             ",\"input\":" + (input.empty() ? "null" : input) + "}";
    char order[24];
    std::snprintf(order, sizeof order, "%020lld", static_cast<long long>(mainUs));
    const std::string spooled = dir + "/spool/" + order + "-" + id + ".json";
    const auto spool = [&] {
        const std::string tmp = spooled + ".tmp";
        return writeFile(tmp, body) && platform::renameFile(tmp, spooled);
    };
    const bool already = spoolFirst && spool();

    int port = 0;
    char token[65]{};
    if (FILE *f = std::fopen((dir + "/listener").c_str(), "rb")) {
        if (std::fscanf(f, "%d %64s", &port, token) != 2)
            port = 0;
        std::fclose(f);
    }
    if (port && post(port, token, body, platform::nowUs() + kBudgetUs)) {
        if (already)
            std::remove(spooled.c_str());
        return 0;
    }
    if (!already && !spool())
        std::fprintf(stderr, "m0-hook: cannot spool\n");
    if (!start.empty() && mayStart(dir))
        platform::startDetached(start, {"--dir", dir});
    return 0;
}
