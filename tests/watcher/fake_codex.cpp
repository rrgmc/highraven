#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QThread>

#include <cstdio>
#include <string>

using namespace Qt::StringLiterals;

// Stands in for `codex app-server`: a JSON message on each line. FAKE_CODEX_FOLDER is where it
// finds what hooks/list gives, in "hooks", and "hang" when it is not to answer. "tasks" there has
// its setting for the list of tasks, "true" or "false", and with "refuse" it takes no other. "limits"
// has the limits of the plan, and without it there is an error. It
// leaves at the end of its input, and like the real one drops what it has not answered by then.
int main(int argc, char *argv[])
{
    const QCoreApplication application(argc, argv);
    const QString folder = qEnvironmentVariable("FAKE_CODEX_FOLDER") + u'/';
    if (QCoreApplication::arguments().value(1) != "app-server"_L1)
        return 2;
    bool isReady = false;
    std::string line;
    for (int c = std::getchar(); c != EOF; c = std::getchar()) {
        if (c != '\n') {
            line += static_cast<char>(c);
            continue;
        }
        const QJsonObject message =
            QJsonDocument::fromJson(QByteArray::fromStdString(line)).object();
        line.clear();
        if (message["method"_L1] == "initialize"_L1) {
            std::fputs(R"({"id":1,"result":{"userAgent":"x"}})"
                       "\n",
                       stdout);
            isReady = true;
        } else if (message["method"_L1] == "hooks/list"_L1 && isReady) {
            if (QFile::exists(folder + u"hang"_s))
                QThread::sleep(600);
            QThread::msleep(100); // the end of the input would come first
            QFile record(folder + u"home"_s);
            if (record.open(QIODevice::WriteOnly))
                record.write(qgetenv("CODEX_HOME"));
            QFile hooks(folder + u"hooks"_s);
            const QByteArray list =
                hooks.open(QIODevice::ReadOnly) ? hooks.readAll() : QByteArray("[]");
            std::fputs(
                (R"({"id":2,"result":{"data":[{"cwd":"x","hooks":)" + list + "}]}}\n").constData(),
                stdout);
        } else if (message["method"_L1] == "config/read"_L1 && isReady) {
            QThread::msleep(100);
            QFile tasks(folder + u"tasks"_s);
            const QByteArray tools = tasks.open(QIODevice::ReadOnly)
                                         ? R"({"update_plan":{"enabled":)" + tasks.readAll() + "}}"
                                         : QByteArray("null");
            // The merged config does not have it.
            std::fputs((R"({"id":2,"result":{"config":{"tools":{}},"layers":[{"config":{"tools":)" +
                        tools + R"(}},{"config":null}]}})" + '\n')
                           .constData(),
                       stdout);
        } else if (message["method"_L1] == "account/rateLimits/read"_L1 && isReady) {
            QThread::msleep(100);
            QFile record(folder + u"home"_s);
            if (record.open(QIODevice::WriteOnly))
                record.write(qgetenv("CODEX_HOME"));
            QFile limits(folder + u"limits"_s);
            std::fputs(limits.open(QIODevice::ReadOnly)
                           ? (R"({"id":2,"result":)" + limits.readAll() + "}\n").constData()
                           : "{\"error\":{\"message\":\"someone@example.com is not signed in\"},"
                             "\"id\":2}\n",
                       stdout);
        } else if (message["method"_L1] == "config/value/write"_L1 && isReady) {
            QThread::msleep(100);
            const QJsonValue params = message["params"_L1];
            QFile tasks(folder + u"tasks"_s);
            if (QFile::exists(folder + u"refuse"_s) ||
                params["keyPath"_L1] != "tools.update_plan.enabled"_L1 ||
                !tasks.open(QIODevice::WriteOnly)) {
                std::fputs(R"({"error":{"code":-32603,"message":"the file is broken"},"id":2})"
                           "\n",
                           stdout);
            } else {
                tasks.write(params["value"_L1].toBool() ? "true" : "false");
                tasks.close();
                std::fputs(R"({"id":2,"result":{"status":"ok"}})"
                           "\n",
                           stdout);
            }
        }
        std::fflush(stdout);
    }
    return 0;
}
