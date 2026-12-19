#pragma once

#include "platform/core/Autostart.h"

#include <QStringList>

#include <chrono>
#include <functional>

namespace highraven
{

// macOS: a LaunchAgent of the user. launchd starts it at logon, and again after a crash, but not
// after an orderly end: so stopping it lasts, and a program that finds another copy running ends
// with 0 (docs/platforms.md, "Starting at logon").
class LaunchAgentAutostart : public Autostart
{
public:
    struct Answer {
        bool succeeded = false;
        QString output;
    };
    // Runs launchctl with these arguments.
    using Launchctl = std::function<Answer(const QStringList &arguments)>;

    struct Options {
        QString folder; // ~/Library/LaunchAgents
        QString home;
        uint user = 0;
        std::chrono::milliseconds patience{5000}; // for a job that is ending
    };

    LaunchAgentAutostart(AutostartEntry entry, Options options, Launchctl launchctl);

    State state() const override;
    // On also tells launchd now, which starts the program at once. A copy that runs already makes
    // it end again, or gives way to it.
    bool setOn(bool on, QString *error) override;

    QString file() const;
    QByteArray plist() const;

private:
    QString domain() const;
    QString job() const;
    QString programArguments() const;
    bool endJob();

    const AutostartEntry m_entry;
    const Options m_options;
    const Launchctl m_launchctl;
};

} // namespace highraven
