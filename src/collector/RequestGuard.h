#pragma once

#include <QByteArray>
#include <QHttpHeaders>

#include <functional>

namespace highraven
{

// The start of a request: all that is known before its body comes.
struct RequestHead {
    QByteArray method; // "POST"
    QByteArray target; // the path and the query, as sent
    QHttpHeaders headers;
};

// Counts what one connection sends, before Qt's HTTP server collects it. Qt holds a whole request
// in memory before it asks anyone, and has no limit for it, so without this whoever reaches the
// port could fill the collector's memory (docs/platforms.md, "The HTTP server").
//
// It reads only as much of HTTP as it needs, and is stricter than Qt: what our programs never send
// is refused. What it lets through is bounded by its own counting alone, so it does not matter
// where Qt would read a request in another way.
class RequestGuard
{
public:
    // A long filter in a query fits.
    static constexpr qsizetype kMaxHead = 32 * 1024;

    // How many bytes of a body this request may have.
    using Admit = std::function<qint64(const RequestHead &head)>;

    enum class Verdict {
        Pass,
        Malformed, // or nothing that our programs send
        HeadTooLarge,
        BodyTooLarge // than admitted
    };

    explicit RequestGuard(Admit admit) : m_admit(std::move(admit)) {}

    // The bytes that have just come, all of them and in their order. After anything but Pass the
    // connection must be given nothing more to read.
    Verdict take(const QByteArray &bytes);
    // Whether the next bytes are only counted. Then takeBody() does, without a copy.
    bool isInBody() const { return m_phase == Phase::Body; }
    Verdict takeBody(qint64 count);

    // The whole request has reached its handler. Only then may the next one begin. With
    // `staysOpen` none may, as the answer is a stream.
    void handled(bool staysOpen);

    // Between two requests, so there is nothing to wait for.
    bool isIdle() const { return m_phase == Phase::Head && m_head.isEmpty(); }
    // The start of the request it is in, once it is whole.
    const RequestHead &head() const { return m_request; }

private:
    enum class Phase { Head, Body, Whole, Stream };

    const Admit m_admit;
    Phase m_phase = Phase::Head;
    QByteArray m_head;
    RequestHead m_request;
    qint64 m_left = 0; // of the body
};

} // namespace highraven
