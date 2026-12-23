// Codex's transcripts, with invented lines laid out as it writes them.
#include "watcher/CodexTranscript.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;

namespace
{

// As Codex counts: `input` holds the cached ones too.
QByteArray counts(int input, int cached, int output)
{
    return R"({"input_tokens":)" + QByteArray::number(input) + R"(,"cached_input_tokens":)" +
           QByteArray::number(cached) + R"(,"output_tokens":)" + QByteArray::number(output) +
           R"(,"reasoning_output_tokens":1,"total_tokens":)" + QByteArray::number(input + output) +
           "}";
}

QByteArray message(const QByteArray &payload)
{
    return R"({"timestamp":"2026-12-18T09:00:00.000Z","type":"event_msg","payload":)" + payload +
           "}\n";
}

QByteArray tokens(const QByteArray &total, const QByteArray &last)
{
    return message(R"({"type":"token_count","info":{"total_token_usage":)" + total +
                   R"(,"last_token_usage":)" + last + R"(,"model_context_window":258400}})");
}

QByteArray turn(const QByteArray &reviewer)
{
    return R"({"type":"turn_context","payload":{"turn_id":"t1","approvals_reviewer":")" + reviewer +
           "\"}}\n";
}

const QByteArray kFailure = message(R"({"type":"task_complete","turn_id":"t9",)"
                                    R"("last_agent_message":null,"error":{"message":"no more",)"
                                    R"("codex_error_info":"usage_limit_exceeded"}})");

} // namespace

class CodexTranscriptTest : public QObject
{
    Q_OBJECT

private slots:
    void countsWhatIsNew();
    void theSameCountTwice();
    void aForkedSession();
    void afterACompaction();
    void aTotalThatFell();
    void whoAnswersApprovals();
    void turnsThatFailed();
    void keepsItAcrossARestart();
    void subagents();

private:
    QString write(const QByteArray &text, QIODevice::OpenMode mode = QIODevice::WriteOnly) const
    {
        const QString path = m_folder.filePath(QStringLiteral("rollout.jsonl"));
        QFile file(path);
        if (!file.open(mode) || file.write(text) != text.size())
            qFatal("cannot write");
        return path;
    }
    static TranscriptRead read(const QString &path, const TranscriptPosition &position = {})
    {
        return *readTranscript(path, position, TranscriptKind::Session, codexTranscript());
    }

    QTemporaryDir m_folder;
};

void CodexTranscriptTest::countsWhatIsNew()
{
    const QByteArray first = counts(100, 60, 10);
    const QString path = write(tokens(first, first));
    const TranscriptRead one = read(path);
    QCOMPARE(one.use, (TokenUse{40, 0, 60, 10}));
    QCOMPARE(one.context, 100);
    QCOMPARE(one.window, 258400);
    QVERIFY(one.anyReply);

    write(tokens(counts(250, 190, 25), counts(150, 130, 15)), QIODevice::Append);
    const TranscriptRead two = read(path, one.position);
    QCOMPARE(two.use, (TokenUse{20, 0, 130, 15}));
    QCOMPARE(two.context, 150);
}

void CodexTranscriptTest::theSameCountTwice()
{
    const QByteArray line = tokens(counts(100, 60, 10), counts(100, 60, 10));
    QCOMPARE(read(write(line + line)).use, (TokenUse{40, 0, 60, 10}));
    // Before the first reply there is no count.
    const TranscriptRead none = read(write(message(R"({"type":"token_count","info":null})")));
    QVERIFY(!none.anyReply);
}

// Its totals begin with what the other session had used.
void CodexTranscriptTest::aForkedSession()
{
    const QString path = write(tokens(counts(1100, 560, 110), counts(100, 60, 10)));
    QCOMPARE(read(path).use, (TokenUse{40, 0, 60, 10}));
}

void CodexTranscriptTest::afterACompaction()
{
    const QByteArray total = counts(100, 60, 10);
    const QByteArray guess = R"({"input_tokens":0,"cached_input_tokens":0,"output_tokens":0,)"
                             R"("total_tokens":30})";
    const TranscriptRead all = read(write(tokens(total, total) + tokens(total, guess)));
    QCOMPARE(all.use, (TokenUse{40, 0, 60, 10}));
    QCOMPARE(all.context, 30);
}

void CodexTranscriptTest::aTotalThatFell()
{
    const QByteArray small = counts(50, 0, 5);
    const TranscriptRead all =
        read(write(tokens(counts(100, 60, 10), counts(100, 60, 10)) + tokens(small, small)));
    QCOMPARE(all.use, (TokenUse{90, 0, 60, 15}));
}

void CodexTranscriptTest::whoAnswersApprovals()
{
    QVERIFY(!read(write(message(R"({"type":"task_started"})"))).reviewed);
    QCOMPARE(read(write(turn("auto_review"))).reviewed, true);
    QCOMPARE(read(write(turn("auto_review") + turn("user"))).reviewed, false); // the last turn's
    // Such a text in a reply is not one of its lines.
    const QByteArray told = message(R"({"type":"agent_message","message":"\"turn_context\""})");
    QCOMPARE(read(write(turn("auto_review") + told)).reviewed, true);
}

void CodexTranscriptTest::turnsThatFailed()
{
    const QByteArray well =
        message(R"({"type":"task_complete","turn_id":"t8","last_agent_message":"done"})");
    QCOMPARE(read(write(well)).failedTurn, QString());
    const TranscriptRead failed = read(write(kFailure + well));
    QCOMPARE(failed.failedTurn, QStringLiteral("t9"));
    QVERIFY(failed.failure);
    QCOMPARE(failed.failure->reason, QStringLiteral("limit"));
}

void CodexTranscriptTest::keepsItAcrossARestart()
{
    const QString path =
        write(turn("auto_review") + kFailure + tokens(counts(100, 60, 10), counts(100, 60, 10)));
    SessionTokens before;
    QVERIFY(before.readSession(path, codexTranscript()));
    SessionTokens after = SessionTokens::fromJson(before.toJson());
    QCOMPARE(after.window(), 258400);
    QCOMPARE(after.failedTurn(), QStringLiteral("t9"));
    QVERIFY(after.isReviewed());
    write(tokens(counts(250, 190, 25), counts(150, 130, 15)), QIODevice::Append);
    QVERIFY(after.readSession(path, codexTranscript()));
    QCOMPARE(after.total(), (TokenUse{60, 0, 190, 25})); // only what was new
    QVERIFY(after.isReviewed());
}

void CodexTranscriptTest::subagents()
{
    const QByteArray use = counts(100, 60, 10);
    const QString path = write(tokens(use, use));
    SessionTokens tokens;
    QVERIFY(tokens.readSubagent(QStringLiteral("a1"), path, codexTranscript()));
    QCOMPARE(tokens.total(), (TokenUse{40, 0, 60, 10}));
    QCOMPARE(tokens.context(), 0); // the session's own is another
}

QTEST_GUILESS_MAIN(CodexTranscriptTest)
#include "tst_codextranscript.moc"
