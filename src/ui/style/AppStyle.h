// Copied from src/ui/AppStyle.h of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted. Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#pragma once

#include <QProxyStyle>

class QStyleOptionToolButton;
class QTabBar;
class QTabWidget;
class QToolButton;

namespace highraven
{

// The application style: the platform style, with flat tool buttons and tabs.
//
// Qt's platform styles draw these controls in very different ways. The macOS
// style frames every tool button and fills the current tab with the accent
// colour, which looks out of place on a Mac. This style draws them the same
// way on every platform, as quiet rounded shapes that show on hover. Every
// other control keeps the platform look.
//
// - An auto-raise tool button outside a toolbar is flat. A rounded fill shows
//   when the mouse is over it, and a stronger one when it is pressed or on.
// - A tool button given to setRaised() has a border and a face of its own, so
//   that it looks like a button before the mouse is over it.
// - A tab is a rounded fill, light when the mouse is over it, and in the
//   highlight colour when it is the current tab.
// - Tabs given to setTabTrack() or setFormTabs() lie on a tinted track as wide as their bar, so
//   that they look like tabs before the mouse is over them. The dashboards' own have none.
// - A tab's close button is on the right. It shows on the current tab and on
//   the tab under the mouse only.
// - The wheel scrolls the tabs of a bar (TabWheel), in every bar of the program.
// - Form layouts fill their dialog and sit at its top left, as on Windows and
//   Linux, instead of keeping fields at their natural width in a centred form.
class AppStyle : public QProxyStyle
{
    Q_OBJECT

public:
    AppStyle();

    // For the buttons of a toolbar with names, before the button is shown.
    static void setRaised(QToolButton *button);
    static void setTabTrack(QTabBar *bar);
    // A track for the pages of a form, which share all of its width. Before it is shown. The track
    // keeps `margin` from both sides, to line up with what is on the pages.
    static void setFormTabs(QTabWidget *tabs, int margin);
    // How wide a button is with its text beside the icon, or as an icon alone, whichever it shows
    // now. `option` is its own, for what the style looks at.
    static int toolButtonWidth(const QToolButton &button, QStyleOptionToolButton option,
                               bool hasText);

    void drawComplexControl(ComplexControl control, const QStyleOptionComplex *option,
                            QPainter *painter, const QWidget *widget = nullptr) const override;
    void drawControl(ControlElement element, const QStyleOption *option, QPainter *painter,
                     const QWidget *widget = nullptr) const override;
    void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter,
                       const QWidget *widget = nullptr) const override;
    QSize sizeFromContents(ContentsType type, const QStyleOption *option, const QSize &size,
                           const QWidget *widget) const override;
    QRect subElementRect(SubElement element, const QStyleOption *option,
                         const QWidget *widget = nullptr) const override;
    int pixelMetric(PixelMetric metric, const QStyleOption *option = nullptr,
                    const QWidget *widget = nullptr) const override;
    int styleHint(StyleHint hint, const QStyleOption *option = nullptr,
                  const QWidget *widget = nullptr,
                  QStyleHintReturn *returnData = nullptr) const override;

    void polish(QWidget *widget) override;
    void unpolish(QWidget *widget) override;
    using QProxyStyle::polish;
    using QProxyStyle::unpolish;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
};

} // namespace highraven
