#include "platform/core/ServiceControl.h"

#include <QCryptographicHash>
#include <QtEndian>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

QString quoted(const QString &text)
{
    // One backslash before the closing quote would make it a character of the text.
    return u'"' + text + (text.endsWith(u'\\') ? u"\\\""_s : u"\""_s);
}

} // namespace

QString serviceCommand(const QString &program, const QStringList &arguments)
{
    QString command = quoted(QString(program).replace(u'/', u'\\'));
    for (const QString &argument : arguments)
        command += u' ' + (argument.contains(u' ') ? quoted(argument) : argument);
    return command;
}

QString collectorServiceName(const AppPaths &paths)
{
    const QString name = u"HighRavenCollector"_s;
    // The mark of its folder, as in the names that the whole computer shares.
    return paths.isTest() ? name + u'-' + paths.socketName(App::Collector).section(u'-', -1) : name;
}

QString serviceAccount(const QString &service)
{
    return u"NT SERVICE\\"_s + service;
}

QString serviceAccountSid(const QString &service)
{
    // The SHA-1 of the name in capitals and UTF-16, as five numbers.
    const QString name = service.toUpper();
    QByteArray bytes;
    for (const QChar character : name) {
        bytes += static_cast<char>(character.cell());
        bytes += static_cast<char>(character.row());
    }
    const QByteArray hash = QCryptographicHash::hash(bytes, QCryptographicHash::Sha1);
    QString sid = u"S-1-5-80"_s;
    for (qsizetype at = 0; at < hash.size(); at += 4)
        sid += u'-' + QString::number(qFromLittleEndian<quint32>(hash.constData() + at));
    return sid;
}

} // namespace highraven
