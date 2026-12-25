// Our status line in the settings of Antigravity's command line, always in a scratch folder.
#include "watcher/AntigravityStatusLine.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

using namespace highraven;
using namespace Qt::StringLiterals;

namespace
{

const QByteArray kTheirs = "{\n  \"model\": \"x\",\n  \"scale\": 1.50\n}\n";

} // namespace

class AntigravityStatusLineTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void besideOtherSettings();
    void aNewFile();
    void withoutTheCommandLine();
    void leavesAnotherAlone_data();
    void leavesAnotherAlone();
    void leavesABrokenFileAlone_data();
    void leavesABrokenFileAlone();
    void aProgramThatMoved();
    void besideATestCopy();

private:
    QString file() const { return m_folder->filePath(u"antigravity-cli/settings.json"_s); }
    QByteArray read() const
    {
        QFile in(file());
        return in.open(QIODevice::ReadOnly) ? in.readAll() : QByteArray();
    }
    void write(const QByteArray &text) const
    {
        QFile out(file());
        if (!out.open(QIODevice::WriteOnly) || out.write(text) != text.size())
            qFatal("cannot write");
    }
    QJsonObject line() const
    {
        return QJsonDocument::fromJson(read()).object()["statusLine"_L1].toObject();
    }
    AntigravityStatusLine ours(const QStringList &dataOption = {},
                               const QString &hook = u"/opt/x/highraven-hook"_s) const
    {
        return AntigravityStatusLine(m_folder->filePath(u"config"_s), {hook, dataOption});
    }

    std::unique_ptr<QTemporaryDir> m_folder;
};

void AntigravityStatusLineTest::init()
{
    m_folder = std::make_unique<QTemporaryDir>();
    QVERIFY(QDir(m_folder->path()).mkpath(u"config"_s));
    QVERIFY(QDir(m_folder->path()).mkpath(u"antigravity-cli"_s));
}

void AntigravityStatusLineTest::besideOtherSettings()
{
    write(kTheirs);
    QVERIFY(ours().isOutdated());
    const FileChange change = ours().install();
    QVERIFY2(change.error.isEmpty(), qPrintable(change.error));
    QVERIFY(change.changed);
    QFile backup(change.backup);
    QVERIFY(backup.open(QIODevice::ReadOnly));
    QCOMPARE(backup.readAll(), kTheirs);
    backup.close(); // uninstall() can write one of the same name, which Windows refuses while open
    QVERIFY(read().contains("\"scale\": 1.50"));
    QCOMPARE(line()["type"_L1].toString(), u"command"_s);
    QVERIFY(line()["stack_with_default"_L1].toBool()); // the built-in one stays
    QVERIFY(line()["command"_L1].toString().endsWith(
        "highraven-hook --agent antigravity --status-line"_L1));
    QVERIFY(!ours().isOutdated());
    QVERIFY(!ours().install().changed);
    QVERIFY(ours().uninstall().changed);
    QCOMPARE(read(), kTheirs);
    QVERIFY(!ours().uninstall().changed);
}

void AntigravityStatusLineTest::aNewFile()
{
    QVERIFY(ours().isOutdated());
    QVERIFY(!ours().uninstall().changed);
    QVERIFY(ours().install().changed);
    QVERIFY(!line().isEmpty());
    QVERIFY(ours().uninstall().changed);
    QCOMPARE(QJsonDocument::fromJson(read()).object(), QJsonObject());
}

void AntigravityStatusLineTest::withoutTheCommandLine()
{
    QVERIFY(QDir(m_folder->path()).rmdir(u"antigravity-cli"_s));
    QVERIFY(ours().file().isEmpty());
    QVERIFY(!ours().isOutdated());
    const FileChange change = ours().install();
    QVERIFY(!change.changed);
    QCOMPARE(change.error, QString());
    QVERIFY(!QFile::exists(m_folder->filePath(u"antigravity-cli"_s)));
}

void AntigravityStatusLineTest::leavesAnotherAlone_data()
{
    QTest::addColumn<QByteArray>("text");
    QTest::newRow("a command") << QByteArray(
        R"({"statusLine": {"type": "command", "command": "~/bin/line.sh"}})");
    QTest::newRow("one that is turned off")
        << QByteArray(R"({"statusLine": {"command": "line", "enabled": false}})");
    QTest::newRow("no command") << QByteArray(R"({"statusLine": {}})");
    QTest::newRow("another shape") << QByteArray(R"({"statusLine": true})");
}

void AntigravityStatusLineTest::leavesAnotherAlone()
{
    QFETCH(QByteArray, text);
    write(text);
    QVERIFY(!ours().isOutdated());
    for (const FileChange &change : {ours().install(), ours().uninstall()}) {
        QVERIFY(!change.changed);
        QCOMPARE(change.error, QString());
    }
    QCOMPARE(read(), text);
}

void AntigravityStatusLineTest::leavesABrokenFileAlone_data()
{
    QTest::addColumn<QByteArray>("text");
    QTest::newRow("cut off") << QByteArray("{\"model\": ");
    QTest::newRow("a list") << QByteArray("[]");
    QTest::newRow("twice") << QByteArray("{\"statusLine\": {}, \"statusLine\": {}}");
}

void AntigravityStatusLineTest::leavesABrokenFileAlone()
{
    QFETCH(QByteArray, text);
    write(text);
    QVERIFY(!ours().isOutdated()); // nothing that installing again would mend
    QVERIFY(ours().install().error.contains("was not changed"_L1));
    QVERIFY(ours().uninstall().error.contains("was not changed"_L1));
    QCOMPARE(read(), text);
}

// What I chose for it stays.
void AntigravityStatusLineTest::aProgramThatMoved()
{
    write(R"({"statusLine": {"command": "/old/highraven-hook --agent antigravity --status-line",)"
          R"( "enabled": false, "padding": 1}})");
    QVERIFY(ours().isOutdated());
    QVERIFY(ours().install().changed);
    QVERIFY(!line()["command"_L1].toString().contains("old"_L1));
    QVERIFY(!line()["enabled"_L1].toBool(true));
    QCOMPARE(line()["padding"_L1].toInt(), 1);
    QVERIFY(!line().contains("stack_with_default"_L1));
    QVERIFY(!ours().isOutdated());
}

// There is room for one, so the first stays.
void AntigravityStatusLineTest::besideATestCopy()
{
    const AntigravityStatusLine test = ours({u"--data"_s, m_folder->filePath(u"data"_s)});
    QVERIFY(ours().install().changed);
    const QByteArray before = read();
    QVERIFY(!test.isOutdated());
    QVERIFY(!test.install().changed);
    QVERIFY(!test.uninstall().changed);
    QCOMPARE(read(), before);
}

QTEST_GUILESS_MAIN(AntigravityStatusLineTest)
#include "tst_antigravitystatusline.moc"
