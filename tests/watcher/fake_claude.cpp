#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QThread>

#include <cstdio>

using namespace Qt::StringLiterals;

// Stands in for `claude -p`. FAKE_CLAUDE_FOLDER is where it writes what it was given, as
// <process>.json, and where it looks for what to do: "answer", "error", "exit" or "hang".
// "hang" starts another one of it, as a tree that has to end as a whole. Asked for the usage of a
// plan, which `agy usage` does too, it looks for "usage-answer" and so on, and asked what the
// sessions do, for "agents-answer".
int main(int argc, char *argv[])
{
    const QCoreApplication application(argc, argv);
    const QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    const QString folder = environment.value(u"FAKE_CLAUDE_FOLDER"_s) + u'/';
    const QStringList arguments = QCoreApplication::arguments();
    const QString kind = arguments.contains(u"/usage"_s) || arguments.value(1) == "usage"_L1
                             ? u"usage-"_s
                         : arguments.value(1) == "agents"_L1 ? u"agents-"_s
                                                             : QString();
    const auto read = [&](const QString &name) {
        QFile file(folder + kind + name);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    };
    QFile in;
    QByteArray input;
    if (in.open(stdin, QIODevice::ReadOnly))
        input = in.readAll();

    const QString name = QString::number(QCoreApplication::applicationPid()) + u".json"_s;
    QFile record(folder + name + u".part"_s);
    if (!record.open(QIODevice::WriteOnly))
        return 9;
    QJsonObject variables;
    for (const QString &key : environment.keys())
        variables[key] = environment.value(key);
    record.write(QJsonDocument(QJsonObject{{"arguments"_L1, QJsonArray::fromStringList(
                                                                QCoreApplication::arguments())},
                                           {"input"_L1, QString::fromUtf8(input)},
                                           {"folder"_L1, QDir::currentPath()},
                                           {"environment"_L1, variables}})
                     .toJson());
    record.close();
    record.rename(folder + name);

    if (QFile::exists(folder + kind + u"hang"_s)) {
        if (!environment.contains(u"FAKE_CLAUDE_CHILD"_s)) {
            qputenv("FAKE_CLAUDE_CHILD", "1");
            QProcess child;
            child.start(QCoreApplication::applicationFilePath(), {});
            child.closeWriteChannel();
            QThread::sleep(600);
        }
        QThread::sleep(600);
    }
    while (QFile::exists(folder + kind + u"wait"_s))
        QThread::msleep(5);
    // An answer for one time only goes first.
    const QByteArray once = read(u"once"_s);
    QFile::remove(folder + kind + u"once"_s);
    const QByteArray answer = once.isEmpty() ? read(u"answer"_s) : once;
    std::fwrite(answer.constData(), 1, size_t(answer.size()), stdout);
    const QByteArray error = read(u"error"_s);
    std::fwrite(error.constData(), 1, size_t(error.size()), stderr);
    return read(u"exit"_s).toInt();
}
