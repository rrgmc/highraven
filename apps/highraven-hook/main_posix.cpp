#include "hook.h"

int main(int argc, char *argv[])
{
    runHook(std::vector<std::string>(argv + (argc > 0 ? 1 : 0), argv + argc));
    return 0; // always: exit code 2 would block the session
}
