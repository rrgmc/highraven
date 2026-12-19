#include "platform/core/LaunchAgentAutostart.h"

#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QThread>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr unsigned long kPauseMs = 100;

} // namespace

LaunchAgentAutostart::LaunchAgentAutostart(AutostartEntry entry, Options options,
                                           Launchctl launchctl)
    : m_entry(std::move(entry)), m_options(std::move(options)), m_launchctl(std::move(launchctl))
{
}

QString LaunchAgentAutostart::file() const
{
    return m_options.folder + u'/' + m_entry.id + u".plist"_s;
}

QString LaunchAgentAutostart::domain() const
{
    return u"gui/%1"_s.arg(m_options.user);
}

QString LaunchAgentAutostart::job() const
{
    return domain() + u'/' + m_entry.id;
}

QString LaunchAgentAutostart::programArguments() const
{
    QStringList lines{u"\t\t<string>%1</string>"_s.arg(m_entry.program.toHtmlEscaped())};
    for (const QString &argument : m_entry.arguments)
        lines << u"\t\t<string>%1</string>"_s.arg(argument.toHtmlEscaped());
    return lines.join(u'\n');
}

QByteArray LaunchAgentAutostart::plist() const
{
    // launchd's own PATH has neither Homebrew's folders nor ~/.local/bin, where claude and git may
    // be.
    const QString path = m_options.home + u"/.local/bin:/opt/homebrew/bin:/usr/local/bin:"
                                          "/usr/bin:/bin:/usr/sbin:/sbin"_s;
    return uR"(<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>Label</key>
	<string>%1</string>
	<key>ProgramArguments</key>
	<array>
%2
	</array>
	<key>RunAtLoad</key>
	<true/>
	<key>KeepAlive</key>
	<dict>
		<key>SuccessfulExit</key>
		<false/>
	</dict>
	<key>LimitLoadToSessionType</key>
	<string>Aqua</string>
	<key>ProcessType</key>
	<string>Interactive</string>
	<key>EnvironmentVariables</key>
	<dict>
		<key>PATH</key>
		<string>%3</string>
	</dict>
</dict>
</plist>
)"_s.arg(m_entry.id.toHtmlEscaped(), programArguments(), path.toHtmlEscaped())
        .toUtf8();
}

Autostart::State LaunchAgentAutostart::state() const
{
    QFile file(this->file());
    if (!file.open(QIODevice::ReadOnly))
        return State::Off;
    const QByteArray wanted = "<array>\n" + programArguments().toUtf8() + "\n\t</array>";
    if (!file.readAll().contains(wanted))
        return State::Other;
    // Lines such as: "com.example.job" => disabled
    const Answer disabled = m_launchctl({u"print-disabled"_s, domain()});
    const QStringList lines = disabled.output.split(u'\n');
    for (const QString &line : lines) {
        if (line.contains(u'"' + m_entry.id + u'"') &&
            (line.contains("=> disabled"_L1) || line.contains("=> true"_L1)))
            return State::Refused;
    }
    return State::On;
}

// Takes the job from launchd, unless it runs: that would end the very program that asks, or the one
// that the user goes on using. What runs goes on until it ends or the user signs out.
bool LaunchAgentAutostart::endJob()
{
    const Answer answer = m_launchctl({u"print"_s, job()});
    if (!answer.succeeded)
        return true;
    if (answer.output.contains("pid = "_L1))
        return false;
    m_launchctl({u"bootout"_s, job()});
    // It answers before the job is gone, and a bootstrap right after it fails.
    const QDeadlineTimer deadline(m_options.patience);
    while (m_launchctl({u"print"_s, job()}).succeeded) {
        if (deadline.hasExpired())
            return false;
        QThread::msleep(kPauseMs);
    }
    return true;
}

bool LaunchAgentAutostart::setOn(bool on, QString *error)
{
    const auto fail = [error](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    if (!on) {
        QFile file(this->file());
        if (file.exists() && !file.remove())
            return fail(u"%1: %2"_s.arg(file.fileName(), file.errorString()));
        endJob();
        return true;
    }
    if (!QDir().mkpath(m_options.folder))
        return fail(u"%1 cannot be made"_s.arg(m_options.folder));
    QSaveFile file(this->file());
    if (!file.open(QIODevice::WriteOnly) || file.write(plist()) < 0 || !file.commit())
        return fail(u"%1: %2"_s.arg(file.fileName(), file.errorString()));
    m_launchctl({u"enable"_s, job()});
    if (!endJob())
        return true; // it runs, and the new file counts from the next logon on
    const QDeadlineTimer deadline(m_options.patience);
    while (true) {
        const Answer answer = m_launchctl({u"bootstrap"_s, domain(), file.fileName()});
        if (answer.succeeded)
            return true;
        if (deadline.hasExpired())
            return fail(u"launchctl bootstrap: %1"_s.arg(answer.output.trimmed()));
        QThread::msleep(kPauseMs);
    }
}

} // namespace highraven
