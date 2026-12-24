#pragma once

#include "platform/core/ChildProcess.h"

#include <QJsonObject>
#include <QProcessEnvironment>
#include <QString>

#include <optional>

namespace highraven
{

// Asks `codex app-server` one thing about a config folder, within a limit, and gives its result.
// Nothing, with a reason, when it cannot be asked or says no. `environment` says where to find the
// program. In a folder that Codex has not used yet it leaves files of its own.
std::optional<QJsonObject> askCodex(const QString &folder, const QString &method,
                                    const QJsonObject &params,
                                    const QProcessEnvironment &environment, QString *error);

// The same in two steps, for a caller that does not wait: the command, whose folder and limit it may
// change, and what its output says.
std::optional<ChildCommand> codexQuestion(const QString &folder, const QString &method,
                                          const QJsonObject &params,
                                          const QProcessEnvironment &environment, QString *error);
std::optional<QJsonObject> codexAnswer(const QByteArray &output, QString *error);

// Codex keeps a list of its tasks only when its config.toml says so (docs/codex.md, "The list of
// tasks"). It reads and writes that file itself, so nothing else in it is touched.
std::optional<bool> codexKeepsTasks(const QString &folder, const QProcessEnvironment &environment,
                                    QString *error);
bool setCodexKeepsTasks(const QString &folder, bool on, const QProcessEnvironment &environment,
                        QString *error);

} // namespace highraven
