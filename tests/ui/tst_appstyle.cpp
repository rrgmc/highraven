#include "ui/dashboard/Dashboard.h"
#include "ui/dashboard/DashboardTabBar.h"
#include "ui/style/AppStyle.h"

#include <QCommonStyle>
#include <QImage>
#include <QPainter>
#include <QStyleFactory>
#include <QStyleOptionTab>
#include <QTest>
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
