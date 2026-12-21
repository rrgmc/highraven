#pragma once

#include <QChar>
#include <QString>

namespace highraven
{

// `current`, a PATH, followed by the folders that the PATH of a new sign-in has and it lacks. On
// Windows a program started at sign-in keeps the environment of then, so a program installed later,
// such as git or claude, would not be found on its PATH (docs/platforms.md, "From the Qt 6 guide").
// What `current` has stays first, so nothing that is found now changes. Elsewhere `current` itself.
QString withSignInPath(const QString &current);

// `current` followed by the folders of `fresh` that it lacks. Empty folders are left out, and a
// closing slash does not make a folder another one.
QString mergedPath(const QString &current, const QString &fresh, QChar separator,
                   Qt::CaseSensitivity sensitivity);

} // namespace highraven
