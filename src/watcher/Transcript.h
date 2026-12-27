#pragma once

#include "protocol/Failure.h"
#include "protocol/Progress.h"
#include "watcher/FormatCheck.h"

#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace highraven
{

// Counting tokens in the transcripts that agents keep, a JSON object on each line. Only the counts,
// the model's name, who answers approvals, which turn failed or was broken off and the session's ID
// for remote use are taken from them, and where the agent's hooks do not have them the last reply
// and what I wrote. Nothing else of a transcript goes anywhere, and neither of the two leaves the
// machine, but for the title that a prompt gives its session.

struct TokenUse {
    qint64 input = 0; // without the cache
    qint64 cacheWrite = 0;
    qint64 cacheRead = 0;
    qint64 output = 0; // thinking is part of it

    // What the model read for a reply.
    qint64 context() const { return input + cacheWrite + cacheRead; }
    TokenUse &operator+=(const TokenUse &other);
    friend bool operator==(const TokenUse &, const TokenUse &) = default;
};

// How far a transcript was read. An agent can write a reply as several lines, all with its ID and
// its whole use, so it is counted at the first.
struct TranscriptPosition {
    qint64 offset = 0; // after the last whole line
    QString lastReply;
    std::optional<TokenUse> total; // the last one, where the agent writes the session's use so far
    // When the session was forked, in ms since 1970, or 0. Its transcript begins with a copy of the
    // other one's, whose replies are older than this and are not its own use.
    qint64 forkedAt = 0;

    friend bool operator==(const TranscriptPosition &, const TranscriptPosition &) = default;
};

struct TranscriptRead {
    TranscriptPosition position;
    TokenUse use;       // of the replies that are new
    qint64 context = 0; // of the last one
    qint64 window = 0;  // of its model, when the transcript says
    QString model;      // of the last one
    // What the last new line about remote use says: the session's ID for it, or empty when it was
    // turned off.
    std::optional<QString> remoteSession;
    // Whether the last turn that began has a model, and not me, answer its approvals.
    std::optional<bool> reviewed;
    QString failedTurn;             // the last new one that ended with an error
    std::optional<Failure> failure; // why the last new one that failed did, when it is known
    QString reply; // the last one, when the turn can end with it: only for this machine
    bool anyReply = false;
    QStringList prompts; // the new ones, as I wrote them: only read with TranscriptFormat::prompts
    // The last new line that says how far the session is: only read with
    // TranscriptFormat::milestones.
    std::optional<Progress> milestone;
    FormatCheck check;      // of the new lines
    bool restarted = false; // the file had become shorter, so it was read from its start
    bool pending = false;   // it ends in a line that is still being written
};

enum class TranscriptKind {
    Session, // the replies of subagents in it are left out: they have files of their own
    Subagent
};

// A step of a transcript, by its number, or by its time in ms where the agent does not number them.
struct TranscriptStep {
    enum class End {
        BrokenOff, // by me
        Failed,    // or I declined it
        Other
    };
    qint64 number = 0;
    End end = End::Other;
    QDateTime written = {}; // when the line says so itself
};

// How one agent writes its transcripts.
struct TranscriptFormat {
    // A line longer than 64 KB counts only with one of these in its first 64 KB.
    QList<QByteArray> marks;
    // Adds what a whole line says.
    void (*addLine)(const QByteArray &line, TranscriptKind kind, TranscriptRead &read);
    // The step that a whole line is, or null for an agent whose hooks say when a turn is broken
    // off.
    std::optional<TranscriptStep> (*stepOf)(const QByteArray &line) = nullptr;
    // The agent writes lines of other kinds behind its steps, so the last step can be further back.
    bool stepsAreBetweenOthers = false;
    // Reads what I wrote and nothing else, for an agent whose hooks do not always say that I wrote
    // something. Else null.
    const TranscriptFormat *prompts = nullptr;
    // Reads the lines in which the agent says how far it is while it works, and nothing else. Null
    // for an agent that is not asked for them.
    const TranscriptFormat *milestones = nullptr;
};

// The last line of a transcript, and when it was written.
struct TranscriptEnd {
    QDateTime written;
    qint64 size = 0;
    std::optional<TranscriptStep> step; // none while the line is not whole, or too long to look at
};

// Nothing when the file cannot be read. The step is left out when the file is as in `before`.
std::optional<TranscriptEnd> readTranscriptEnd(const QString &path, const TranscriptFormat &format,
                                               const std::optional<TranscriptEnd> &before = {});

// Reads a transcript from `position` to its last whole line. Nothing when it cannot be read.
std::optional<TranscriptRead> readTranscript(const QString &path,
                                             const TranscriptPosition &position,
                                             TranscriptKind kind, const TranscriptFormat &format);

// What a session used, with how far each of its transcripts was read.
class SessionTokens
{
public:
    // The session began now, as a copy of another one. For before its transcript is read.
    void beginFork(qint64 at) { m_session.position.forkedAt = at; }

    // Read what is new. They give what they found, so that a caller can read again while the last
    // reply of a turn is not in the file yet, which is normal for a moment after the turn's end.
    std::optional<TranscriptRead> readSession(const QString &path, const TranscriptFormat &format);
    std::optional<TranscriptRead> readSubagent(const QString &id, const QString &path,
                                               const TranscriptFormat &format);

    // How far the session's own was read.
    qint64 readTo() const { return m_session.position.offset; }
    // The session with its subagents.
    TokenUse total() const;
    // Of the last reply of the session itself.
    qint64 context() const { return m_context; }
    // Of its model, or 0 when the transcript does not say.
    qint64 window() const { return m_window; }
    QString model() const { return m_model; }
    // The session's ID for remote use, while that is on.
    QString remoteSession() const { return m_remoteSession; }
    // Whether a model, and not me, answers the approvals of the turn that began last.
    bool isReviewed() const { return m_reviewed; }
    // The ID of the last turn that ended with an error.
    QString failedTurn() const { return m_failedTurn; }

    // To keep across a restart.
    QJsonObject toJson() const;
    static SessionTokens fromJson(const QJsonObject &object);

private:
    struct File {
        TranscriptPosition position;
        TokenUse use;
    };
    static std::optional<TranscriptRead> read(File &file, const QString &path, TranscriptKind kind,
                                              const TranscriptFormat &format);

    File m_session;
    QHash<QString, File> m_subagents;
    qint64 m_context = 0;
    qint64 m_window = 0;
    QString m_model;
    QString m_remoteSession;
    bool m_reviewed = false;
    QString m_failedTurn;
};

} // namespace highraven
