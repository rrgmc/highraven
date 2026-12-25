#pragma once

#include "watcher/AgentHooks.h"

#include <QString>

namespace highraven
{

// Our status line in the settings of Antigravity's command line, which is how that says when an
// approval is open (docs/antigravity.md, "The status line"). There is one status line, so one of
// the user's own stays, and then ours is not there.
class AntigravityStatusLine
{
public:
    // `configFolder` is the one of the hooks. The settings are beside it.
    AntigravityStatusLine(const QString &configFolder, const AgentHooks::Setup &setup);

    // The settings, whether they are there or not. Empty where the command line was never used.
    QString file() const { return m_file; }

    // Puts it in, or right. It changes nothing where there is another, or no command line.
    FileChange install() const;
    // Takes ours out.
    FileChange uninstall() const;
    // Whether install() would change something. Not for settings that cannot be read.
    bool isOutdated() const;

private:
    std::optional<QByteArray> installed(const QByteArray &text, QString *error) const;
    std::optional<QByteArray> uninstalled(const QByteArray &text, QString *error) const;

    QString m_file;
    AgentHooks::Setup m_setup;
};

} // namespace highraven
