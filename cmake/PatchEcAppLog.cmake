# Patches ecapplog-cpp 7b6936c so it builds cleanly with GCC/Clang and passes ThreadSanitizer:
# 1. Remove invalid `Client::` qualification on the `Client::Impl` constructor (rejected by GCC/Clang).
# 2. Make `_isRunning` atomic so `close()` does not race with the worker thread.

set(file "${CMAKE_CURRENT_SOURCE_DIR}/src/Client.cpp")
file(READ "${file}" content)

string(REPLACE
    "\tClient::Impl(const std::string& appName, const std::string& address, uint16_t port) :"
    "\tImpl(const std::string& appName, const std::string& address, uint16_t port) :"
    content "${content}")

string(REPLACE
    "#include <thread>"
    "#include <atomic>\n#include <thread>"
    content "${content}")

string(REPLACE
    "\tbool _isOpen, _isRunning;"
    "\tbool _isOpen;\n\tstd::atomic<bool> _isRunning;"
    content "${content}")

file(WRITE "${file}" "${content}")
