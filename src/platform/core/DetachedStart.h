#pragma once

#include <QString>
#include <QStringList>

namespace highraven
{

// Starts a program that outlives this one and the session it may run in: with no console and no
// standard streams, in `folder`, and without the session's variables. On Windows the desktop shell
// becomes its parent, or the session's job would end it (docs/platforms.md, "Processes that outlive
// the hook"). The hook has a copy of its own, without Qt.
bool startDetached(const QString &program, const QStringList &arguments, const QString &folder,
                   QString *error = nullptr);

} // namespace highraven
