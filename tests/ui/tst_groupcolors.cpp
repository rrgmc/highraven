// The colors of the groups: chosen by hand, or given so that each has another one.
#include "ui/data/GroupColors.h"

#include <QSet>
#include <QTest>

using namespace highraven;

class GroupColorsTest : public QObject
{
    Q_OBJECT

private slots:
    void chosenByHand()
    {
        GroupColors colors;
        QCOMPARE(colors.chosen(GroupLevel::Project, "example/shop"), QString());
        colors.choose(GroupLevel::Project, "example/shop", "#112233");
        QCOMPARE(colors.chosen(GroupLevel::Project, "example/shop"), QStringLiteral("#112233"));
        // The same name at another level is another group.
        QCOMPARE(colors.chosen(GroupLevel::Machine, "example/shop"), QString());
        colors.choose(GroupLevel::Project, "example/shop", {});
        QCOMPARE(colors, GroupColors());
    }

    void eachGetsAnother()
    {
        GroupColors colors;
        QSet<QString> given;
        const auto name = [](size_t i) { return QStringLiteral("project-%1").arg(i); };
        for (size_t i = 0; i < kGroupPalette.size(); ++i) {
            QVERIFY(colors.give(GroupLevel::Project, name(i)));
            given << colors.given(GroupLevel::Project, name(i));
        }
        QCOMPARE(size_t(given.size()), kGroupPalette.size());
        // It keeps the one it has.
        const QString first = colors.given(GroupLevel::Project, name(0));
        QVERIFY(!colors.give(GroupLevel::Project, name(0)));
        QCOMPARE(colors.given(GroupLevel::Project, name(0)), first);
        // Another level starts anew, and more groups than colors share them.
        QVERIFY(colors.give(GroupLevel::Account, "work"));
        QCOMPARE(colors.given(GroupLevel::Account, "work"), first);
        QVERIFY(colors.give(GroupLevel::Project, "one-more"));
        QCOMPARE(colors.given(GroupLevel::Project, "one-more"), first);
    }

    void comesBack()
    {
        GroupColors colors;
        colors.choose(GroupLevel::Project, "example/shop", "#112233");
        colors.give(GroupLevel::Machine, "laptop");
        QCOMPARE(GroupColors::fromJson(colors.toJson()), colors);
        QCOMPARE(GroupColors::fromJson({}), GroupColors());
        const QJsonObject bad{{"chosen", QJsonObject{{"project=a", "red"}, {"project=b", 5}}}};
        QCOMPARE(GroupColors::fromJson(bad), GroupColors());
    }

    // Projects come and go for years.
    void doesNotGrowForever()
    {
        GroupColors colors;
        for (int i = 0; i < 1200; ++i)
            colors.give(GroupLevel::Project, QString::number(i));
        QVERIFY(colors.toJson().value("given").toObject().size() <= 500);
        QVERIFY(!colors.given(GroupLevel::Project, "1199").isEmpty());
    }
};

QTEST_GUILESS_MAIN(GroupColorsTest)
#include "tst_groupcolors.moc"

#include <cstddef>
