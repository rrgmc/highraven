#pragma once

#include "platform/channel/SharedIcon.h"
#include "tray/Tray.h"

#include <QObject>

namespace highraven
{

// The menu of a program in the icon of the collector's app, in place of an icon of its own
// (docs/design.md, "One icon for both"). Entries have the same ones as in the program's own icon,
// under names that say whose they are.
class TrayGuest : public QObject
{
    Q_OBJECT

public:
    TrayGuest(Tray::Program program, const AppPaths &paths, const IconGuest::Timing &timing,
              QObject *parent = nullptr);

    void start() { m_guest.start(); }
    bool isJoined() const { return m_guest.isJoined(); }

signals:
    void joined();
    void left();

private:
    SharedMenu menu() const;
    void run(int id, bool on);

    const Tray::Program m_program;
    QString m_problem; // with the last switch
    IconGuest m_guest;
};

} // namespace highraven
