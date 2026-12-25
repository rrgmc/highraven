// Copied from tests/tst_windowplacement.cpp of favdir (https://github.com/rrgmc/favdir), and
// extended. Copyright (c) 2026 Rangel Reale, MIT license: licenses/favdir.txt WindowPlacement: one
// name per monitor setup, and a saved geometry kept on the screens there are, also on a screen left
// of the primary one, at negative coordinates.
#include "platform/gui/WindowPlacement.h"

#include <QScreen>
#include <QTest>
#include <QWidget>

using namespace highraven;

class TestWindowPlacement : public QObject
{
    Q_OBJECT

private slots:
    void setupKey()
    {
        const QRect primary(0, 0, 3440, 1440);
        const QRect left(-2560, 0, 2560, 1080);
        QCOMPARE(placement::setupKey({primary, left}),
                 QStringLiteral("2560x1080-2560+0,3440x1440+0+0"));
        // The order the screens come in does not matter.
        QCOMPARE(placement::setupKey({left, primary}), placement::setupKey({primary, left}));
        // With the primary monitor switched away, the setup is another one.
        QCOMPARE(placement::setupKey({QRect(0, 0, 2560, 1080)}), QStringLiteral("2560x1080+0+0"));
    }

    void placed_data()
    {
        QTest::addColumn<QRect>("saved");
        QTest::addColumn<QList<QRect>>("available");
        QTest::addColumn<QRect>("expected");

        const QRect primary(0, 0, 3440, 1392);
        const QRect left(-2560, 0, 2560, 1032);
        const QList<QRect> both{primary, left};

        QTest::newRow("on the primary screen")
            << QRect(1000, 385, 1055, 810) << both << QRect(1000, 385, 1055, 810);
        QTest::newRow("on the left screen")
            << QRect(-2000, 100, 1000, 700) << both << QRect(-2000, 100, 1000, 700);
        // With the primary monitor switched away, the left one is the primary, at the origin.
        const QList<QRect> leftAlone{QRect(0, 0, 2560, 1032)};
        QTest::newRow("primary switched away, kept inside")
            << QRect(1000, 385, 1055, 810) << leftAlone << QRect(1000, 214, 1055, 810);
        QTest::newRow("screen gone, centered on the primary")
            << QRect(-2000, 100, 1000, 700) << leftAlone << QRect(780, 166, 1000, 700);
        QTest::newRow("too tall for the screen")
            << QRect(-2000, 100, 1000, 1200) << both << QRect(-2000, 31, 1000, 993);
        QTest::newRow("past the right edge")
            << QRect(3000, 200, 800, 600) << both << QRect(2632, 200, 800, 600);
        QTest::newRow("title bar above the top")
            << QRect(500, 5, 800, 600) << both << QRect(500, 31, 800, 600);
        // The center below the left screen: it goes to the screen it overlaps most.
        QTest::newRow("center on no screen")
            << QRect(-900, 900, 1000, 400) << both << QRect(-1008, 624, 1000, 400);
    }

    void placed()
    {
        QFETCH(QRect, saved);
        QFETCH(QList<QRect>, available);
        QFETCH(QRect, expected);
        const QMargins frame(8, 31, 8, 8);
        QCOMPARE(placement::placed(saved, available, frame), expected);
    }

    void keepsAWindow()
    {
        const QRect screen = QGuiApplication::primaryScreen()->availableGeometry();
        std::optional<WindowPlace> saved;
        QString setup;
        const auto load = [&](const QString &) { return saved; };
        const auto save = [&](const QString &key, const WindowPlace &place) {
            setup = key;
            saved = place;
        };
        const QRect first(screen.left() + 60, screen.top() + 70, 300, 200);
        {
            QWidget window;
            window.resize(300, 200);
            WindowKeeper keeper(&window, load, save);
            keeper.restore(); // nothing saved yet
            keeper.save();    // hidden, so nothing to say
            QVERIFY(!saved);
            window.show();
            window.setGeometry(first);
            keeper.save();
            QVERIFY(saved);
            QCOMPARE(saved->geometry, first);
            QCOMPARE(setup, placement::currentSetup());
            window.showMaximized();
            keeper.save();
            QVERIFY(saved->maximized);
            QCOMPARE(saved->geometry, first);
        }
        QWidget window;
        WindowKeeper keeper(&window, load, save);
        keeper.restore();
        window.show();
        QVERIFY(window.isMaximized());
        QCOMPARE(window.normalGeometry(), first);
        // It is placed once, and then belongs to the user.
        window.showNormal();
        window.hide();
        window.move(screen.left() + 90, screen.top() + 90);
        const QRect moved = window.geometry();
        keeper.restore();
        QCOMPARE(window.geometry(), moved);
    }
};

QTEST_MAIN(TestWindowPlacement)
#include "tst_windowplacement.moc"
