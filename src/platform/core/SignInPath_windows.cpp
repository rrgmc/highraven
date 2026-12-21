#include "platform/core/SignInPath.h"

#include <windows.h>

#include <userenv.h>

#include <cwchar>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// The PATH that the system would give a new sign-in of this user, from the registry, or empty.
QString signInPath()
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY | TOKEN_DUPLICATE | TOKEN_IMPERSONATE,
                          &token))
        return {};
    void *block = nullptr;
    const BOOL made = CreateEnvironmentBlock(&block, token, FALSE); // FALSE: not this one's
    CloseHandle(token);
    if (!made)
        return {};
    QString path;
    for (auto *entry = static_cast<const wchar_t *>(block); *entry;
         entry += std::wcslen(entry) + 1) {
        const QString text = QString::fromWCharArray(entry);
        if (text.startsWith("PATH="_L1, Qt::CaseInsensitive)) {
            path = text.mid(5);
            break;
        }
    }
    DestroyEnvironmentBlock(block);
    return path;
}

} // namespace

QString withSignInPath(const QString &current)
{
    return mergedPath(current, signInPath(), u';', Qt::CaseInsensitive);
}

} // namespace highraven
