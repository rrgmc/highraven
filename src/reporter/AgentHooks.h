#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace highraven
{

// An event that we have a hook for.
struct HookedEvent {
    QString name;
    QString matcher{};       // which of its cases, such as which tools; empty for all
    bool spoolFirst = false; // the agent gives this one so little time that it is made safe first
    bool async = false;      // the session is not to wait for it, where only some are so
    bool flat = false;       // it has no cases, and its entries stand in its list themselves
};

// The file in which an agent keeps its hooks, which can hold more than these: {"<container>":
// {"<event>": [{"matcher": "<matcher>", "hooks": [<entry>, <entry>]}], "<flat event>": [<entry>]}}.
struct HooksFormat {
    QString agent; // for --agent
    QString file;  // its name in the config folder
    QList<HookedEvent> events;
    // An entry that runs `words`, as JSON text. Nothing, with a reason, when they cannot be
    // written as a command.
    std::optional<QByteArray> (*entry)(const QStringList &words, const HookedEvent &event,
                                       QString *error);
    // The other way: what an entry runs, or nothing when it runs no command.
    QStringList (*words)(const QJsonObject &entry);
    // What holds the events: for all hooks of the agent, or a group of hooks that is ours and can
    // have settings beside its events.
    QString container = QStringLiteral("hooks");
    bool isNamedGroup = false;
};

// Our hooks in the file of one of an agent's config folders. Only our own entries are ever written,
// changed or removed, and every other byte of the file stays.
//
// An entry is ours when it runs a program called highraven-hook, wherever that is, with the same
// --data as here: so an installed copy and a test copy leave each other's alone, and a copy that
// has moved is put right.
class AgentHooks
{
public:
    struct Setup {
        QString hook;           // the hook's program, an absolute path
        QString account;        // the label of --account, or empty
        QStringList dataOption; // AppPaths::arguments()
    };

    // `configFolder` is the one that holds the file: ~/.claude, or another account's.
    AgentHooks(const HooksFormat &format, const QString &configFolder, const Setup &setup);

    struct Result {
        bool changed = false;
        QString error;  // why nothing was done; empty when all is well
        QString backup; // a copy of the file as it was, when there was one and it has changed
    };
    // Puts the hook in for every event that we use. Running it again changes nothing.
    Result install();
    // Takes all of ours out, and what is empty without them.
    Result uninstall();

    enum class State {
        Absent,
        Outdated, // some are missing or not as install() would write them
        Installed,
        Unreadable // the file is broken, or not what it should be
    };
    State state(QString *error = nullptr) const;
    // The label in our hooks that are there, or empty.
    QString account() const;

    QString folder() const { return m_folder; }
    QString file() const { return m_file; }
    // Whether an entry of such a file is one of these hooks, in whatever form.
    bool isOurs(const QJsonObject &entry) const;

    // For tests: called between reading the file and replacing it.
    void setBeforeWriting(void (*call)(const QString &file)) { m_beforeWriting = call; }

private:
    using Edit = std::optional<QByteArray> (AgentHooks::*)(const QByteArray &, QString *) const;

    Result change(Edit edit);
    // The text with our hooks in it, or without them. Nothing, with a reason, when it cannot be.
    std::optional<QByteArray> installed(const QByteArray &text, QString *error) const;
    std::optional<QByteArray> uninstalled(const QByteArray &text, QString *error) const;
    std::optional<QByteArray> entryFor(const HookedEvent &event, QString *error) const;

    const HooksFormat &m_format;
    QString m_folder;
    QString m_file;
    Setup m_setup;
    void (*m_beforeWriting)(const QString &file) = nullptr;
};

// "a" and ["a","b"], for JSON that is written by hand to keep the order of its members.
QByteArray jsonText(const QString &text);
QByteArray jsonTexts(const QStringList &texts);

} // namespace highraven
