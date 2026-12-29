// Copied from src/ui/AppStyle.cpp of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted. Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#include "dialogs/AppStyle.h"

#include "dialogs/ColorDot.h"
#include "dialogs/FrameColor.h"
#include "dialogs/TabWheel.h"
#include "platform/gui/Desktop.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCommonStyle>
#include <QCursor>
#include <QEvent>
#include <QFormLayout>
#include <QIcon>
#include <QLinearGradient>
#include <QMainWindow>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QStyleOption>
#include <QTabBar>
#include <QTabWidget>
#include <QToolBar>
#include <QToolButton>

#include <algorithm>

namespace highraven
{

namespace
{

constexpr qreal radius = 5.0;

// The fills of flat controls: the text color, mostly transparent, so they
// work on light and dark palettes alike.
QColor fill(const QPalette &palette, int alpha)
{
    QColor color = palette.color(QPalette::WindowText);
    color.setAlpha(alpha);
    return color;
}

constexpr int hoverAlpha = 18;
constexpr int strongAlpha = 36;
constexpr int trackAlpha = 24;

// The current tab is filled with the active highlight, with the highlighted
// text on it. The active group keeps the color while the window is in the
// background.
QColor selectedTabFill(const QPalette &palette)
{
    return palette.color(QPalette::Active, QPalette::Highlight);
}

QColor selectedTabText(const QPalette &palette)
{
    return palette.color(QPalette::Active, QPalette::HighlightedText);
}

// The arrow of a button that only opens a menu, after its text.
constexpr int menuArrowSpace = 10;

bool hasMenuArrow(const QStyleOptionToolButton &button)
{
    return (button.features & QStyleOptionToolButton::HasMenu) &&
           !(button.subControls & QStyle::SC_ToolButtonMenu);
}

// The fills drawn on the current tab, such as its close button's hover, use
// its text color instead of the window text.
QColor fillOn(const QPalette &palette, bool onSelectedTab, int alpha)
{
    if (!onSelectedTab)
        return fill(palette, alpha);
    QColor color = selectedTabText(palette);
    color.setAlpha(alpha * 2);
    return color;
}

void fillRounded(QPainter *painter, const QRectF &rect, const QColor &color, qreal corner = radius)
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    painter->setBrush(color);
    painter->drawRoundedRect(rect, corner, corner);
    painter->restore();
}

constexpr char raisedProperty[] = "highravenRaised";
constexpr int raisedIndent = 4;

bool isRaised(const QWidget *widget)
{
    return widget && widget->property(raisedProperty).toBool();
}

constexpr int trackGap = 4;                              // between a track and a panel below it
constexpr char trackProperty[] = "highravenTabTrack";    // on a bar
constexpr char formTabsProperty[] = "highravenFormTabs"; // on a tab widget: its margin

bool hasTrack(const QWidget *bar)
{
    return bar && bar->property(trackProperty).toBool();
}

bool isFormTabs(const QWidget *widget)
{
    return widget && widget->property(formTabsProperty).isValid();
}

// A tab of a track with a pill after its name (ui/layout/TabCount.h). The macOS style leaves a wide
// gap before such a name, and nearly none after it.
constexpr int pillTabMargin = 12;
constexpr int pillTabGap = 6;
constexpr int pillTabEnd = 8;

bool hasPill(const QStyleOptionTab *tab, const QWidget *bar)
{
    return tab && hasTrack(bar) && !tab->rightButtonSize.isEmpty();
}

// For the fills of tabs. The macOS style gives a tab bar a dark text color in the dark too, which
// leaves nothing to see of them (Qt 6.10).
QPalette aroundTabs(const QStyleOption &option, const QWidget *bar)
{
    if (framecolor::isFramed(bar))
        return bar->palette();
    return bar && bar->parentWidget() ? bar->parentWidget()->palette() : option.palette;
}

QColor mixed(const QColor &one, const QColor &other, qreal part)
{
    return QColor::fromRgbF(float(one.redF() + (other.redF() - one.redF()) * part),
                            float(one.greenF() + (other.greenF() - one.greenF()) * part),
                            float(one.blueF() + (other.blueF() - one.blueF()) * part));
}

// A face lighter than the window, darker towards its bottom, in a border. Pressed or on, it is
// flat and in the highlight color, as a button that stays down.
void drawRaisedFace(QPainter *painter, const QStyleOptionToolButton &button)
{
    const QPalette &palette = button.palette;
    const QColor window = palette.color(QPalette::Window);
    const QColor text = palette.color(QPalette::Active, QPalette::WindowText);
    const QColor highlight = palette.color(QPalette::Active, QPalette::Highlight);
    const bool isDark = window.lightnessF() < 0.5F;
    const bool isEnabled = button.state & QStyle::State_Enabled;
    const bool isDown = isEnabled && (button.state & QStyle::State_Sunken);
    const bool isOn = isEnabled && (button.state & QStyle::State_On);
    const bool isUnderMouse = isEnabled && (button.state & QStyle::State_MouseOver);

    const QRectF rect = QRectF(button.rect).adjusted(0.5, 0.5, -0.5, -0.5);
    QLinearGradient face(rect.topLeft(), rect.bottomLeft());
    QColor border = mixed(window, text, isEnabled ? 0.32 : 0.14);
    if (isDown || isOn) {
        face.setColorAt(0, mixed(window, highlight, isDown ? 0.4 : 0.25));
        face.setColorAt(1, mixed(window, highlight, isDown ? 0.4 : 0.25));
        border = highlight;
    } else {
        QColor top = mixed(window, Qt::white, isDark ? 0.14 : 0.9);
        QColor bottom = isDark ? mixed(window, Qt::white, 0.07) : mixed(window, text, 0.05);
        if (isUnderMouse) {
            top = mixed(top, highlight, 0.15);
            bottom = mixed(bottom, highlight, 0.15);
            border = highlight;
        }
        face.setColorAt(0, isEnabled ? top : window);
        face.setColorAt(1, isEnabled ? bottom : window);
    }
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(border);
    painter->setBrush(face);
    painter->drawRoundedRect(rect, 3, 3);
    painter->restore();
}

// Tool buttons in a toolbar keep the platform look, except raised ones.
bool isFlatToolButton(const QStyleOption *option, const QWidget *widget)
{
    if (isRaised(widget))
        return true;
    if (!(option->state & QStyle::State_AutoRaise))
        return false;
    return !widget || !qobject_cast<const QToolBar *>(widget->parentWidget());
}

bool verticalTabs(QTabBar::Shape shape)
{
    return shape == QTabBar::RoundedWest || shape == QTabBar::RoundedEast ||
           shape == QTabBar::TriangularWest || shape == QTabBar::TriangularEast;
}

// Whether a close button lies under the arrows that scroll the tabs, which are see-through.
bool isUnderArrows(const QTabBar *bar, const QWidget *button)
{
    const auto children = bar->findChildren<QToolButton *>(Qt::FindDirectChildrenOnly);
    return std::ranges::any_of(children, [button](const QToolButton *arrow) {
        return arrow->isVisible() && arrow->geometry().intersects(button->geometry());
    });
}

// The tab that holds a close button, or -1.
int tabOfButton(const QTabBar *bar, const QWidget *button)
{
    const auto side = QTabBar::ButtonPosition(
        bar->style()->styleHint(QStyle::SH_TabBar_CloseButtonPosition, nullptr, bar));
    for (int i = 0; i < bar->count(); ++i) {
        if (bar->tabButton(i, side) == button)
            return i;
    }
    return -1;
}

} // namespace

AppStyle::AppStyle() : QProxyStyle() {}

void AppStyle::setRaised(QToolButton *button)
{
    button->setProperty(raisedProperty, true);
}

void AppStyle::setTabTrack(QTabBar *bar)
{
    bar->setProperty(trackProperty, true);
}

void AppStyle::setFormTabs(QTabWidget *tabs, int margin)
{
    tabs->setProperty(formTabsProperty, margin);
    setTabTrack(tabs->tabBar());
    tabs->setDocumentMode(true); // no frame, and the bar draws its base: the track
    tabs->tabBar()->setExpanding(true);
}

// As QToolButton::sizeHint() works it out.
int AppStyle::toolButtonWidth(const QToolButton &button, QStyleOptionToolButton option,
                              bool hasText)
{
    option.toolButtonStyle = hasText ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly;
    QSize size = button.iconSize();
    if (hasText) {
        const QFontMetrics metrics = button.fontMetrics();
        size.rwidth() += metrics.size(Qt::TextShowMnemonic, button.text()).width() +
                         metrics.horizontalAdvance(u' ') * 2 + 4;
    }
    return button.style()->sizeFromContents(CT_ToolButton, &option, size, &button).width();
}

void AppStyle::drawComplexControl(ComplexControl control, const QStyleOptionComplex *option,
                                  QPainter *painter, const QWidget *widget) const
{
    const auto *button = qstyleoption_cast<const QStyleOptionToolButton *>(option);
    // On a window color the system's fill of a button that is on would hardly show.
    if (control != CC_ToolButton || !button ||
        !(isFlatToolButton(option, widget) || framecolor::isFramed(widget))) {
        QProxyStyle::drawComplexControl(control, option, painter, widget);
        return;
    }

    const bool enabled = button->state & State_Enabled;
    const bool down = button->state & (State_Sunken | State_On);
    const bool hover = button->state & State_MouseOver;
    if (isRaised(widget))
        drawRaisedFace(painter, *button);
    else if (enabled && down)
        fillRounded(painter, button->rect, fill(button->palette, strongAlpha));
    else if (enabled && hover)
        fillRounded(painter, button->rect, fill(button->palette, hoverAlpha));

    // The label without the pressed state, which some styles draw as a shift
    // or as inverted text.
    QStyleOptionToolButton label = *button;
    label.rect = subControlRect(CC_ToolButton, button, SC_ToolButton, widget);
    label.state &= ~(State_Sunken | State_On | State_Raised);
    if (hasMenuArrow(*button))
        label.rect.setRight(label.rect.right() - menuArrowSpace);
    if (isRaised(widget) && button->toolButtonStyle != Qt::ToolButtonIconOnly)
        label.rect.setLeft(label.rect.left() + raisedIndent); // the icon off the border
    drawControl(CE_ToolButtonLabel, &label, painter, widget);

    // The menu arrow: in its own part of a split button, or after the label of
    // one that opens its menu at once.
    QStyleOption arrow = *button;
    arrow.state &= ~(State_Sunken | State_On);
    if (button->subControls & SC_ToolButtonMenu) {
        arrow.rect = subControlRect(CC_ToolButton, button, SC_ToolButtonMenu, widget);
        drawPrimitive(PE_IndicatorArrowDown, &arrow, painter, widget);
    } else if (hasMenuArrow(*button)) {
        const int size = 8;
        arrow.rect = QRect(button->rect.right() - size - 5,
                           button->rect.center().y() - size / 2 + 1, size, size);
        drawPrimitive(PE_IndicatorArrowDown, &arrow, painter, widget);
    }
}

void AppStyle::drawControl(ControlElement element, const QStyleOption *option, QPainter *painter,
                           const QWidget *widget) const
{
    const auto *tab = qstyleoption_cast<const QStyleOptionTab *>(option);
    if (element == CE_TabBarTabShape && tab) {
        const QRectF rect = QRectF(tab->rect).adjusted(1.5, 2.5, -1.5, -2.5);
        const bool enabled = tab->state & State_Enabled;
        if (tab->state & State_Selected)
            fillRounded(painter, rect, selectedTabFill(tab->palette));
        else if (enabled && (tab->state & State_MouseOver))
            fillRounded(painter, rect, fill(aroundTabs(*tab, widget), hoverAlpha));
        return;
    }
    if (element == CE_TabBarTabLabel && tab) {
        // The macOS style draws the current tab's text in white, for its
        // accent fill, except in document mode.
        QStyleOptionTab label = *tab;
        label.documentMode = true;
        QSize size = tab->iconSize;
        if (!size.isValid()) {
            const int extent = pixelMetric(PM_TabBarIconSize, tab, widget);
            size = QSize(extent, extent);
        }
        const qreal dpr = painter->device()->devicePixelRatioF();
        // The current tab's text and icon in the highlighted text color, for
        // its fill. The app's tab icons are single-color line drawings,
        // except the color dots of dashboards.
        if (tab->state & State_Selected) {
            const QColor text = selectedTabText(tab->palette);
            for (const auto group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
                for (const auto role : {QPalette::WindowText, QPalette::ButtonText, QPalette::Text})
                    label.palette.setColor(group, role, text);
            }
            if (!tab->icon.isNull()) {
                // A dashboard's color dot keeps its color, with a ring
                // in the text color that sets it off from the fill.
                label.icon = icons::isColorDot(tab->icon)
                                 ? QIcon(tab->icon.pixmap(size, dpr, QIcon::Selected, QIcon::Off))
                                 : framecolor::tinted(tab->icon, size, dpr, text);
            }
        } else if (framecolor::isFramed(widget)) {
            label.icon = framecolor::readableIcon(tab->icon, size, dpr, aroundTabs(*tab, widget));
        }
        // In the dark the macOS style gives every tab in document mode a gray of its own, and
        // otherwise only the current one of an active window white (Qt 6.10).
        if (framecolor::isFramed(widget)) {
            label.documentMode = false;
            label.state &= ~State_Active;
        }
        QProxyStyle::drawControl(element, &label, painter, widget);
        return;
    }
    if (element == CE_ToolBar && framecolor::isFramed(widget)) {
        painter->fillRect(option->rect, option->palette.color(QPalette::Window));
        return;
    }
    const auto *button = qstyleoption_cast<const QStyleOptionToolButton *>(option);
    if (element == CE_ToolButtonLabel && button && !button->icon.isNull() &&
        framecolor::isFramed(widget)) {
        QStyleOptionToolButton label = *button;
        label.icon =
            framecolor::readableIcon(button->icon, button->iconSize,
                                     painter->device()->devicePixelRatioF(), button->palette);
        // The macOS style sets the text off with a shadow for the system's light or dark mode.
        static const QCommonStyle plain;
        if (desktop::macLook())
            plain.drawControl(element, &label, painter, widget);
        else
            QProxyStyle::drawControl(element, &label, painter, widget);
        return;
    }
    // A push button has the system's face on every color, so its text is the system's too.
    if (const auto *push = qstyleoption_cast<const QStyleOptionButton *>(option);
        element == CE_PushButtonLabel && push && framecolor::isFramed(widget)) {
        QStyleOptionButton label = *push;
        const QPalette app = QApplication::palette();
        for (const auto group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled})
            label.palette.setColor(group, QPalette::ButtonText,
                                   app.color(group, QPalette::ButtonText));
        QProxyStyle::drawControl(element, &label, painter, widget);
        return;
    }
    // In a dialog macOS gives a toolbar the gray gradient of a window's.
    if (element == CE_ToolBar && widget && !qobject_cast<const QMainWindow *>(widget->parent()))
        return;
    QProxyStyle::drawControl(element, option, painter, widget);
}

void AppStyle::drawPrimitive(PrimitiveElement element, const QStyleOption *option,
                             QPainter *painter, const QWidget *widget) const
{
    switch (element) {
    case PE_PanelLineEdit:
        // The search on a window color, in its shade.
        if (!framecolor::isFramed(widget))
            break;
        fillRounded(painter, option->rect, option->palette.color(QPalette::Base));
        if ((option->state & State_HasFocus) && !desktop::macLook()) { // macOS draws a ring itself
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(QPen(option->palette.color(QPalette::Active, QPalette::WindowText), 1));
            painter->drawRoundedRect(QRectF(option->rect).adjusted(0.5, 0.5, -0.5, -0.5), radius,
                                     radius);
            painter->restore();
        }
        return;
    case PE_IndicatorToolBarSeparator:
        // The styles draw it in the system's colors.
        if (!framecolor::isFramed(widget))
            break;
        painter->save();
        painter->setPen(fill(option->palette, strongAlpha * 2));
        if (option->state & State_Horizontal) {
            const int x = option->rect.center().x();
            painter->drawLine(x, option->rect.top() + 4, x, option->rect.bottom() - 4);
        } else {
            const int y = option->rect.center().y();
            painter->drawLine(option->rect.left() + 4, y, option->rect.right() - 4, y);
        }
        painter->restore();
        return;
    case PE_IndicatorCheckBox:
    case PE_IndicatorRadioButton:
        // In the dark Windows gives a window behind another the window's own
        // color as accent, and a ticked box its fill in it: none (Qt 6.10).
        if (const auto *button = qstyleoption_cast<const QStyleOptionButton *>(option)) {
            QStyleOptionButton fixed = *button;
            fixed.palette.setColor(QPalette::Inactive, QPalette::Accent,
                                   button->palette.color(QPalette::Active, QPalette::Accent));
            QProxyStyle::drawPrimitive(element, &fixed, painter, widget);
            return;
        }
        break;
    case PE_FrameTabBarBase: {
        if (hasTrack(widget)) {
            fillRounded(painter, widget->rect(), fill(aroundTabs(*option, widget), trackAlpha),
                        radius + 2);
            return;
        }
        // A hairline under the tabs instead of the platform's base.
        painter->save();
        painter->setPen(fill(aroundTabs(*option, widget), strongAlpha));
        const QRect &r = option->rect;
        painter->drawLine(r.left(), r.bottom(), r.right(), r.bottom());
        painter->restore();
        return;
    }
    case PE_IndicatorTabClose: {
        if (!(option->state & State_Enabled))
            return;
        // Shown on the current tab, on the tab under the mouse, and while the
        // mouse is over the button itself.
        const auto *owner =
            widget ? qobject_cast<const QTabBar *>(widget->parentWidget()) : nullptr;
        if (owner && isUnderArrows(owner, widget))
            return;
        const bool selected = option->state & State_Selected;
        bool shown = selected || (option->state & State_MouseOver);
        if (!shown && widget) {
            if (const QTabBar *bar = owner) {
                const int index = tabOfButton(bar, widget);
                shown = index >= 0 && bar->underMouse() &&
                        bar->tabRect(index).contains(bar->mapFromGlobal(QCursor::pos()));
            }
        }
        if (!shown)
            return;
        if (option->state & State_MouseOver)
            fillRounded(painter, option->rect,
                        fillOn(option->palette, selected,
                               (option->state & State_Sunken) ? strongAlpha * 2 : strongAlpha));
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        QColor line = selected ? selectedTabText(option->palette)
                               : option->palette.color(QPalette::WindowText);
        line.setAlpha(170);
        painter->setPen(QPen(line, 1.3, Qt::SolidLine, Qt::RoundCap));
        const QRectF cross =
            QRectF(0, 0, 7, 7).translated(QRectF(option->rect).center() - QPointF(3.5, 3.5));
        painter->drawLine(cross.topLeft(), cross.bottomRight());
        painter->drawLine(cross.topRight(), cross.bottomLeft());
        painter->restore();
        return;
    }
    default:
        break;
    }
    QProxyStyle::drawPrimitive(element, option, painter, widget);
}

QSize AppStyle::sizeFromContents(ContentsType type, const QStyleOption *option, const QSize &size,
                                 const QWidget *widget) const
{
    // A flat tool button needs no room for a bevel.
    if (type == CT_ToolButton && option && isFlatToolButton(option, widget)) {
        const auto *button = qstyleoption_cast<const QStyleOptionToolButton *>(option);
        QSize edge(10, 8);
        if (isRaised(widget)) // an icon alone takes no more room than a flat one with its spacing
            edge = {button && button->toolButtonStyle == Qt::ToolButtonIconOnly ? 8 : 14, 10};
        return size + edge + QSize(button && hasMenuArrow(*button) ? menuArrowSpace : 0, 0);
    }
    if (type == CT_TabBarTab) {
        QSize tabSize = QProxyStyle::sizeFromContents(type, option, size, widget);
        tabSize.setHeight(qMax(tabSize.height(), size.height() + 12));
        // The macOS style asks for less than the name then needs, most of all beside an icon.
        const auto *tab = qstyleoption_cast<const QStyleOptionTab *>(option);
        if (hasPill(tab, widget)) {
            const int text = tab->fontMetrics.size(Qt::TextShowMnemonic, tab->text).width();
            tabSize.setWidth(pillTabMargin + text + pillTabGap + tab->rightButtonSize.width() +
                             pillTabEnd);
        } else if (tab && !verticalTabs(tab->shape)) {
            QStyleOptionTab whole = *tab;
            whole.rect = QRect(QPoint(), tabSize);
            const int room = subElementRect(SE_TabBarTabText, &whole, widget).width();
            const int text = tab->fontMetrics.size(Qt::TextShowMnemonic, tab->text).width();
            tabSize.rwidth() += qMax(0, text - room);
        }
        return tabSize;
    }
    return QProxyStyle::sizeFromContents(type, option, size, widget);
}

QRect AppStyle::subElementRect(SubElement element, const QStyleOption *option,
                               const QWidget *widget) const
{
    const auto *frame = qstyleoption_cast<const QStyleOptionTabWidgetFrame *>(option);
    if (frame && isFormTabs(widget)) {
        const int margin = widget->property(formTabsProperty).toInt();
        const QRect row(frame->rect.left() + margin, frame->rect.top(),
                        frame->rect.width() - 2 * margin, frame->tabBarSize.height());
        const QSize corner = frame->rightCornerWidgetSize;
        if (element == SE_TabWidgetTabBar)
            return row.adjusted(0, 0, -std::max(0, corner.width()), 0);
        if (element == SE_TabWidgetRightCorner)
            return alignedRect(Qt::LeftToRight, Qt::AlignRight | Qt::AlignVCenter, corner, row);
    }
    const auto *tab = qstyleoption_cast<const QStyleOptionTab *>(option);
    if ((element == SE_TabBarTabText || element == SE_TabBarTabRightButton) &&
        hasPill(tab, widget)) {
        const QSize pill = tab->rightButtonSize;
        const QRect whole = tab->rect;
        const QRect at(whole.right() + 1 - pillTabEnd - pill.width(),
                       whole.top() + (whole.height() - pill.height()) / 2, pill.width(),
                       pill.height());
        const QRect text(whole.left() + pillTabMargin, whole.top(),
                         at.left() - pillTabGap - whole.left() - pillTabMargin, whole.height());
        return visualRect(tab->direction, whole, element == SE_TabBarTabText ? text : at);
    }
    const QRect rect = QProxyStyle::subElementRect(element, option, widget);
    if (element == SE_TabWidgetTabContents && !isFormTabs(widget)) { // a form has its own margins
        const auto *tabs = qobject_cast<const QTabWidget *>(widget);
        if (tabs && hasTrack(tabs->tabBar()) && !tabs->tabBar()->isHidden())
            return rect.adjusted(0, trackGap, 0, 0);
    }
    return rect;
}

int AppStyle::pixelMetric(PixelMetric metric, const QStyleOption *option,
                          const QWidget *widget) const
{
    switch (metric) {
    case PM_ToolBarItemSpacing: // the borders of raised buttons apart
        return desktop::macLook() ? QProxyStyle::pixelMetric(metric, option, widget) : 4;
    case PM_TabBarTabOverlap:
        return 0;
    case PM_TabBarTabHSpace:
        return 24;
    case PM_TabCloseIndicatorWidth:
    case PM_TabCloseIndicatorHeight:
        return 16;
    default:
        return QProxyStyle::pixelMetric(metric, option, widget);
    }
}

int AppStyle::styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget,
                        QStyleHintReturn *returnData) const
{
    switch (hint) {
    case SH_TabBar_CloseButtonPosition:
        return QTabBar::RightSide;
    // Forms fill their dialog, as on Windows and Linux. The macOS style keeps
    // fields at their natural width and centers the form, which cuts long
    // values such as addresses short.
    case SH_FormLayoutFieldGrowthPolicy:
        return QFormLayout::AllNonFixedFieldsGrow;
    case SH_FormLayoutFormAlignment:
        return int(Qt::AlignLeft | Qt::AlignTop);
    default:
        return QProxyStyle::styleHint(hint, option, widget, returnData);
    }
}

void AppStyle::polish(QWidget *widget)
{
    QProxyStyle::polish(widget);
    // Tabs and flat buttons draw a hover fill, and a tab bar repaints its
    // close buttons as the mouse moves between tabs.
    if (qobject_cast<QTabBar *>(widget) || qobject_cast<QToolButton *>(widget))
        widget->setAttribute(Qt::WA_Hover);
    if (auto *bar = qobject_cast<QTabBar *>(widget)) {
        bar->installEventFilter(this);
        TabWheel::scroll(bar);
    }
    // Push buttons show no focus ring. On macOS the ring is drawn outside the
    // button, and a dialog's layout cuts it into stray bars above and below
    // the default button. The default button still shows by its color.
    if (qobject_cast<QPushButton *>(widget))
        widget->setAttribute(Qt::WA_MacShowFocusRect, false);
}

void AppStyle::unpolish(QWidget *widget)
{
    if (qobject_cast<QTabBar *>(widget))
        widget->removeEventFilter(this);
    QProxyStyle::unpolish(widget);
}

bool AppStyle::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::HoverMove:
    case QEvent::HoverLeave:
    case QEvent::Leave:
        if (auto *bar = qobject_cast<QTabBar *>(watched)) {
            const auto side =
                QTabBar::ButtonPosition(styleHint(SH_TabBar_CloseButtonPosition, nullptr, bar));
            for (int i = 0; i < bar->count(); ++i) {
                if (QWidget *button = bar->tabButton(i, side))
                    button->update();
            }
        }
        break;
    default:
        break;
    }
    return QProxyStyle::eventFilter(watched, event);
}

} // namespace highraven
