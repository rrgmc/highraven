// Fills a test collector with invented sessions, in every state, to look at in the UI:
//
//   highraven-collector run --data <a scratch folder>
//   highraven_seed <the same folder> [<how many more sessions>]
//   highraven --data <the same folder>
//
// It sends them as the collector's owner (secure/OwnerClient.h). It refuses the user's own folder,
// whose database would keep the sessions.
#include "SampleSessions.h"
#include "platform/core/AppPaths.h"

#include "support/AskCollector.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonArray>

#include <cstdio>

using namespace highraven;

namespace
{

int fail(const QString &message)
{
    std::fprintf(stderr, "%s\n", qPrintable(message));
    return 1;
}

// Gives what is wrong, or nothing.
QString post(const AppPaths &paths, const QList<Event> &events)
{
    QJsonArray array;
    for (const Event &event : events)
        array.append(event.toJson());
    const PinnedAnswer answer =
        testing::askCollector(paths, "POST", "/events", {{"events", array}});
    const QJsonObject json = answer.json().value_or(QJsonObject());
    if (answer.result != PinnedAnswer::Result::Answered)
        return answer.error;
    if (answer.status != 200)
        return json.value("message").toString();
    return json.value("refused").toArray().isEmpty() ? QString()
                                                     : QStringLiteral("some events were refused");
}

} // namespace

int main(int argc, char *argv[])
{
    const QCoreApplication application(argc, argv);
    const QStringList arguments = QCoreApplication::arguments();
    if (arguments.size() < 2 || arguments.size() > 3)
        return fail(QStringLiteral("usage: highraven_seed <data folder> [<more sessions>]"));

    const AppPaths paths(arguments.at(1));
    const QFileInfo folder(paths.dataFolder(App::Collector));
    if (!folder.exists()) // first: to Qt two folders that are not there are the same
        return fail(
            QStringLiteral("there is no collector in this folder: %1").arg(folder.filePath()));
    if (folder == QFileInfo(AppPaths(QString()).dataFolder(App::Collector)))
        return fail(QStringLiteral("this is your own data folder: use a scratch one"));

    const Time now =
        std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now());
    QList<Event> events = samples::events(now);
    if (arguments.size() == 3)
        events += samples::manyEvents(arguments.at(2).toInt(), now);

    constexpr qsizetype batch = 500;
    for (qsizetype at = 0; at < events.size(); at += batch) {
        const QString error = post(paths, events.mid(at, batch));
        if (!error.isEmpty())
            return fail(error);
    }
    for (const QString &account : samples::kAccounts) {
        const PinnedAnswer answer = testing::askCollector(
            paths, "PUT", "/accounts/" + account.toLatin1() + "/name", {{"name", account}});
        if (answer.result != PinnedAnswer::Result::Answered || answer.status != 204)
            return fail(QStringLiteral("the account %1 got no name").arg(account));
    }
    std::printf("%d events\n", int(events.size()));
    return 0;
}
