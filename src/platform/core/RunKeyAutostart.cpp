#include "platform/core/RunKeyAutostart.h"

namespace highraven
{

const QString RunKeyAutostart::kRunKey =
    QStringLiteral("Software\\Microsoft\\Windows\\CurrentVersion\\Run");
const QString RunKeyAutostart::kApprovedKey =
    QStringLiteral("Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run");

RunKeyAutostart::RunKeyAutostart(AutostartEntry entry, std::unique_ptr<UserRegistry> registry)
    : m_entry(std::move(entry)), m_registry(std::move(registry))
{
}

QString RunKeyAutostart::command() const
{
    QString result = u'"' + QString(m_entry.program).replace(u'/', u'\\') + u'"';
    for (const QString &argument : m_entry.arguments)
        result += u' ' + argument;
    return result;
}

Autostart::State RunKeyAutostart::state() const
{
    const QString value = m_registry->text(kRunKey, m_entry.name);
    if (value.isEmpty())
        return State::Off;
    if (value.compare(command(), Qt::CaseInsensitive) != 0)
        return State::Other;
    // 12 bytes, the first of which is odd for an entry that was turned off.
    const QByteArray approved = m_registry->binary(kApprovedKey, m_entry.name);
    return !approved.isEmpty() && (approved.at(0) & 1) ? State::Refused : State::On;
}

bool RunKeyAutostart::setOn(bool on, QString *error)
{
    if (!m_registry->remove(kApprovedKey, m_entry.name, error))
        return false;
    return on ? m_registry->setText(kRunKey, m_entry.name, command(), error)
              : m_registry->remove(kRunKey, m_entry.name, error);
}

} // namespace highraven
