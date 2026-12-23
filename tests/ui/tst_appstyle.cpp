#include "support/Wait.h"
#include "ui/dashboard/Dashboard.h"
#include "ui/dashboard/DashboardTabBar.h"
#include "ui/style/AppStyle.h"
#include "ui/style/Icons.h"

#include <QCommonStyle>
#include <QImage>
#include <QPainter>
#include <QStyleFactory>
#include <QStyleOptionTab>
#include <QTabWidget>
#include <QToolBar>
#include <QToolButton>

#include <algorithm>

using namespace highraven;

namespace
{

class TabBar : public DashboardTabBar
{
public:
    // What a tab shows of its name.
    QString shown(int index) const
    {
        QStyleOptionTab option;
        initStyleOption(&option, index);
        return option.text;
    }
};

// Fills everything with the accent that it is given.
class AccentStyle : public QCommonStyle
{
public:
    void drawPrimitive(PrimitiveElement, const QStyleOption *option, QPainter *painter,
                       const QWidget *) const override
    {
        painter->fillRect(option->rect, option->palette.accent());
    }
};

Dashboard named(const QString &name, const QString &colour)
{
    Dashboard dashboard;
    dashboard.id = name;
    dashboard.name = name;
    dashboard.colour = colour;
    return dashboard;
}

} // namespace

class AppStyleTest : public QObject
{
    Q_OBJECT

private slots:
    void tabsShowTheirNames_data() { bases(); }
    void noCloseButtonUnderTheArrows_data() { bases(); }
    void raisedButtonsShowTheirEdge_data() { bases(); }
    void formTabsFillTheirTrack_data() { bases(); }
    void tabGroupsKeepTheEmptyPart_data() { bases(); }

    // Also in a window behind another, which Windows gives the window's colour as accent in the
    // dark.
    void ticksKeepTheirFill()
    {
        AppStyle style;
        style.setBaseStyle(new AccentStyle);
        const QColor accent(50, 166, 255);
        for (const QStyle::PrimitiveElement element :
             {QStyle::PE_IndicatorCheckBox, QStyle::PE_IndicatorRadioButton}) {
            QStyleOptionButton option;
            option.rect = QRect(0, 0, 20, 20);
            option.palette.setColor(QPalette::Active, QPalette::Accent, accent);
            option.palette.setColor(QPalette::Inactive, QPalette::Accent, QColor(30, 30, 30));
            option.palette.setCurrentColorGroup(QPalette::Inactive);
            QImage image(20, 20, QImage::Format_ARGB32_Premultiplied);
            QPainter painter(&image);
            style.drawPrimitive(element, &option, &painter);
            painter.end();
            QCOMPARE(image.pixelColor(10, 10), accent);
        }
    }

    // With room for all, no name is cut, with a colour dot or without.
    void tabsShowTheirNames()
    {
        QFETCH(QString, base);
        AppStyle style;
        style.setBaseStyle(QStyleFactory::create(base));
        TabBar tabs;
        tabs.setStyle(&style);
        const QStringList names{"Work", "Home projects", "New dashboard"};
        tabs.insertDashboard(0, named(names[0], "#3b82f6"));
        tabs.insertDashboard(1, named(names[1], "#22c55e"));
        tabs.insertDashboard(2, named(names[2], {}));
        tabs.resize(tabs.sizeHint());
        tabs.show();
        for (int i = 0; i < tabs.count(); ++i)
            QCOMPARE(tabs.shown(i), names[i]);
    }

    // A close button under the arrows that scroll the tabs is not drawn through them.
    void noCloseButtonUnderTheArrows()
    {
        QFETCH(QString, base);
        AppStyle style;
        style.setBaseStyle(QStyleFactory::create(base));
        TabBar tabs;
        tabs.setStyle(&style);
        tabs.insertDashboard(0, named("A long name for a dashboard", {}));
        tabs.insertDashboard(1, named("Other", {}));
        tabs.resize(tabs.sizeHint());
        tabs.show();
        QWidget *close = tabs.tabButton(0, QTabBar::RightSide);
        QVERIFY(close);
        QVERIFY(draws(style, close));

        // Narrow enough that the first arrow covers the button.
        const QList<QToolButton *> arrows =
            tabs.findChildren<QToolButton *>(Qt::FindDirectChildrenOnly);
        const auto covered = [&] {
            return std::ranges::any_of(arrows, [&](const QToolButton *arrow) {
                return arrow->isVisible() && arrow->geometry().intersects(close->geometry());
            });
        };
        for (int width = tabs.width(); width > 40 && !covered(); --width)
            tabs.resize(width, tabs.height());
        if (!covered())
            QSKIP("this style keeps the arrows clear of the button");
        QVERIFY(!draws(style, close));
    }

    // Without the mouse over it: a flat button draws nothing then, a raised one its border. One
    // that is on looks different again.
    void raisedButtonsShowTheirEdge()
    {
        QFETCH(QString, base);
        AppStyle style;
        style.setBaseStyle(QStyleFactory::create(base));
        QToolButton flat;
        flat.setAutoRaise(true);
        QToolButton raised;
        raised.setAutoRaise(true);
        AppStyle::setRaised(&raised);
        const auto edge = [&style](const QToolButton &button, QStyle::State more) {
            QImage image(40, 24, QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::transparent);
            QStyleOptionToolButton option;
            option.initFrom(&button);
            option.rect = image.rect();
            option.subControls = QStyle::SC_ToolButton;
            option.state = QStyle::State_Enabled | QStyle::State_AutoRaise | more;
            QPainter painter(&image);
            style.drawComplexControl(QStyle::CC_ToolButton, &option, &painter, &button);
            painter.end();
            return image.pixelColor(0, 12);
        };
        QCOMPARE(edge(flat, QStyle::State_None).alpha(), 0);
        QCOMPARE(edge(raised, QStyle::State_None).alpha(), 255);
        QVERIFY(edge(raised, QStyle::State_On) != edge(raised, QStyle::State_None));
    }

    // The tabs of a form share all of its width but the margins, and the track shows behind those
    // that are not in front.
    void formTabsFillTheirTrack()
    {
        QFETCH(QString, base);
        AppStyle style;
        style.setBaseStyle(QStyleFactory::create(base));
        QTabWidget pages;
        pages.setStyle(&style);
        pages.tabBar()->setStyle(&style);
        AppStyle::setFormTabs(&pages, 16);
        for (const char *name : {"One", "Two", "Three"})
            pages.addTab(new QWidget, QLatin1String(name));
        pages.resize(600, 200);
        pages.show();
        QTabBar *bar = pages.tabBar();
        QCOMPARE(bar->geometry().left(), 16);
        QCOMPARE(bar->width(), 600 - 2 * 16);
        QCOMPARE(bar->tabRect(0).left(), 0);
        QCOMPARE(bar->tabRect(2).right(), bar->width() - 1);

        // Beside a name, and beside the track.
        const QPoint inLast =
            bar->geometry().topLeft() + bar->tabRect(2).topLeft() + QPoint(12, bar->height() / 2);
        const QPoint outside(4, inLast.y());
        for (const bool isDark : {false, true}) {
            QPalette palette;
            palette.setColor(QPalette::Window, isDark ? QColor(30, 30, 30) : QColor(Qt::white));
            palette.setColor(QPalette::WindowText, isDark ? Qt::white : Qt::black);
            pages.setPalette(palette);
            QImage image(pages.size(), QImage::Format_ARGB32_Premultiplied);
            pages.render(&image);
            const int track = image.pixelColor(inLast).lightness();
            const int window = image.pixelColor(outside).lightness();
            if (isDark)
                QVERIFY(track > window + 10);
            else
                QVERIFY(track < window - 10);
        }

        // A button at the end of the row takes its room from the tabs.
        auto *corner = new QToolButton;
        pages.setCornerWidget(corner, Qt::TopRightCorner);
        corner->show();
        QTRY_COMPARE(corner->geometry().right(), 600 - 16 - 1);
        QCOMPARE(bar->geometry().right(), corner->geometry().left() - 1);
    }

    // The tabs of a group in a dashboard keep their width: the empty part of the bar drags it. The
    // panel is off the track, and takes all the room where the bar is hidden.
    void tabGroupsKeepTheEmptyPart()
    {
        QFETCH(QString, base);
        AppStyle style;
        style.setBaseStyle(QStyleFactory::create(base));
        QTabWidget group;
        group.setStyle(&style);
        group.tabBar()->setStyle(&style);
        group.setDocumentMode(true);
        group.setTabBarAutoHide(true);
        AppStyle::setTabTrack(group.tabBar());
        group.addTab(new QWidget, QStringLiteral("One"));
        group.addTab(new QWidget, QStringLiteral("Two"));
        group.resize(600, 200);
        group.show();
        const auto topOfPanel = [&] {
            return group.currentWidget()->mapTo(&group, QPoint(0, 0)).y();
        };
        QCOMPARE(group.tabBar()->width(), 600);
        QVERIFY(group.tabBar()->tabRect(1).right() < 300);
        QVERIFY(topOfPanel() > group.tabBar()->geometry().bottom() + 1);
        group.removeTab(1);
        QTRY_COMPARE(topOfPanel(), 0);
    }

    // The toolbar asks for the width that a button would have in the other look.
    void widthOfAToolButton_data() { bases(); }
    void widthOfAToolButton()
    {
        QFETCH(const QString, base);
        AppStyle style;
        style.setBaseStyle(QStyleFactory::create(base));
        QToolBar bar;
        bar.setStyle(&style);
        bar.setIconSize(QSize(16, 16));
        auto *action =
            bar.addAction(icons::icon(icons::Icon::Branch), QStringLiteral("Fold && Branches"));
        auto *button = qobject_cast<QToolButton *>(bar.widgetForAction(action));
        AppStyle::setRaised(button);
        button->setStyle(&style);
        QStyleOptionToolButton option;
        option.initFrom(button);
        for (const bool hasText : {true, false, true}) {
            bar.setToolButtonStyle(hasText ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
            const int width = AppStyle::toolButtonWidth(*button, option, hasText);
            QCOMPARE(width, button->sizeHint().width());
            QVERIFY(AppStyle::toolButtonWidth(*button, option, true) >
                    AppStyle::toolButtonWidth(*button, option, false));
        }
    }

private:
    // Every style that this system has.
    static void bases()
    {
        QTest::addColumn<QString>("base");
        for (const QString &base : QStyleFactory::keys())
            QTest::newRow(qPrintable(base)) << base;
    }

    static bool draws(const AppStyle &style, const QWidget *close)
    {
        QImage image(16, 16, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        const QImage empty = image.copy();
        QStyleOption option;
        option.initFrom(close);
        option.rect = image.rect();
        option.state |= QStyle::State_Enabled | QStyle::State_Selected;
        QPainter painter(&image);
        style.drawPrimitive(QStyle::PE_IndicatorTabClose, &option, &painter, close);
        painter.end();
        return image != empty;
    }
};

QTEST_MAIN(AppStyleTest)
#include "tst_appstyle.moc"
