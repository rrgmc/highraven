#include "watcher/CodexServer.h"

#include "platform/core/ChildProcess.h"
#include "platform/core/SystemFolders.h"
#include "watcher/AgentProgram.h"
#include "watcher/CodexHooks.h"

#include <highraven/Version.h>

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// It answers in a tenth of a second; its first start after an update takes longer.
constexpr auto kAskTime = 10s;

QByteArray message(const QJsonObject &json)
{
    return QJsonDocument(json).toJson(QJsonDocument::Compact) + '\n';
}

} // namespace

std::optional<ChildCommand> codexQuestion(const QString &folder, const QString &method,
                                          const QJsonObject &params,
                                          const QProcessEnvironment &environment, QString *error)
{
    const QString program = findProgram(codexNames(), codexPlaces(environment), environment);
    if (program.isEmpty()) {
        *error = u"codex was not found"_s;
        return std::nullopt;
    }
    auto command = programCommand(program, {u"app-server"_s}, environment, error);
    if (!command)
        return std::nullopt;
    command->environment = environment;
    // Trust belongs to the file's path as Codex writes it, so its usual folder is not named.
    if (QFileInfo(folder) == QFileInfo(homeFolder() + u"/.codex"_s))
        command->environment->remove(u"CODEX_HOME"_s);
    else
        command->environment->insert(u"CODEX_HOME"_s, QDir::toNativeSeparators(folder));
    const QJsonObject client{{"name"_L1, "highraven"_L1},
                             {"title"_L1, "High Raven"_L1},
                             {"version"_L1, QLatin1StringView(kVersion)}};
    command->input = message({{"id"_L1, 1},
                              {"method"_L1, "initialize"_L1},
                              {"params"_L1, QJsonObject{{"clientInfo"_L1, client}}}}) +
                     message({{"method"_L1, "initialized"_L1}}) +
                     message({{"id"_L1, 2}, {"method"_L1, method}, {"params"_L1, params}});
    // It leaves at the end of its input, answered or not. An error has the ID at its end.
    command->inputUntil = R"("id":2)";
    command->folder = folder;
    command->limit = kAskTime;
    return command;
}

std::optional<QJsonObject> codexAnswer(const QByteArray &output, QString *error)
{
    const QList<QByteArray> lines = output.split('\n');
    for (const QByteArray &line : lines) {
        const QJsonObject answer = QJsonDocument::fromJson(line).object();
        if (answer.value("id"_L1).toInteger() != 2)
            continue;
        if (const QJsonValue found = answer.value("result"_L1); found.isObject())
            return found.toObject();
        const QString why = answer["error"_L1]["message"_L1].toString().section(u'\n', 0, 0);
        *error = why.isEmpty() ? u"codex gave no answer that is known"_s : why.left(300);
        return std::nullopt;
    }
    *error = u"codex did not answer"_s;
    return std::nullopt;
}

std::optional<QJsonObject> askCodex(const QString &folder, const QString &method,
                                    const QJsonObject &params,
                                    const QProcessEnvironment &environment, QString *error)
{
    const auto command = codexQuestion(folder, method, params, environment, error);
    if (!command)
        return std::nullopt;
    const ChildResult result = runChild(*command);
    auto answer = codexAnswer(result.output, error);
    if (!answer && result.end == ChildResult::End::TimedOut)
        *error = u"codex took too long to answer"_s;
    return answer;
}

std::optional<bool> codexKeepsTasks(const QString &folder, const QProcessEnvironment &environment,
                                    QString *error)
{
    // The merged config leaves this setting out. The layers have it, the strongest first.
    const auto config =
        askCodex(folder, u"config/read"_s, {{"includeLayers"_L1, true}}, environment, error);
    if (!config)
        return std::nullopt;
    const QJsonValue layers = config->value("layers"_L1);
    if (!layers.isArray()) {
        *error = u"codex gave no answer that is known"_s;
        return std::nullopt;
    }
    const QJsonArray all = layers.toArray();
    for (const QJsonValue &layer : all) {
        const QJsonValue on = layer["config"_L1]["tools"_L1]["update_plan"_L1]["enabled"_L1];
        if (on.isBool())
            return on.toBool();
    }
    return false;
}

bool setCodexKeepsTasks(const QString &folder, bool on, const QProcessEnvironment &environment,
                        QString *error)
{
    return askCodex(folder, u"config/value/write"_s,
                    {{"keyPath"_L1, "tools.update_plan.enabled"_L1},
                     {"value"_L1, on},
                     {"mergeStrategy"_L1, "replace"_L1}},
                    environment, error)
        .has_value();
}

} // namespace highraven
