#pragma once

#include "platform/channel/ProgramChannel.h"
#include "tray/ProgramMenu.h"

#include <QObject>
#include <QPointer>

namespace highraven
{

// Lets another program of this user show the menu of the collector's app and click in it: the UI,
// in its menu bar (ui/CollectorMenu.h). Each is one request over the app's channel:
//
//   {"do":"menu"}                       {"ok":true,"menu":{...}}, as in SharedMenu.h
//   {"do":"runEntry","id":0,"on":true}  {"ok":true}; "on" is what a switch becomes
//   {"do":"settings","page":"notifications"}  {"ok":true}; opens the settings with that page
//
// The app does the work and opens its own dialogs, as after a click in its icon's menu. It does so
// without an icon too. A headless Watcher has no menu, and does not know these.
class MenuHost : public QObject
{
    Q_OBJECT

public:
    MenuHost(ProgramChannel &channel, Tray::Program program, QObject *parent = nullptr);
    ~MenuHost() override;

private:
    QPointer<ProgramChannel> m_channel;
    ProgramMenu m_menu;
};

} // namespace highraven
