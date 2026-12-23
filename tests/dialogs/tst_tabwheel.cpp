#include "dialogs/TabWheel.h"

#include <QPointingDevice>
#include <QStyle>
#include <QStyleFactory>
#include <QTabBar>
#include <QTest>
#include <QWheelEvent>

#include <memory>

using namespace highraven;
using namespace Qt::StringLiterals;

// In every style that this system has, as each does something else by itself.
class TabWheelTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();
    void scrollsATabForEachNotch_data() { styles(); }
    void scrollsATabForEachNotch();
    void addsUpSmallMovements_data() { styles(); }
    void addsUpSmallMovements();
    void leavesTabsThatFit_data() { styles(); }
    void leavesTabsThatFit();
    void isThereOnce();

private:
    static void styles()
    {
        QTest::addColumn<QString>("style");
        for (const QString &style : QStyleFactory::keys())
            QTest::newRow(qPrintable(style)) << style;
    }

    void fill(int tabs)
    {
        for (int i = 0; i < tabs; ++i)
            m_bar->addTab(u"Dashboard %1"_s.arg(i));
        m_bar->setCurrentIndex(0);
        // Room for some of 20 tabs and for both of two, however wide the font of this system is.
        m_bar->resize(4 * m_bar->tabRect(0).width(), m_bar->sizeHint().height());
        m_bar->show();
        QCoreApplication::processEvents();
    }

    // Where the tabs are after the wheel turned: less is further to the right.
    int turned(QPoint angle, Qt::ScrollPhase phase = Qt::NoScrollPhase)
    {
        // A touchpad, with pixels too: Qt treats one unlike a mouse.
        static const QPointingDevice touchpad(
            u"touchpad"_s, 1, QInputDevice::DeviceType::TouchPad,
            QPointingDevice::PointerType::Finger,
            QInputDevice::Capability::Scroll | QInputDevice::Capability::PixelScroll, 1, 3);
        const QPointF at(m_bar->rect().center());
        QWheelEvent event(
            at, m_bar->mapToGlobal(at), phase == Qt::NoScrollPhase ? QPoint() : angle, angle,
            Qt::NoButton, Qt::NoModifier, phase, false, Qt::MouseEventNotSynthesized,
            phase == Qt::NoScrollPhase ? QPointingDevice::primaryPointingDevice() : &touchpad);
        QCoreApplication::sendEvent(m_bar.get(), &event);
        return m_bar->tabRect(0).x();
    }

    std::unique_ptr<QStyle> m_style;
    std::unique_ptr<QTabBar> m_bar;
};

void TabWheelTest::init()
{
    m_bar = std::make_unique<QTabBar>();
    if (QTest::currentDataTag()) {
        QFETCH(QString, style);
        m_style.reset(QStyleFactory::create(style));
        m_bar->setStyle(m_style.get());
    }
    m_bar->setUsesScrollButtons(true);
    m_bar->setExpanding(false);
    TabWheel::scroll(m_bar.get());
}

void TabWheelTest::cleanup()
{
    m_bar.reset();
    m_style.reset();
}

void TabWheelTest::scrollsATabForEachNotch()
{
    fill(20);
    const int start = m_bar->tabRect(0).x();
    const int first = turned({0, -120});
    QVERIFY(first < start);
    const int second = turned({0, -120});
    QVERIFY(second < first);
    QVERIFY(turned({0, 120}) > second);
    for (int i = 0; i < 30; ++i)
        turned({120, 0}); // sideways too, as far as the first tab
    QCOMPARE(m_bar->tabRect(0).x(), start);
    QVERIFY(turned({-360, 0}) < second);
    QCOMPARE(m_bar->currentIndex(), 0);
}

void TabWheelTest::addsUpSmallMovements()
{
    fill(20);
    const int start = m_bar->tabRect(0).x();
    QCOMPARE(turned({-50, 0}, Qt::ScrollBegin), start);
    QCOMPARE(turned({-50, 0}, Qt::ScrollUpdate), start);
    const int moved = turned({-50, 0}, Qt::ScrollUpdate);
    QVERIFY(moved < start);
    // What is left of a movement counts neither for the next one nor for the way back.
    QCOMPARE(turned({-100, 0}, Qt::ScrollBegin), moved);
    QCOMPARE(turned({100, 0}, Qt::ScrollUpdate), moved);
    QVERIFY(turned({0, 40}, Qt::ScrollUpdate) > moved);
    QCOMPARE(m_bar->currentIndex(), 0);
}

void TabWheelTest::leavesTabsThatFit()
{
    fill(2);
    const int start = m_bar->tabRect(0).x();
    QCOMPARE(turned({0, -240}), start);
    QCOMPARE(turned({-240, 0}), start);
    QCOMPARE(m_bar->currentIndex(), 0);
}

void TabWheelTest::isThereOnce()
{
    TabWheel::scroll(m_bar.get());
    QCOMPARE(m_bar->findChildren<TabWheel *>().size(), 1);
}

QTEST_MAIN(TabWheelTest)
#include "tst_tabwheel.moc"
