#include "collector/RequestGuard.h"

#include <QTest>

using namespace highraven;

namespace
{

using Verdict = RequestGuard::Verdict;

} // namespace

class RequestGuardTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void letsAWholeRequestThrough();
    void takesItInAnyPieces();
    void readsTheHead();
    void refusesALargerBodyThanAdmitted();
    void refusesMoreThanTheBodyItWasTold();
    void refusesAHeadWithoutAnEnd();
    void refusesWhatItCannotMeasure_data();
    void refusesWhatItCannotMeasure();
    void waitsForTheAnswerBeforeTheNext();
    void takesNothingOnAStream();

private:
    RequestGuard guard()
    {
        return RequestGuard([this](const RequestHead &head) {
            m_asked.append(head);
            return m_allowed;
        });
    }

    qint64 m_allowed = 100;
    QList<RequestHead> m_asked;
};

void RequestGuardTest::init()
{
    m_allowed = 100;
    m_asked.clear();
}

void RequestGuardTest::letsAWholeRequestThrough()
{
    RequestGuard guard = this->guard();
    QVERIFY(guard.isIdle());
    QCOMPARE(guard.take("GET /sessions HTTP/1.1\r\nHost: x\r\n\r\n"), Verdict::Pass);
    QVERIFY(!guard.isIdle());
    QCOMPARE(m_asked.size(), 1);
    guard.handled(false);
    QVERIFY(guard.isIdle());
    QCOMPARE(guard.take("POST /events HTTP/1.1\r\nContent-Length: 3\r\n\r\nabc"), Verdict::Pass);
    guard.handled(false);
    QCOMPARE(m_asked.size(), 2);
}

void RequestGuardTest::takesItInAnyPieces()
{
    const QByteArray request = "POST /events HTTP/1.1\r\ncontent-length:10\r\n\r\n0123456789";
    for (qsizetype size = 1; size <= request.size(); ++size) {
        RequestGuard guard = this->guard();
        for (qsizetype at = 0; at < request.size(); at += size)
            QCOMPARE(guard.take(request.mid(at, size)), Verdict::Pass);
        QVERIFY(!guard.isInBody());
        QCOMPARE(guard.take("x"), Verdict::Malformed); // one byte too many
    }
}

void RequestGuardTest::readsTheHead()
{
    RequestGuard guard = this->guard();
    QCOMPARE(guard.take("POST /a%20b?c=d HTTP/1.1\r\nAuthorization:  Bearer x:y \r\n\r\n"),
             Verdict::Pass);
    QCOMPARE(m_asked.first().method, QByteArray("POST"));
    QCOMPARE(m_asked.first().target, QByteArray("/a%20b?c=d"));
    QCOMPARE(
        m_asked.first().headers.value(QHttpHeaders::WellKnownHeader::Authorization).toByteArray(),
        QByteArray("Bearer x:y"));
}

void RequestGuardTest::refusesALargerBodyThanAdmitted()
{
    for (const auto &[size, expected] :
         {std::pair{100, Verdict::Pass}, std::pair{101, Verdict::BodyTooLarge}}) {
        RequestGuard guard = this->guard();
        // Before a byte of the body has come.
        QCOMPARE(guard.take("POST / HTTP/1.1\r\nContent-Length: " + QByteArray::number(size) +
                            "\r\n\r\n"),
                 expected);
    }
}

void RequestGuardTest::refusesMoreThanTheBodyItWasTold()
{
    RequestGuard guard = this->guard();
    QCOMPARE(guard.take("POST / HTTP/1.1\r\nContent-Length: 5\r\n\r\n123"), Verdict::Pass);
    QVERIFY(guard.isInBody());
    QCOMPARE(guard.takeBody(3), Verdict::Malformed);
}

void RequestGuardTest::refusesAHeadWithoutAnEnd()
{
    RequestGuard guard = this->guard();
    QCOMPARE(guard.take("GET / HTTP/1.1\r\n"), Verdict::Pass);
    Verdict verdict = Verdict::Pass;
    qsizetype taken = 0;
    for (; verdict == Verdict::Pass && taken < 1024 * 1024; taken += 1000)
        verdict = guard.take("X: " + QByteArray(995, 'x') + "\r\n");
    QCOMPARE(verdict, Verdict::HeadTooLarge);
    QVERIFY(taken <= RequestGuard::kMaxHead + 2000);
    QVERIFY(m_asked.isEmpty());

    RequestGuard whole = this->guard();
    QCOMPARE(
        whole.take("GET / HTTP/1.1\r\nX: " + QByteArray(RequestGuard::kMaxHead, 'x') + "\r\n\r\n"),
        Verdict::HeadTooLarge);
}

void RequestGuardTest::refusesWhatItCannotMeasure_data()
{
    QTest::addColumn<QByteArray>("request");
    QTest::newRow("no HTTP") << QByteArray("hello\r\n\r\n");
    QTest::newRow("HTTP/2") << QByteArray("PRI * HTTP/2.0\r\n\r\n");
    QTest::newRow("chunks") << QByteArray("POST / HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n");
    QTest::newRow("two sizes") << QByteArray(
        "POST / HTTP/1.1\r\nContent-Length: 1\r\nContent-Length: 50\r\n\r\n");
    QTest::newRow("a negative size") << QByteArray("POST / HTTP/1.1\r\nContent-Length: -1\r\n\r\n");
    QTest::newRow("a signed size") << QByteArray("POST / HTTP/1.1\r\nContent-Length: +1\r\n\r\n");
    QTest::newRow("a size in words") << QByteArray("POST / HTTP/1.1\r\nContent-Length: x\r\n\r\n");
    QTest::newRow("a huge size") << QByteArray(
        "POST / HTTP/1.1\r\nContent-Length: 99999999999999999999\r\n\r\n");
    QTest::newRow("a folded line") << QByteArray("GET / HTTP/1.1\r\nA: b\r\n c: d\r\n\r\n");
    QTest::newRow("a name with a space")
        << QByteArray("GET / HTTP/1.1\r\nContent-Length : 5\r\n\r\n");
    QTest::newRow("no colon") << QByteArray("GET / HTTP/1.1\r\nhello\r\n\r\n");
}

void RequestGuardTest::refusesWhatItCannotMeasure()
{
    QFETCH(const QByteArray, request);
    RequestGuard guard = this->guard();
    QCOMPARE(guard.take(request), Verdict::Malformed);
}

// Otherwise a client whose request Qt reads in another way could go on with "the next" for ever,
// and Qt would collect it all.
void RequestGuardTest::waitsForTheAnswerBeforeTheNext()
{
    const QByteArray request = "GET / HTTP/1.1\r\n\r\n";
    RequestGuard guard = this->guard();
    QCOMPARE(guard.take(request), Verdict::Pass);
    QCOMPARE(guard.take(request), Verdict::Malformed);

    RequestGuard together = this->guard();
    QCOMPARE(together.take(request + request), Verdict::Malformed);
}

void RequestGuardTest::takesNothingOnAStream()
{
    RequestGuard guard = this->guard();
    QCOMPARE(guard.take("GET /stream HTTP/1.1\r\n\r\n"), Verdict::Pass);
    guard.handled(true);
    QCOMPARE(guard.take("G"), Verdict::Malformed);
}

QTEST_GUILESS_MAIN(RequestGuardTest)
#include "tst_requestguard.moc"
