#include "platform/core/StartOptions.h"

#include <QTest>

using namespace highraven;

class StartOptionsTest : public QObject
{
    Q_OBJECT

private slots:
    void nothing();
    void commonOptions();
    void stopsAtTheProgramsOwn();
    void dataNeedsAFolder_data();
    void dataNeedsAFolder();
};

namespace
{

StartOptions parse(const QStringList &arguments)
{
    return StartOptions::parse(QStringList{QStringLiteral("program")} + arguments);
}

} // namespace

void StartOptionsTest::nothing()
{
    const StartOptions options = parse({});
    QVERIFY(!options.version);
    QVERIFY(!options.dataFolder);
    QVERIFY(options.rest.isEmpty());
    QVERIFY(options.error.isEmpty());
    QVERIFY(StartOptions::parse({}).rest.isEmpty());
}

void StartOptionsTest::commonOptions()
{
    const StartOptions options =
        parse({QStringLiteral("--data"), QStringLiteral("a folder"), QStringLiteral("--version")});
    QVERIFY(options.version);
    QCOMPARE(options.dataFolder, QStringLiteral("a folder"));
    QVERIFY(options.error.isEmpty());
}

void StartOptionsTest::stopsAtTheProgramsOwn()
{
    const QStringList own{QStringLiteral("summary"), QStringLiteral("--text"),
                          QStringLiteral("--version"), QStringLiteral("--data")};
    const StartOptions options =
        parse(QStringList{QStringLiteral("--data"), QStringLiteral("folder")} + own);
    QVERIFY(!options.version);
    QCOMPARE(options.dataFolder, QStringLiteral("folder"));
    QCOMPARE(options.rest, own);
    QVERIFY(options.error.isEmpty());
}

void StartOptionsTest::dataNeedsAFolder_data()
{
    QTest::addColumn<QStringList>("arguments");
    QTest::newRow("missing") << QStringList{QStringLiteral("--data")};
    QTest::newRow("empty") << QStringList{QStringLiteral("--data"), QString(),
                                          QStringLiteral("run")};
}

void StartOptionsTest::dataNeedsAFolder()
{
    QFETCH(QStringList, arguments);
    QVERIFY(!parse(arguments).error.isEmpty());
}

QTEST_GUILESS_MAIN(StartOptionsTest)
#include "tst_startoptions.moc"
