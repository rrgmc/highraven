// What the UI knows of the levels of attention and the switches: the list of its collector, and
// what is changed from here.
#include "Fakes.h"
#include "support/Wait.h"

#include <QSignalSpy>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;

namespace
{

// Nothing of it is in the program.
AttentionTable ownTable()
{
    AttentionTable table;
    table.levels = {{.choice = {.id = "usual", .name = "As Usual", .isDefault = true}},
                    {.choice = {.id = "later", .name = "Later", .about = "Not today."},
                     .counts = AttentionLevel::Counts::None,
                     .isDimmed = true}};
    table.switches = {{.choice = {.id = "starred", .name = "Starred"}}};
    return table;
}

} // namespace

class AttentionDataTest : public QObject
{
    Q_OBJECT

private slots:
    void theListOfTheCollector()
    {
        const TestServer server(TestServer::Config{.attention = ownTable()});
        FakeChoice choice(server.place(), kToken, TestServer::identity().fingerprint());
        CollectorData data(choice, quickClient());
        QVERIFY(data.attention().isEmpty());
        QSignalSpy told(&data, &CollectorData::attentionChanged);
        data.start();
        QTRY_VERIFY(!data.attention().isEmpty());
        QCOMPARE(data.attention(), ownTable().choices());
        QCOMPARE(told.count(), 1);

        // Another collector has its own. Nothing of the last one is offered meanwhile.
        const TestServer other(quickStream());
        choice.known[0].id = "another";
        choice.known[0].address = other.place();
        emit choice.currentChanged();
        QVERIFY(data.attention().isEmpty());
        QCOMPARE(told.count(), 2);
        QTRY_VERIFY(!data.attention().isEmpty());
        QCOMPARE(data.attention(), AttentionTable::builtIn().choices());
    }

    void changesFromHere()
    {
        TestServer server(TestServer::Config{.attention = ownTable()});
        Script script("s1");
        server.board.setTime(kNoon);
        server.board->apply({script.turn(kNoon - 1min)});
        FakeChoice choice(server.place(), kToken, TestServer::identity().fingerprint());
        CollectorData data(choice, quickClient());
        const QSignalSpy failed(&data, &CollectorData::commandFailed);
        data.start();
        QTRY_VERIFY(data.isLive() && data.find(script.key()));
        const auto attention = [&] { return data.find(script.key())->session.attention; };

        data.setAttention(script.key(), "later", "The vendor");
        QTRY_VERIFY(attention());
        QCOMPARE(attention()->level, QStringLiteral("later"));
        QCOMPARE(attention()->note, QStringLiteral("The vendor"));
        QVERIFY(attention()->dimmed && !attention()->counts);
        QVERIFY(data.find(script.key())->session.isApart());
        data.setAttention(script.key(), "later", QString());
        QTRY_COMPARE(attention()->note, QString());
        data.setAttention(script.key(), "usual");
        QTRY_VERIFY(!attention());

        data.setSwitch(script.key(), "starred", true);
        QTRY_COMPARE(data.find(script.key())->session.switches, QStringList{"starred"});
        data.setSwitch(script.key(), "starred", false);
        QTRY_VERIFY(data.find(script.key())->session.switches.isEmpty());
        QVERIFY(failed.isEmpty());

        data.setAttention(script.key(), "gone");
        QTRY_COMPARE(failed.size(), 1);
    }
};

QTEST_GUILESS_MAIN(AttentionDataTest)
#include "tst_attentiondata.moc"
