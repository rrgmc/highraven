// Copied from src/ui/WindowPlacement.h of favdir (https://github.com/rrgmc/favdir), and extended.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/favdir.txt
#pragma once

#include <QList>
#include <QMargins>
#include <QObject>
#include <QRect>
#include <QString>

#include <functional>
#include <optional>

namespace highraven
{

// A window's place: its geometry without the frame, when it is neither maximized nor minimized.
struct WindowPlace {
    QRect geometry;
    bool maximized = false;
};

// Where a window goes for each monitor setup.
//
// A monitor that a switcher takes away, or that has not woken yet, leaves the system with fewer
// screens, and it moves the open windows onto those. A place saved then belongs to the screens that
// were left, not to the full setup, and Qt's saveGeometry() also records the screen that Qt has on
// record for the window, which goes stale when that screen goes away and comes back. So a window
// keeps one place per setup, and checks it against the screens there are.
namespace placement
{

// Names a monitor setup by the geometry of each screen, so that the same screens give the same name
// in any order.
QString setupKey(const QList<QRect> &screens);
// That of the screens there are now.
QString currentSetup();

// Where a window saved at `saved` goes on screens whose free areas are `available`, the primary
// screen's first. `frame` is the frame's width on each side. The window stays on the screen that
// holds its center, or else on the one it overlaps most; one on no screen is centered on the primary
// screen. It is made smaller if it does not fit, and moved so that its frame is inside that screen.
QRect placed(const QRect &saved, const QList<QRect> &available, const QMargins &frame);

} // namespace placement

// Puts a window where it was and tells where it is. Make one per window, as its child.
class WindowKeeper : public QObject
{
    Q_OBJECT

public:
    using Load = std::function<std::optional<WindowPlace>(const QString &setup)>;
    using Save = std::function<void(const QString &setup, const WindowPlace &place)>;

    WindowKeeper(QWidget *window, Load load, Save save);

    // Call before each show. The first time, and when the monitors changed while the window was
    // hidden, it puts the window in its place.
    void restore();
    // Call when the window closes or hides, and when the program ends. Does nothing for a hidden
    // window: its place was saved when it hid, perhaps for another setup.
    void save();

private:
    QWidget *m_window;
    Load m_load;
    Save m_save;
    std::optional<QString> m_setup; // that the window was placed for
};

} // namespace highraven
