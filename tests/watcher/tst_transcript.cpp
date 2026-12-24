#include "watcher/ClaudeTranscript.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>

#ifdef Q_OS_UNIX
#include <sys/stat.h>
#endif

using namespace highraven;

namespace
{

const TokenUse kUseA{2, 1000, 5000, 40};
const TokenUse kUseB{3, 200, 6000, 7};
const TokenUse kUseC{1, 50, 6200, 90};

TokenUse sum(std::initializer_list<TokenUse> uses)
{
    TokenUse total;
    for (const TokenUse &use : uses)
        total += use;
    return total;
}

// A line for one part of a reply, laid out as Claude Code writes them: the message begins with its
// model, ID, type and role, and every part of a reply repeats its use.
QByteArray reply(const char *id, const char *model, const TokenUse &use,
                 const QByteArray &text = "x", bool subagent = false)
{
    return QByteArray(R"({"parentUuid":"p","isSidechain":)") + (subagent ? "true" : "false") +
           R"(,"message":{"model":")" + model + R"(","id":")" + id +
           R"(","type":"message","role":"assistant","content":[{"type":"text","text":")" + text +
           R"("}],"usage":{"input_tokens":)" + QByteArray::number(use.input) +
           R"(,"cache_creation_input_tokens":)" + QByteArray::number(use.cacheWrite) +
           R"(,"cache_read_input_tokens":)" + QByteArray::number(use.cacheRead) +
           R"(,"output_tokens":)" + QByteArray::number(use.output) +
           R"(,"output_tokens_details":{"thinking_tokens":1}}},"type":"assistant","uuid":"u"})"
           "\n";
}

QByteArray prompt(const char *text)
{
    return QByteArray(R"({"type":"user","message":{"role":"user","content":")") + text + "\"}}\n";
}

void add(const QString &path, const QByteArray &text, QIODevice::OpenMode mode = QIODevice::Append)
{
    QFile file(path);
    if (!file.open(mode) || file.write(text) != text.size())
        qFatal("cannot write");
}

} // namespace

class TranscriptTest : public QObject
{
    Q_OBJECT

private slots:
    void countsEachReplyOnce();
    void goesOnWhereItStopped();
    void countsALongReply();
    void skipsLongLines();
    void startsAgainWhenTheFileIsShorter();
    void readsNothingThatIsNotThere();
    void addsUpASession();
    void keepsItAcrossARestart();
    void findsRemoteControl();

private:
    QTemporaryDir m_folder;
    QString file(const char *name) const { return m_folder.filePath(QString::fromLatin1(name)); }
};

void TranscriptTest::countsEachReplyOnce()
{
    const QString path = file("once.jsonl");
    const QByteArray half = reply("msg_c", "claude-x", kUseC).first(40);
    add(path, prompt("add retries") + reply("msg_a", "claude-x", kUseA, "thinking") +
                  reply("msg_a", "claude-x", kUseA, "text") +
                  reply("msg_side", "claude-small", kUseC, "x", true) +
                  reply("msg_b", "claude-y", kUseB) + half);
    const auto read = readTranscript(path, {}, TranscriptKind::Session, claudeTranscript());
    QVERIFY(read);
    QCOMPARE(read->use, sum({kUseA, kUseB}));
    QCOMPARE(read->context, 6203);
    QCOMPARE(read->model, QStringLiteral("claude-y"));
    QVERIFY(read->anyReply);
    QVERIFY(read->pending);
    QVERIFY(!read->restarted);
    QCOMPARE(read->position.offset, QFile(path).size() - half.size());
    QCOMPARE(read->position.lastReply, QStringLiteral("msg_b"));

    const auto all = readTranscript(path, {}, TranscriptKind::Subagent, claudeTranscript());
    QVERIFY(all);
    QCOMPARE(all->use, sum({kUseA, kUseC, kUseB}));
}

void TranscriptTest::goesOnWhereItStopped()
{
    const QString path = file("on.jsonl");
    const QByteArray line = reply("msg_b", "claude-x", kUseB);
    add(path, reply("msg_a", "claude-x", kUseA) + line.first(100));
    const auto first = readTranscript(path, {}, TranscriptKind::Session, claudeTranscript());
    QVERIFY(first && first->pending);
    QCOMPARE(first->use, kUseA);
    add(path, line.sliced(100) + reply("msg_b", "claude-x", kUseB, "more"));
    const auto second =
        readTranscript(path, first->position, TranscriptKind::Session, claudeTranscript());
    QVERIFY(second && !second->pending);
    QCOMPARE(second->use, kUseB);
    const auto third =
        readTranscript(path, second->position, TranscriptKind::Session, claudeTranscript());
    QVERIFY(third && !third->anyReply);
    QCOMPARE(third->use, TokenUse());
    QCOMPARE(third->position, second->position);
    // Another part of the reply that was counted last.
    add(path, reply("msg_b", "claude-x", kUseB, "and more"));
    const auto fourth =
        readTranscript(path, third->position, TranscriptKind::Session, claudeTranscript());
    QVERIFY(fourth && fourth->anyReply);
    QCOMPARE(fourth->use, TokenUse());
    QCOMPARE(fourth->context, kUseB.context());
}

void TranscriptTest::countsALongReply()
{
    const QString path = file("long.jsonl");
    add(path, reply("msg_a", "claude-x", kUseA, QByteArray(300 * 1024, 'y')) + prompt("ok"));
    const auto read = readTranscript(path, {}, TranscriptKind::Session, claudeTranscript());
    QVERIFY(read);
    QCOMPARE(read->use, kUseA);
    QCOMPARE(read->position.offset, QFile(path).size());
}

void TranscriptTest::skipsLongLines()
{
    const QString path = file("snapshot.jsonl");
    // Longer than what is read at once, with and without something that looks like a reply later
    // on.
    const QByteArray quoted = reply("msg_no", "claude-x", kUseC).chopped(1);
    add(path, "{\"shape\":\"" + QByteArray(200 * 1024, 'x') + "\"}\n" + "{\"shape\":\"" +
                  QByteArray(100 * 1024, 'x') + "\",\"inner\":" + quoted + "}\n" +
                  reply("msg_a", "claude-x", kUseA));
    const auto read = readTranscript(path, {}, TranscriptKind::Session, claudeTranscript());
    QVERIFY(read);
    QCOMPARE(read->use, kUseA);
    QCOMPARE(read->position.offset, QFile(path).size());
    QVERIFY(!read->pending);
    // One that is still being written.
    add(path, QByteArray(200 * 1024, 'z'));
    const auto next =
        readTranscript(path, read->position, TranscriptKind::Session, claudeTranscript());
    QVERIFY(next && next->pending);
    QCOMPARE(next->position, read->position);
}

void TranscriptTest::startsAgainWhenTheFileIsShorter()
{
    const QString path = file("shorter.jsonl");
    add(path, reply("msg_a", "m", kUseA) + reply("msg_b", "m", kUseB));
    SessionTokens tokens;
    QVERIFY(tokens.readSession(path, claudeTranscript()));
    add(path, reply("msg_c", "m", kUseC), QIODevice::WriteOnly);
    const auto read = tokens.readSession(path, claudeTranscript());
    QVERIFY(read && read->restarted);
    QCOMPARE(tokens.total(), kUseC);
}

void TranscriptTest::readsNothingThatIsNotThere()
{
    QVERIFY(!readTranscript(file("none.jsonl"), {}, TranscriptKind::Session, claudeTranscript()));
    SessionTokens tokens;
    QVERIFY(!tokens.readSession(file("none.jsonl"), claudeTranscript()));
    QVERIFY(!tokens.readSubagent(QStringLiteral("a"), file("none.jsonl"), claudeTranscript()));
    QCOMPARE(tokens.total(), TokenUse());
    add(file("broken.jsonl"), "{\"role\":\"assistant\"\n\n[]\n\"role\":\"assistant\"\n");
    const auto read =
        readTranscript(file("broken.jsonl"), {}, TranscriptKind::Session, claudeTranscript());
    QVERIFY(read && !read->anyReply);

    // A folder, and a pipe, which waits until somebody writes to it.
    QVERIFY(!readTranscript(m_folder.path(), {}, TranscriptKind::Session, claudeTranscript()));
#ifdef Q_OS_UNIX
    QCOMPARE(mkfifo(qPrintable(file("pipe.jsonl")), 0600), 0);
    QVERIFY(!readTranscript(file("pipe.jsonl"), {}, TranscriptKind::Session, claudeTranscript()));
    QVERIFY(!readTranscript(QStringLiteral("/dev/zero"), {}, TranscriptKind::Session,
                            claudeTranscript()));
#endif
}

void TranscriptTest::addsUpASession()
{
    const QString session = file("s.jsonl");
    const QString agent1 = file("a1.jsonl");
    const QString agent2 = file("a2.jsonl");
    add(session, prompt("go") + reply("msg_a", "claude-x", kUseA));
    add(agent1, reply("msg_x", "claude-small", kUseC, "x", true));
    add(agent2, reply("msg_y", "claude-small", kUseC, "y", true));
    SessionTokens tokens;
    QVERIFY(tokens.readSession(session, claudeTranscript()));
    add(session, reply("msg_b", "claude-x", kUseB));
    QVERIFY(tokens.readSession(session, claudeTranscript()));
    QVERIFY(tokens.readSubagent(QStringLiteral("1"), agent1, claudeTranscript()));
    QVERIFY(tokens.readSubagent(QStringLiteral("2"), agent2, claudeTranscript()));
    QVERIFY(
        tokens.readSubagent(QStringLiteral("1"), agent1, claudeTranscript())); // nothing new in it
    QCOMPARE(tokens.total(), sum({kUseA, kUseB, kUseC, kUseC}));
    QCOMPARE(tokens.context(), kUseB.context()); // the session's own
    QCOMPARE(tokens.model(), QStringLiteral("claude-x"));
}

void TranscriptTest::findsRemoteControl()
{
    const auto bridge = [](const char *id) {
        return QByteArray(R"({"type":"bridge-session","sessionId":"s1","bridgeSessionId":")") + id +
               R"(","lastSequenceNum":0})" + "\n";
    };
    const QString session = file("remote.jsonl");
    SessionTokens tokens;
    add(session, reply("msg_a", "claude-x", kUseA));
    QVERIFY(tokens.readSession(session, claudeTranscript()));
    QCOMPARE(tokens.remoteSession(), QString());
    add(session, bridge("cse_01AB") + reply("msg_b", "claude-x", kUseB) + bridge("cse_01AB"));
    QVERIFY(tokens.readSession(session, claudeTranscript()));
    QCOMPARE(tokens.remoteSession(), QStringLiteral("cse_01AB"));
    QCOMPARE(tokens.total(), sum({kUseA, kUseB}));

    // What is said about it is no line of its own. No line says that nothing changed.
    add(session, prompt(R"(\"type\":\"bridge-session\",\"bridgeSessionId\":\"cse_x\")") +
                     reply("msg_c", "claude-x", kUseC));
    QVERIFY(tokens.readSession(session, claudeTranscript()));
    QCOMPARE(tokens.remoteSession(), QStringLiteral("cse_01AB"));
    tokens = SessionTokens::fromJson(tokens.toJson());
    QCOMPARE(tokens.remoteSession(), QStringLiteral("cse_01AB"));

    add(session, bridge("")); // turned off
    QVERIFY(tokens.readSession(session, claudeTranscript()));
    QCOMPARE(tokens.remoteSession(), QString());
}

void TranscriptTest::keepsItAcrossARestart()
{
    const QString session = file("kept.jsonl");
    const QString agent = file("kept-agent.jsonl");
    add(session, reply("msg_a", "claude-x", kUseA));
    add(agent, reply("msg_x", "claude-small", kUseC, "x", true));
    SessionTokens before;
    QVERIFY(before.readSession(session, claudeTranscript()));
    QVERIFY(before.readSubagent(QStringLiteral("1"), agent, claudeTranscript()));
    const QByteArray text = QJsonDocument(before.toJson()).toJson();
    // Positions and counts, and nothing that was said.
    QVERIFY(!text.contains("content"));

    SessionTokens after = SessionTokens::fromJson(QJsonDocument::fromJson(text).object());
    QCOMPARE(after.toJson(), before.toJson());
    add(session, reply("msg_a", "claude-x", kUseA, "more") + reply("msg_b", "claude-y", kUseB));
    QVERIFY(after.readSession(session, claudeTranscript()));
    QVERIFY(after.readSubagent(QStringLiteral("1"), agent, claudeTranscript()));
    QCOMPARE(after.total(), sum({kUseA, kUseB, kUseC}));
    QCOMPARE(after.model(), QStringLiteral("claude-y"));
    QCOMPARE(SessionTokens::fromJson({}).total(), TokenUse());

    before.beginFork(1234);
    QCOMPARE(before.toJson()["session"][u"forked_at"].toInteger(), 1234);
    QCOMPARE(SessionTokens::fromJson(before.toJson()).toJson(), before.toJson());
}

QTEST_GUILESS_MAIN(TranscriptTest)
#include "tst_transcript.moc"
