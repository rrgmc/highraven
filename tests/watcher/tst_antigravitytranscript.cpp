// Antigravity's transcripts, with invented lines laid out as it writes them.
#include "watcher/AntigravityTranscript.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;

namespace
{

QByteArray step(int number, const char *type, const char *status, const QByteArray &more = {})
{
    return "{\"step_index\":" + QByteArray::number(number) + ",\"source\":\"MODEL\",\"type\":\"" +
           type + "\",\"status\":\"" + status + '"' + more + "}\n";
}

QByteArray reply(int number, int input, int cached, int output, const QByteArray &content,
                 bool calls = false)
{
    return step(number, "PLANNER_RESPONSE", "DONE",
                ",\"model\":\"gemini-x\",\"input_tokens\":" + QByteArray::number(input) +
                    ",\"cache_read_tokens\":" + QByteArray::number(cached) +
                    ",\"output_tokens\":" + QByteArray::number(output) + ",\"content\":\"" +
                    content + '"' + (calls ? ",\"tool_calls\":[{\"name\":\"run_command\"}]" : ""));
}

} // namespace

class AntigravityTranscriptTest : public QObject
{
    Q_OBJECT

private slots:
    void countsWhatIsNew();
    void theLastReply();
    void theSameStepTwice();
    void theLastStep_data();
    void theLastStep();
    void aFileThatStaysTheSame();
    void aLongFile();
    void whatIWrote();

private:
    QString write(const QByteArray &text, QIODevice::OpenMode mode = QIODevice::WriteOnly) const
    {
        const QString path = m_folder.filePath(QStringLiteral("t.jsonl"));
        QFile file(path);
        if (!file.open(mode) || file.write(text) != text.size())
            qFatal("cannot write");
        return path;
    }
    const QTemporaryDir m_folder;
};

void AntigravityTranscriptTest::countsWhatIsNew()
{
    SessionTokens tokens;
    const QString path = write(step(0, "USER_INPUT", "DONE") + reply(1, 100, 0, 10, "", true) +
                               step(2, "GENERIC", "DONE"));
    QVERIFY(tokens.readSession(path, antigravityTranscript()));
    write(reply(3, 20, 90, 5, "Done."), QIODevice::Append);
    QVERIFY(tokens.readSession(path, antigravityTranscript()));
    QCOMPARE(tokens.total(), (TokenUse{.input = 120, .cacheRead = 90, .output = 15}));
    QCOMPARE(tokens.context(), 110);
    QCOMPARE(tokens.window(), 0); // it says none
    QCOMPARE(tokens.model(), QStringLiteral("gemini-x"));
}

void AntigravityTranscriptTest::whatIWrote()
{
    const auto promptsIn = [this](const QByteArray &text) {
        return readTranscript(write(text), {}, TranscriptKind::Session,
                              *antigravityTranscript().prompts)
            ->prompts;
    };
    const auto input = [](const char *source, const QByteArray &content) {
        return "{\"step_index\":3,\"source\":\"" + QByteArray(source) +
               "\",\"type\":\"USER_INPUT\",\"status\":\"DONE\",\"content\":\"" + content + "\"}\n";
    };
    QCOMPARE(
        promptsIn(input("USER_EXPLICIT",
                        "<USER_REQUEST>\\nFix it\\nsoon\\n</USER_REQUEST>\\n<ADDITIONAL_METADATA>"
                        "\\nThe time.\\n</ADDITIONAL_METADATA>") +
                  reply(4, 1, 0, 1, "What is a \\\"USER_INPUT\\\"?") +
                  input("USER_EXPLICIT", "Unwrapped")),
        QStringList({QStringLiteral("Fix it\nsoon"), QStringLiteral("Unwrapped")}));
    QCOMPARE(promptsIn(input("SYSTEM", "Not mine") + input("USER_EXPLICIT", "") +
                       step(5, "SYSTEM_MESSAGE", "DONE", ",\"content\":\"A task is over\"")),
             QStringList());
}

void AntigravityTranscriptTest::theLastReply()
{
    const auto replyIn = [this](const QByteArray &text) {
        return readTranscript(write(text), {}, TranscriptKind::Session, antigravityTranscript())
            ->reply;
    };
    QCOMPARE(replyIn(reply(1, 1, 0, 1, "First.") + reply(3, 1, 0, 1, "Which one?")),
             QStringLiteral("Which one?"));
    // The turn goes on after it.
    QCOMPARE(replyIn(reply(1, 1, 0, 1, "First.") + reply(3, 1, 0, 1, "Let me see", true)),
             QString());
    QCOMPARE(replyIn(step(1, "PLANNER_RESPONSE", "CANCELED", ",\"content\":\"I wa\"")), QString());
    QCOMPARE(replyIn(step(1, "USER_INPUT", "DONE", ",\"content\":\"My prompt\"")), QString());
}

void AntigravityTranscriptTest::theSameStepTwice()
{
    const auto read =
        readTranscript(write(step(1, "PLANNER_RESPONSE", "RUNNING", ",\"output_tokens\":3") +
                             reply(1, 10, 0, 7, "Done.") + reply(1, 10, 0, 7, "Done.")),
                       {}, TranscriptKind::Session, antigravityTranscript());
    QCOMPARE(read->use, (TokenUse{.input = 10, .output = 7}));
}

void AntigravityTranscriptTest::theLastStep_data()
{
    QTest::addColumn<QByteArray>("text");
    QTest::addColumn<int>("number"); // -1 for none
    QTest::addColumn<int>("end");
    using End = TranscriptStep::End;
    const QByteArray before = reply(1, 1, 0, 1, "", true);
    QTest::newRow("broken off") << before + step(2, "PLANNER_RESPONSE", "CANCELED") << 2
                                << int(End::BrokenOff);
    QTest::newRow("declined") << before + step(2, "GENERIC", "ERROR") << 2 << int(End::Failed);
    QTest::newRow("done") << before + step(2, "GENERIC", "DONE") << 2 << int(End::Other);
    QTest::newRow("the only one") << step(0, "GENERIC", "CANCELED") << 0 << int(End::BrokenOff);
    QTest::newRow("half a line") << before + "{\"step_index\":2,\"sta" << -1 << 0;
    QTest::newRow("no JSON") << before + "what?\n" << -1 << 0;
    QTest::newRow("empty") << QByteArray() << -1 << 0;
}

void AntigravityTranscriptTest::theLastStep()
{
    QFETCH(QByteArray, text);
    QFETCH(int, number);
    QFETCH(int, end);
    const auto found = readTranscriptEnd(write(text), antigravityTranscript());
    QVERIFY(found);
    QCOMPARE(found->step.has_value(), number >= 0);
    if (found->step) {
        QCOMPARE(found->step->number, number);
        QCOMPARE(int(found->step->end), end);
    }
}

void AntigravityTranscriptTest::aFileThatStaysTheSame()
{
    const QString path = write(step(2, "GENERIC", "CANCELED"));
    const auto first = readTranscriptEnd(path, antigravityTranscript());
    QVERIFY(first && first->step);
    QVERIFY(!readTranscriptEnd(path, antigravityTranscript(), first)->step);
    write(step(3, "GENERIC", "CANCELED"), QIODevice::Append);
    QVERIFY(readTranscriptEnd(path, antigravityTranscript(), first)->step);
    QVERIFY(!readTranscriptEnd(m_folder.filePath(QStringLiteral("none")), antigravityTranscript()));
}

void AntigravityTranscriptTest::aLongFile()
{
    const QByteArray filler =
        step(1, "GENERIC", "DONE", ",\"content\":\"" + QByteArray(400'000, 'x') + '"');
    const auto found =
        readTranscriptEnd(write(filler + step(2, "GENERIC", "CANCELED")), antigravityTranscript());
    QVERIFY(found && found->step);
    QCOMPARE(found->step->number, 2);
    // Too long to be the end of a turn that was broken off.
    QVERIFY(!readTranscriptEnd(write(filler), antigravityTranscript())->step);
}

QTEST_GUILESS_MAIN(AntigravityTranscriptTest)
#include "tst_antigravitytranscript.moc"
