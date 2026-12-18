// M0: runs a program the way the hook starts Reporter, with Explorer as its parent, or says where this one stands.
//   m0-outside <program> [args]     m0-outside --where <file>
#include "platform.h"
#include <windows.h>
#include <appmodel.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

int main(int argc, char **argv) {
    if (argc == 3 && !std::strcmp(argv[1], "--where")) {
        wchar_t name[256] = L"(none)";
        UINT32 n = 256;
        const LONG r = GetCurrentPackageFullName(&n, name);
        BOOL job = FALSE;
        IsProcessInJob(GetCurrentProcess(), nullptr, &job);
        if (FILE *f = std::fopen(argv[2], "ab")) {
            std::fprintf(f, "package: %ls, in a job: %d\n", r == ERROR_SUCCESS ? name : L"(none)", job);
            // What this process sees of what another one made.
            const auto file = [&](const char *var) {
                const std::string path = std::string(std::getenv(var)) + (std::strcmp(var, "LOCALAPPDATA") ? "/." : "/") + "highraven-m0-inside/file";
                std::fprintf(f, "  %s: %s\n", path.c_str(), GetFileAttributesA(path.c_str()) == INVALID_FILE_ATTRIBUTES ? "not there" : "there");
            };
            file("LOCALAPPDATA");
            file("USERPROFILE");
            HKEY k = nullptr;
            std::fprintf(f, "  HKCU/Software/highraven-m0-inside: %s\n",
                         RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\highraven-m0-inside", 0, KEY_READ, &k) ? "not there" : "there");
            std::fclose(f);
        }
        return 0;
    }
    if (argc == 4 && !std::strcmp(argv[1], "--put")) { // --put <file under AppData/Local> <text>
        const std::string path = std::string(std::getenv("LOCALAPPDATA")) + "/" + argv[2];
        platform::makeDirs(path.substr(0, path.find_last_of('/')));
        if (FILE *f = std::fopen(path.c_str(), "wb")) {
            std::fputs(argv[3], f);
            std::fclose(f);
        }
        return 0;
    }
    if (argc >= 4 && !std::strcmp(argv[1], "--get")) { // --get <report> <files under AppData/Local>
        std::string out;
        for (int i = 3; i < argc; ++i) {
            char text[64] = "(not there)";
            if (FILE *f = std::fopen((std::string(std::getenv("LOCALAPPDATA")) + "/" + argv[i]).c_str(), "rb")) {
                text[std::fread(text, 1, sizeof text - 1, f)] = 0;
                std::fclose(f);
            }
            out += std::string("  ") + argv[i] + ": " + text + "\n";
        }
        const std::string tmp = std::string(argv[2]) + ".tmp";
        if (FILE *f = std::fopen(tmp.c_str(), "wb")) {
            std::fputs(out.c_str(), f);
            std::fclose(f);
        }
        platform::renameFile(tmp, argv[2]);
        return 0;
    }
    return argc > 1 && platform::startDetached(argv[1], {argv + 2, argv + argc}) ? 0 : 1;
}
