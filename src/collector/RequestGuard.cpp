#include "collector/RequestGuard.h"

#include <algorithm>
#include <optional>

namespace highraven
{

namespace
{

constexpr QByteArrayView kEndOfHead = "\r\n\r\n";

std::optional<RequestHead> parse(const QByteArray &text)
{
    const QList<QByteArray> lines = text.split('\n');
    const QList<QByteArray> request = lines.first().trimmed().split(' ');
    if (request.size() != 3 || request.at(0).isEmpty() || !request.at(1).startsWith('/') ||
        !request.at(2).startsWith("HTTP/1."))
        return std::nullopt;
    RequestHead head{request.at(0), request.at(1), {}};
    for (qsizetype i = 1; i < lines.size(); ++i) {
        const QByteArray &line = lines.at(i);
        if (line.trimmed().isEmpty())
            continue;
        const qsizetype colon = line.indexOf(':');
        // A line that goes on from the one before it starts with a space, and is refused too.
        if (colon <= 0 || line.first(colon).contains(' ') || line.first(colon).contains('\t') ||
            !head.headers.append(line.first(colon), line.sliced(colon + 1).trimmed()))
            return std::nullopt;
    }
    return head;
}

// Nothing for a request whose end cannot be told from its headers.
std::optional<qint64> bodySize(const QHttpHeaders &headers)
{
    if (headers.contains(QHttpHeaders::WellKnownHeader::TransferEncoding))
        return std::nullopt;
    const QList<QByteArray> sizes = headers.values(QHttpHeaders::WellKnownHeader::ContentLength);
    if (sizes.isEmpty())
        return 0;
    const QByteArray &size = sizes.first();
    bool isNumber = !size.isEmpty() && size.front() >= '0' && size.front() <= '9';
    const qint64 number = isNumber ? size.toLongLong(&isNumber) : 0;
    if (sizes.size() > 1 || !isNumber || number < 0)
        return std::nullopt;
    return number;
}

} // namespace

RequestGuard::Verdict RequestGuard::take(const QByteArray &bytes)
{
    if (bytes.isEmpty())
        return Verdict::Pass;
    if (m_phase == Phase::Body)
        return takeBody(bytes.size());
    // Our programs wait for an answer before they send the next request, and say nothing more on a
    // stream.
    if (m_phase != Phase::Head)
        return Verdict::Malformed;

    const qsizetype searchFrom = std::max<qsizetype>(0, m_head.size() - kEndOfHead.size() + 1);
    m_head += bytes;
    const qsizetype end = m_head.indexOf(kEndOfHead, searchFrom);
    if (end < 0)
        return m_head.size() > kMaxHead ? Verdict::HeadTooLarge : Verdict::Pass;
    if (end > kMaxHead)
        return Verdict::HeadTooLarge;
    const qint64 ofBody = m_head.size() - end - kEndOfHead.size();
    const auto head = parse(m_head.first(end));
    m_head.clear();
    if (!head)
        return Verdict::Malformed;
    m_request = *head;
    const auto size = bodySize(m_request.headers);
    if (!size)
        return Verdict::Malformed;
    if (*size > m_admit(m_request))
        return Verdict::BodyTooLarge;
    m_phase = Phase::Body;
    m_left = *size;
    return takeBody(ofBody);
}

RequestGuard::Verdict RequestGuard::takeBody(qint64 count)
{
    if (count > m_left)
        return Verdict::Malformed;
    m_left -= count;
    if (m_left == 0)
        m_phase = Phase::Whole;
    return Verdict::Pass;
}

void RequestGuard::handled(bool staysOpen)
{
    m_phase = staysOpen ? Phase::Stream : Phase::Head;
}

} // namespace highraven
