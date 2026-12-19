#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace highraven
{

// Our hooks in the settings.json of one of Claude Code's config folders (docs/claude-code.md,
// "Writing the hook into the settings"). Only our own entries are ever written, changed or removed,
// and every other byte of the file stays.
//
// An entry is ours when it runs a program called highraven-hook, wherever that is, with the same
// --data as here: so an installed copy and a test copy leave each other's alone, and a copy that
// has moved is put right.
class ClaudeHooks
{
public:
    struct Setup {
        QString hook;           // the hook's program, an absolute path
        QString account;        // the label of --account, or empty
        QStringList dataOption; // AppPaths::arguments()
    };

    // `configFolder` is the one that holds settings.json: ~/.claude, or another account's.
    ClaudeHooks(const QString &configFolder, const Setup &setup);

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

    // For tests: called between reading the file and replacing it.
    void setBeforeWriting(void (*call)(const QString &file)) { m_beforeWriting = call; }

private:
    using Edit = std::optional<QByteArray> (ClaudeHooks::*)(const QByteArray &, QString *) const;

    Result change(Edit edit);
    // The text with our hooks in it, or without them. Nothing, with a reason, when it cannot be.
    std::optional<QByteArray> installed(const QByteArray &text, QString *error) const;
    std::optional<QByteArray> uninstalled(const QByteArray &text, QString *error) const;
    QByteArray entryFor(bool spoolFirst) const;

    QString m_folder;
    QString m_file;
    Setup m_setup;
    void (*m_beforeWriting)(const QString &file) = nullptr;
};

} // namespace highraven
