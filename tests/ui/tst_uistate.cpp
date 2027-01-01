// What the windows look like, and its file.
#include "ui/dashboard/UiState.h"

#include <QTemporaryDir>
#include <QTest>

using namespace highraven;

class UiStateTest : public QObject
{
    Q_OBJECT

private slots:
    void savesAndLoads()
    {
        const QTemporaryDir folder;
        const QString file = folder.filePath("ui/state.json");
        UiState state(file);
        QVERIFY(!state.load());
        state.open = {"a", "b"};
        state.detached = {"c"};
        state.current = "b";
        state.foldsBranches = true;
        state.foldsSummaries = true;
        QVERIFY(state.showsHiddenTitleBars);
        state.hidesTitleBars = true;
        state.showsHiddenTitleBars = false;
        state.setPlace("main", "desk", {QRect(10, 20, 300, 200), true});
        QVERIFY(state.save());

        UiState again(file);
        QVERIFY(again.load());
        QCOMPARE(again.open, state.open);
        QCOMPARE(again.detached, state.detached);
        QCOMPARE(again.current, state.current);
        QVERIFY(again.foldsBranches);
        QVERIFY(again.foldsSummaries);
        QVERIFY(again.hidesTitleBars);
        QVERIFY(!again.showsHiddenTitleBars);
        QVERIFY(again.place("main", "desk")->maximized);
        // A setup never seen starts from the last one.
        QCOMPARE(again.place("main", "train")->geometry, QRect(10, 20, 300, 200));
        again.setPlace("main", "train", {QRect(0, 0, 100, 100), false});
        QCOMPARE(again.place("main", "train")->geometry, QRect(0, 0, 100, 100));
        QCOMPARE(again.place("main", "desk")->geometry, QRect(10, 20, 300, 200));
        QVERIFY(!again.place("other", "desk"));
        again.forget("main");
        QVERIFY(!again.place("main", "desk"));
    }
};

QTEST_GUILESS_MAIN(UiStateTest)
#include "tst_uistate.moc"
