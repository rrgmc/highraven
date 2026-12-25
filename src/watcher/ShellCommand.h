#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

namespace highraven
{

// The simple commands of a shell command line, each as its words: cut at &&, ||, ;, |, & and line
// breaks, and the words at spaces and tabs. Quotes hold a word together; a backslash stays, being a
// separator of paths on Windows. Enough to see what is run, for Bash and PowerShell, and no more.
QList<QStringList> splitCommand(const QString &command);

// The variables that a shell command line sets to a plain text, as in R=/code/shop; cd "$R". Give
// it the commands of splitCommand() in order. One set to what only a shell can tell, such as the
// output of a command, or in a condition or a loop, is not known from there on. PowerShell's own
// way to set one is not read.
class ShellVariables
{
public:
    ShellVariables();

    void read(const QStringList &words);
    // `word` with the known variables filled in. The others stay as they are written, with their $.
    // Single quotes do not keep a variable from being filled in, as splitCommand() drops them.
    QString expanded(const QString &word) const;

private:
    QHash<QString, QString> m_values;
    int m_blocks = 0; // the conditions and loops that are open
};

// The name that a command's word gives, in small letters: "(GIT.exe" gives "git".
QString commandName(const QString &word);

} // namespace highraven
