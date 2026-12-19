// Stands in for highraven-reporter in the tests: it takes the events as Reporter does, and writes
// their numbers to "recorded" in the data folder. It ends when that folder holds "quit", or by
// itself after two minutes.
#include "platform/core/Console.h"
#include "platform/core/InstanceLock.h"
#include "platform/core/StartOptions.h"
#include "reporter/Intake.h"

#include <QCoreApplication>
#include <QFile>
#include <QProcessEnvironment>
#include <QTimer>

using namespace highraven;

namespace
{

class FileSink : public HandOverSink
{
public:
    explicit FileSink(const AppPaths &paths) : m_file(paths.root() + QStringLiteral("/recorded"))
    {
        if (!m_file.open(QIODevice::Append | QIODevice::Unbuffered))
            qFatal("cannot write");
    }

    void take(const HandOver &event) override
    {
        m_file.write(QByteArray::number(event.input[QStringLiteral("number")].toInt()) + '\n');
        intake->handled(event.id);
    }

    Intake *intake = nullptr;

private:
    QFile m_file;
};

} // namespace

int main(int argc, char *argv[])
{
    const QCoreApplication application(argc, argv);
    const StartOptions options = StartOptions::parse(programArguments(argc, argv));
    const AppPaths paths(options.dataFolder);
    InstanceLock lock(paths, App::Reporter);
    if (lock.take() != InstanceLock::Result::Taken)
        return 0;
    FileSink sink(paths);
    Intake intake(paths, sink, {.port = paths.ports().reporter});
    sink.intake = &intake;
    QString error;
    if (!intake.start(&error))
        return 1;

    // What came along from the session that the hook ran in.
    QFile variables(paths.root() + QStringLiteral("/variables"));
    if (variables.open(QIODevice::WriteOnly)) {
        for (const QString &name : QProcessEnvironment::systemEnvironment().keys())
            variables.write(name.toUtf8() + '\n');
        variables.close();
    }

    QTimer look;
    QObject::connect(&look, &QTimer::timeout, &application, [&] {
        if (QFile::exists(paths.root() + QStringLiteral("/quit")))
            QCoreApplication::quit();
    });
    look.start(50);
    QTimer::singleShot(120000, &application, &QCoreApplication::quit);
    return QCoreApplication::exec();
}
