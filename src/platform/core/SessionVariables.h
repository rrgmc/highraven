#pragma once

#include <QProcessEnvironment>

namespace highraven
{

// This process's environment without what belongs to the agent's session that it may have been
// started from: Reporter serves every session, and a variable can name one account's key or folder.
// The hook takes out the same ones (hookIsSessionVariable() in hook/HookSystem.h).
QProcessEnvironment environmentWithoutSession();

} // namespace highraven
