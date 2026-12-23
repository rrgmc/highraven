#include "platform/core/RunKeyAutostart.h"

#include <algorithm>

namespace highraven
{

namespace
{

// As the C runtime reads a command line. A plain argument stays as it is, as in the entries that
// are there already.
QString quoted(const QString &argument)
{
    static const QString special = QStringLiteral(" \t\"");
    const auto isSpecial = [](QChar c) { return special.contains(c); };
    if (!argument.isEmpty() && std::ranges::none_of(argument, isSpecial))
        return argument;
    QString result(u'"');
    qsizetype slashes = 0;
    for (const QChar c : argument) {
        // Slashes count twice only before a quote.
        if (c == u'"')
            result += QString(slashes + 1, u'\\');
        slashes = c == u'\\' ? slashes + 1 : 0;
        result += c;
    }
    return result + QString(slashes, u'\\') + u'"';
}

} // namespace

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
        result += u' ' + quoted(argument);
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
