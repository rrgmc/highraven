#include "protocol/EventStreamParser.h"

#include <utility>

namespace highraven
{

bool EventStreamParser::add(const QByteArray &piece, const Handler &handler)
{
    qsizetype start = 0;
    for (qsizetype i = 0; i < piece.size(); ++i) {
        const char c = piece.at(i);
        if (c == '\n' && std::exchange(m_skipNewline, false)) {
            start = i + 1;
            continue;
        }
        m_skipNewline = false;
        if (c != '\n' && c != '\r')
            continue;
        m_skipNewline = c == '\r';
        if (isTooLarge(i - start))
            return false;
        const QByteArray line = std::exchange(m_rest, {}) + piece.sliced(start, i - start);
        start = i + 1;
        takeLine(line, handler);
    }
    if (isTooLarge(piece.size() - start))
        return false;
    m_rest += piece.sliced(start);
    return true;
}

bool EventStreamParser::isTooLarge(qsizetype more) const
{
    const qsizetype id = m_message.id ? m_message.id->size() : 0;
    return m_message.event.size() + m_message.data.size() + id + m_rest.size() + more > kMaxSize;
}

void EventStreamParser::takeLine(const QByteArray &line, const Handler &handler)
{
    if (line.isEmpty()) {
        const Message message = std::exchange(m_message, {});
        if (std::exchange(m_hasData, false))
            handler(message);
        return;
    }
    const qsizetype colon = line.indexOf(':');
    if (colon == 0)
        return; // a comment
    const QByteArray field = colon < 0 ? line : line.first(colon);
    QByteArray value = colon < 0 ? QByteArray() : line.sliced(colon + 1);
    if (value.startsWith(' '))
        value.remove(0, 1);
    if (field == "event") {
        m_message.event = value;
    } else if (field == "id") {
        m_message.id = value;
    } else if (field == "data") {
        if (std::exchange(m_hasData, true))
            m_message.data += '\n';
        m_message.data += value;
    }
}

} // namespace highraven
