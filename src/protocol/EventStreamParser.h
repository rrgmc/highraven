#pragma once

#include <QByteArray>

#include <functional>
#include <optional>

namespace highraven
{

// Reads server-sent events from the pieces that a connection gives (docs/protocol.md, "The live
// stream"). A piece can end anywhere, also inside a character or between "\r" and "\n".
class EventStreamParser
{
public:
    struct Message {
        QByteArray event; // "session"
        QByteArray data;
        std::optional<QByteArray> id;
    };
    using Handler = std::function<void(const Message &message)>;

    // A message larger than this, with its event and its ID, is not ours.
    static constexpr qsizetype kMaxSize = 32 * 1024 * 1024;

    // Calls `handler` for each message that `piece` completes. False when the stream makes no
    // sense, and nothing more of it can be read.
    bool add(const QByteArray &piece, const Handler &handler);
    void clear() { *this = {}; }

private:
    // With `more` that is not taken yet.
    bool isTooLarge(qsizetype more) const;
    void takeLine(const QByteArray &line, const Handler &handler);

    QByteArray m_rest; // of a line that has not ended
    Message m_message;
    bool m_hasData = false;
    bool m_skipNewline = false; // the last line ended in "\r", so a "\n" belongs to it
};

} // namespace highraven
