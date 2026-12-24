#pragma once

#include <QJsonValue>
#include <QMap>
#include <QString>

namespace highraven
{

// What Watcher reads of an agent that the agent does not document, or not all of it, so that any
// update can change it (docs/watcher.md, "When a format changes").
enum class Reading {
    Hooks,        // which event of which session a hook is
    ToolCalls,    // the commands and files of the agent's own tools
    TaskList,     // the list that it keeps of its work
    Question,     // what a tool asks me
    PullRequests, // the tools that link or watch one
    AppLink,      // the session's ID in the agent's app
    RemoteLink,   // its ID for remote use
    Tokens,       // the replies in the transcript, with what they used
    Steps,        // the numbers of the transcript's steps
    Account,      // whose account its folder is signed in to
    Usage         // how much of the account's plan is used
};

// "task_list", as the protocol writes it.
QString toText(Reading reading);
// "the task list", for people.
QString nameOf(Reading reading);

// Says of each thing that was looked for whether it was as it is known to be. What was not is left
// out, as if the agent had not said it: nothing is guessed, and nothing else is held up by it.
class FormatCheck
{
public:
    void well(Reading reading) { m_results[reading].clear(); }
    // `why` says what was missing, and never what was there: it goes to the log.
    void wrong(Reading reading, const QString &why) { m_results[reading] = why; }
    // Gives `isWell` back.
    bool expect(Reading reading, bool isWell, const QString &why);

    // Takes over what `other` says.
    void add(const FormatCheck &other) { m_results.insert(other.m_results); }

    bool has(Reading reading) const { return m_results.contains(reading); }
    // An empty text for what was well. The last word on each counts.
    const QMap<Reading, QString> &results() const { return m_results; }

private:
    QMap<Reading, QString> m_results;
};

} // namespace highraven
