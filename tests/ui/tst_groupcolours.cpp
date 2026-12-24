// The colours of the groups: chosen by hand, or given so that each has another one.
#include "ui/data/GroupColours.h"

#include <QSet>
#include <QTest>

using namespace highraven;

class GroupColoursTest : public QObject
{
    Q_OBJECT

private slots:
    void chosenByHand()
    {
        GroupColours colours;
        QCOMPARE(colours.chosen(GroupLevel::Project, "example/shop"), QString());
        colours.choose(GroupLevel::Project, "example/shop", "#112233");
        QCOMPARE(colours.chosen(GroupLevel::Project, "example/shop"), QStringLiteral("#112233"));
        // The same name at another level is another group.
        QCOMPARE(colours.chosen(GroupLevel::Machine, "example/shop"), QString());
        colours.choose(GroupLevel::Project, "example/shop", {});
        QCOMPARE(colours, GroupColours());
    }

    void eachGetsAnother()
    {
        GroupColours colours;
        QSet<QString> given;
        const auto name = [](size_t i) { return QStringLiteral("project-%1").arg(i); };
        for (size_t i = 0; i < kGroupPalette.size(); ++i) {
            QVERIFY(colours.give(GroupLevel::Project, name(i)));
            given << colours.given(GroupLevel::Project, name(i));
        }
        QCOMPARE(size_t(given.size()), kGroupPalette.size());
        // It keeps the one it has.
        const QString first = colours.given(GroupLevel::Project, name(0));
        QVERIFY(!colours.give(GroupLevel::Project, name(0)));
        QCOMPARE(colours.given(GroupLevel::Project, name(0)), first);
        // Another level starts anew, and more groups than colours share them.
        QVERIFY(colours.give(GroupLevel::Account, "work"));
        QCOMPARE(colours.given(GroupLevel::Account, "work"), first);
        QVERIFY(colours.give(GroupLevel::Project, "one-more"));
        QCOMPARE(colours.given(GroupLevel::Project, "one-more"), first);
    }

    void comesBack()
    {
        GroupColours colours;
        colours.choose(GroupLevel::Project, "example/shop", "#112233");
        colours.give(GroupLevel::Machine, "laptop");
        QCOMPARE(GroupColours::fromJson(colours.toJson()), colours);
        QCOMPARE(GroupColours::fromJson({}), GroupColours());
        const QJsonObject bad{{"chosen", QJsonObject{{"project=a", "red"}, {"project=b", 5}}}};
        QCOMPARE(GroupColours::fromJson(bad), GroupColours());
    }

    // Projects come and go for years.
    void doesNotGrowForever()
    {
        GroupColours colours;
        for (int i = 0; i < 1200; ++i)
            colours.give(GroupLevel::Project, QString::number(i));
        QVERIFY(colours.toJson().value("given").toObject().size() <= 500);
        QVERIFY(!colours.given(GroupLevel::Project, "1199").isEmpty());
    }
};

QTEST_GUILESS_MAIN(GroupColoursTest)
#include "tst_groupcolours.moc"

#include <cstddef>
