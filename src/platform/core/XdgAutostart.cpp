#include "platform/core/XdgAutostart.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// Quoted, with what has a meaning inside quotes escaped, and "%" doubled.
QString quoted(QString text)
{
    // The first is for the string of the file, the second for the quotes in it.
    text.replace(u"\\"_s, u"\\\\\\\\"_s);
    for (const QChar c : {u'"', u'`', u'$'})
        text.replace(c, u"\\\\"_s + c);
    text.replace(u'%', u"%%"_s);
    return u'"' + text + u'"';
}

// A line break would begin another line of the file, such as a second Exec.
bool hasControl(const QString &text)
{
    return std::ranges::any_of(text, [](QChar c) { return c.category() == QChar::Other_Control; });
}

} // namespace

XdgAutostart::XdgAutostart(AutostartEntry entry, const QString &folder)
    : m_entry(std::move(entry)), m_file(folder + u'/' + m_entry.id + u".desktop"_s)
{
}

QString XdgAutostart::command() const
{
    // A plain one stays as it is, as in the files that are there already.
    static const QRegularExpression plain(
        QRegularExpression::anchoredPattern(u"[A-Za-z0-9_./:=@,+-]+"_s));
    QString result = quoted(m_entry.program);
    for (const QString &argument : m_entry.arguments)
        result += u' ' + (plain.match(argument).hasMatch() ? argument : quoted(argument));
    return result;
}

Autostart::State XdgAutostart::state() const
{
    QFile file(m_file);
    if (!file.open(QIODevice::ReadOnly))
        return State::Off;
    const QStringList lines = QString::fromUtf8(file.readAll()).split(u'\n');
    if (lines.contains("Hidden=true"_L1) || lines.contains("X-GNOME-Autostart-enabled=false"_L1))
        return State::Refused;
    return lines.contains(u"Exec="_s + command()) ? State::On : State::Other;
}

bool XdgAutostart::setOn(bool on, QString *error)
{
    const auto fail = [&](const QString &why) {
        if (error)
            *error = u"%1: %2"_s.arg(m_file, why);
        return false;
    };
    if (!on) {
        QFile file(m_file);
        return !file.exists() || file.remove() || fail(file.errorString());
    }
    if (hasControl(m_entry.name) || hasControl(command()))
        return fail(u"the program's path has a line break or another control character"_s);
    const QString folder = QFileInfo(m_file).path();
    if (!QDir().mkpath(folder))
        return fail(u"the folder cannot be made"_s);
    QSaveFile file(m_file);
    if (!file.open(QIODevice::WriteOnly))
        return fail(file.errorString());
    file.write(u"[Desktop Entry]\nType=Application\nName=%1\nExec=%2\nTerminal=false\n"_s
                   .arg(m_entry.name, command())
                   .toUtf8());
    return file.commit() || fail(file.errorString());
}

} // namespace highraven
