#include "protocol/PillLook.h"

#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;

class PillLookTest : public QObject
{
    Q_OBJECT

private slots:
    void saysWhatItShows();
    void isPlainUntilChosen();
    void goesThroughJson();
    void readsWhatItDoesNotKnow();
};

void PillLookTest::saysWhatItShows()
{
    using Shows = PillLook::Shows;
    QCOMPARE(PillLook().labelFor(u"laptop"_s), u"laptop"_s);
    QCOMPARE((PillLook{{}, Shows::Text, u"Lap"_s}.labelFor(u"laptop"_s)), u"Lap"_s);
    QCOMPARE((PillLook{{}, Shows::Text, {}}.labelFor(u"laptop"_s)), u"laptop"_s);
    QCOMPARE((PillLook{{}, Shows::Icon, u"Lap"_s}.labelFor(u"laptop"_s)), QString());
}

void PillLookTest::isPlainUntilChosen()
{
    PillLooks looks;
    QVERIFY(looks.of(u"machine"_s, u"laptop"_s).isPlain());
    const PillLook look{u"lucide:laptop"_s, PillLook::Shows::Icon, {}};
    looks.set(u"machine"_s, u"laptop"_s, look);
    QCOMPARE(looks.of(u"machine"_s, u"laptop"_s), look);
    QVERIFY(looks.of(u"account"_s, u"laptop"_s).isPlain()); // of another field
    looks.set(u"machine"_s, u"laptop"_s, {});
    QVERIFY(looks.isEmpty());
}

void PillLookTest::goesThroughJson()
{
    PillLooks looks;
    looks.set(u"machine"_s, u"laptop"_s, {u"lucide:laptop"_s, PillLook::Shows::Text, u"Lap"_s});
    looks.set(u"agent"_s, u"claude"_s, {u"brand:claude"_s, PillLook::Shows::Icon, {}});
    QCOMPARE(PillLooks::fromJson(looks.toJson()), looks);
}

void PillLookTest::readsWhatItDoesNotKnow()
{
    const QJsonArray json{
        QJsonObject{{"field"_L1, "machine"_L1},
                    {"value"_L1, "laptop"_L1},
                    {"icon"_L1, "newer:laptop"_L1},
                    {"shows"_L1, "hologram"_L1}},
        QJsonObject{{"field"_L1, "machine"_L1}, {"shows"_L1, "icon"_L1}}, // of nothing
        QJsonObject{{"field"_L1, "account"_L1},
                    {"value"_L1, "work"_L1},
                    {"shows"_L1, "text"_L1},
                    {"text"_L1, QString(100, u'x')}}};
    const PillLooks looks = PillLooks::fromJson(json);
    QCOMPARE(looks.of(u"machine"_s, u"laptop"_s),
             (PillLook{u"newer:laptop"_s, PillLook::Shows::Name, {}}));
    QCOMPARE(looks.of(u"account"_s, u"work"_s).text.size(), PillLook::kMostText);
    QCOMPARE(looks.toJson().size(), 2);
}

QTEST_GUILESS_MAIN(PillLookTest)
#include "tst_pilllook.moc"
