#include "FakeHotkey.h"

#include <QSignalSpy>
#include <QTest>

using namespace highraven;

class GlobalHotkeyTest : public QObject
{
    Q_OBJECT

private slots:
    void takesAndGivesBack()
    {
        testing::FakeHotkeys keys;
        const auto hotkey = keys.hotkey();
        const QSignalSpy pressed(hotkey.get(), &GlobalHotkey::activated);
        QVERIFY(hotkey->setShortcut(QKeySequence("Alt+Shift+H")));
        QCOMPARE(keys.taken, QKeySequence("Alt+Shift+H"));
        keys.press();
        QCOMPARE(pressed.size(), 1);
        QVERIFY(hotkey->setShortcut({}));
        QVERIFY(keys.taken.isEmpty());
        QVERIFY(hotkey->shortcut().isEmpty());
    }

    void refusedKeyLeavesTheOther()
    {
        testing::FakeHotkeys keys;
        keys.ofAnother = QKeySequence("Ctrl+Alt+K");
        const auto hotkey = keys.hotkey();
        QVERIFY(hotkey->setShortcut(QKeySequence("F9")));
        QString error;
        QVERIFY(!hotkey->setShortcut(keys.ofAnother, &error));
        QVERIFY2(error.contains("another program"), qPrintable(error));
        QCOMPARE(keys.taken, QKeySequence("F9"));
        QCOMPARE(hotkey->shortcut(), QKeySequence("F9"));
    }

    void leavesTypingAlone_data()
    {
        QTest::addColumn<QString>("key");
        QTest::addColumn<bool>("isFine");
        QTest::newRow("letter") << "H" << false;
        QTest::newRow("capital") << "Shift+H" << false;
        QTest::newRow("space") << "Space" << false;
        QTest::newRow("function key") << "Shift+F5" << true;
        QTest::newRow("control") << "Ctrl+H" << true;
        QTest::newRow("meta") << "Meta+H" << true;
    }
    void leavesTypingAlone()
    {
        QFETCH(const QString, key);
        QFETCH(const bool, isFine);
        testing::FakeHotkeys keys;
        const auto hotkey = keys.hotkey();
        QString error;
        QCOMPARE(hotkey->setShortcut(QKeySequence(key), &error), isFine);
        QCOMPARE(error.isEmpty(), isFine);
        QCOMPARE(keys.taken.isEmpty(), !isFine);
    }
};

QTEST_MAIN(GlobalHotkeyTest)
#include "tst_globalhotkey.moc"
