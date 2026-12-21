#pragma once

#include <QString>
#include <QStringList>

#include <optional>

namespace highraven
{

// The options that every program except the hook takes, written before anything of its own:
//   highraven-collector --data <folder> run
// Reading stops at the first argument that is not one of them, so a command's own arguments, such
// as the text of a summary, are never taken for one.
struct StartOptions {
    bool version = false;
    std::optional<QString> dataFolder; // for AppPaths
    QStringList rest;                  // the program's own arguments
    QString error;                     // what is wrong, for the user; empty when nothing is

    // `arguments` starts with the program's name, as QCoreApplication::arguments() does.
    static StartOptions parse(const QStringList &arguments);

    // Answers --version and a wrong command line, the same way in every program. Gives the exit
    // code to end with, or nothing when the program is to go on. `usage` is what comes after the
    // common options, such as "run"; empty when the program takes nothing more.
    std::optional<int> answer(const QString &program, const QString &usage = QString()) const;
};

// Says on stderr how the program is used, and gives the exit code for that.
int wrongUsage(const QString &program, const QString &error, const QString &usage);

} // namespace highraven
