// The details of a session beside its list, or over it in a narrow panel.
#include "InMemorySessionPanelFixture.h"
#include "support/VirtualTime.h"
#include "ui/sessions/SessionDetails.h"
#include "ui/sessions/SessionSide.h"

#include <QJsonArray>
#include <QSignalSpy>
#include <QSplitter>
#include <QToolButton>

#include <chrono>

using namespace highraven;
using namespace highraven::testing;

class DetailsBesideTest : public InMemorySessionPanelFixture
{
    Q_OBJECT

public:
    static void initMain() { VirtualTime::installForGui(); }

private slots:
    void oneClick()
    {
        begin(1000);
        QVERIFY(!side()->isVisible());
        click("Third");
        QVERIFY(side()->isVisible() && list()->isVisible());
        QCOMPARE(side()->session(), three->key());
        QVERIFY(side()->x() > list()->x());
        click("First"); // the next one takes its place
        QCOMPARE(side()->session(), one->key());
        QTest::keyClick(list(), Qt::Key_Down);
        QCOMPARE(side()->session(), two->key());
        QVERIFY(!windowNamed("sessionDetails"));

        side()->findChild<QToolButton *>("closeDetails")->click();
        QVERIFY(!side()->isVisible() && !side()->isOpen());
        click("First");
        QVERIFY(side()->isVisible());
        QTest::keyClick(list(), Qt::Key_Escape);
        QVERIFY(!side()->isVisible());
        // The keys alone do not open it.
        QTest::keyClick(list(), Qt::Key_Down);
        QVERIFY(!side()->isVisible());
    }

    void offAtFirst()
    {
        start();
        panel->resize(1000, 500);
        click("Third");
        QVERIFY(!side()->isVisible());
        panel->setSettings({{"details_beside", true}});
        click("Third");
        QVERIFY(side()->isVisible());
        panel->setSettings({});
        QVERIFY(!side()->isVisible());
    }

    // The first click of a double click makes the list narrower, and its rows higher. The second
    // one is then on another row.
    void aDoubleClickOpensTheWindow()
    {
        begin(1000);
        const QPoint at = middleOf(list(), "Third");
        QTest::mouseClick(list()->viewport(), Qt::LeftButton, Qt::NoModifier, at);
        QVERIFY(side()->isVisible());
        QTest::mouseDClick(list()->viewport(), Qt::LeftButton, Qt::NoModifier, at);
        auto *details = qobject_cast<SessionDetails *>(windowNamed("sessionDetails"));
        QVERIFY(details);
        QCOMPARE(details->session(), three->key());
        details->close();
    }

    void movesToAWindow()
    {
        begin(1000);
        click("Third");
        side()->findChild<QToolButton *>("detailsWindow")->click();
        QVERIFY(!side()->isVisible());
        auto *details = qobject_cast<SessionDetails *>(windowNamed("sessionDetails"));
        QVERIFY(details);
        QCOMPARE(details->session(), three->key());
        details->close();
    }

    void keepsItsWidth()
    {
        begin(1000);
        click("Third");
        QSignalSpy saved(panel.get(), &PanelWidget::settingsChanged);
        auto *splitter = panel->findChild<QSplitter *>("detailsSplitter");
        const int before = side()->width();
        QTRY_VERIFY(splitter->handle(1)->x() > 0);
        QTest::mousePress(splitter->handle(1), Qt::LeftButton, {}, QPoint(0, 50));
        QTest::mouseMove(splitter->handle(1), QPoint(-50, 50));
        QTest::mouseRelease(splitter->handle(1), Qt::LeftButton, {}, QPoint(0, 50));
        QVERIFY(side()->width() > before + 30);
        QVERIFY(!saved.isEmpty());
        const int share = panel->settings().value("details_share").toInt();
        QVERIFY(share > 50);
        const int width = side()->width();
        begin(1000, share);
        click("Third");
        QVERIFY2(qAbs(side()->width() - width) < 20,
                 qPrintable(QStringLiteral("%1, not %2").arg(side()->width()).arg(width)));
    }

    void overANarrowList()
    {
        begin(500);
        click("Third");
        m_time.advance(std::chrono::milliseconds(QApplication::doubleClickInterval()));
        QVERIFY(side()->isVisible()); // once it cannot be a double click
        QVERIFY(!list()->isVisible());
        QCOMPARE(side()->width(), panel->width());
        panel->resize(1000, 500);
        QVERIFY(list()->isVisible() && side()->isVisible());
        panel->resize(500, 500);
        QVERIFY(!list()->isVisible());
        QTest::keyClick(side(), Qt::Key_Escape);
        QVERIFY(list()->isVisible() && !side()->isVisible());

        const QPoint at = middleOf(list(), "Third");
        QTest::mouseClick(list()->viewport(), Qt::LeftButton, Qt::NoModifier, at);
        QTest::mouseDClick(list()->viewport(), Qt::LeftButton, Qt::NoModifier, at);
        auto *details = qobject_cast<SessionDetails *>(windowNamed("sessionDetails"));
        QVERIFY(details);
        details->close();
    }

private:
    void begin(int width, int share = 50)
    {
        if (live->data().isLive())
            panel = live->make("sessions", {{"details_beside", true}, {"details_share", share}});
        else
            start({{"details_beside", true}, {"details_share", share}});
        show();
        panel->resize(width, 500);
        QCOMPARE(list()->model()->rowCount(), 5);
    }
    SessionSide *side() const { return panel->findChild<SessionSide *>("sessionSide"); }

    VirtualTime &m_time = VirtualTime::get();
};

QTEST_MAIN(DetailsBesideTest)
#include "tst_detailsbeside.moc"
