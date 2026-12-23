#include "dialogs/TabList.h"

#include "support/Wait.h"

#include <QMenu>
#include <QTabBar>
#include <QTabWidget>

#include <memory>

using namespace highraven;
using namespace Qt::StringLiterals;

class TabListTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        m_tabs = std::make_unique<QTabWidget>();
        m_tabs->setDocumentMode(true);
        m_tabs->setUsesScrollButtons(true);
        TabList::addTo(m_tabs.get());
        for (int i = 0; i < 12; ++i)
            m_tabs->addTab(new QWidget, u"Dashboard %1"_s.arg(i));
        m_tabs->resize(300, 200);
        m_tabs->show();
    }
    void cleanup() { m_tabs.reset(); }

    void isThereOnlyWhileTabsDoNotFit()
    {
        QTRY_VERIFY(list()->isVisible());
        QTRY_VERIFY(m_tabs->tabBar()->geometry().right() < list()->geometry().left());
        QVERIFY(m_tabs->rect().contains(list()->geometry()));
        m_tabs->resize(3000, 200);
        QTRY_VERIFY(!list()->isVisible());
        QCOMPARE(m_tabs->cornerWidget(Qt::TopRightCorner), nullptr);
        // Too narrow for 12 tabs and wide enough for two, however wide the font of this system is.
        m_tabs->resize(4 * m_tabs->tabBar()->tabRect(0).width(), 200);
        QTRY_VERIFY(list()->isVisible());
        while (m_tabs->count() > 2)
            m_tabs->removeTab(0);
        QTRY_VERIFY(!list()->isVisible());
    }

    void goesToTheTab()
    {
        QTRY_VERIFY(list()->isVisible());
        QMenu *menu = open();
        QCOMPARE(menu->actions().size(), 12);
        QVERIFY(menu->actions().at(0)->isChecked());
        QVERIFY(!menu->actions().at(9)->isChecked());
        menu->actions().at(9)->trigger();
        QCOMPARE(m_tabs->currentIndex(), 9);
        QTRY_VERIFY(m_tabs->tabBar()->rect().contains(m_tabs->tabBar()->tabRect(9).center()));
        menu->close();
    }

    void leavesTabsThatChangedMeanwhile()
    {
        QTRY_VERIFY(list()->isVisible());
        QMenu *menu = open();
        m_tabs->removeTab(3);
        menu->actions().at(9)->trigger();
        QCOMPARE(m_tabs->currentIndex(), 0);
        menu->close();
    }

private:
    TabList *list() const { return m_tabs->findChild<TabList *>(); }
    QMenu *open() const
    {
        list()->click();
        return list()->findChild<QMenu *>(u"tabListMenu"_s);
    }

    std::unique_ptr<QTabWidget> m_tabs;
};

QTEST_MAIN(TabListTest)
#include "tst_tablist.moc"
