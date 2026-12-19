#pragma once

#include "platform/core/AppPaths.h"

#include <QString>
#include <QStringList>

#include <memory>

namespace highraven
{

// What starts when the user signs in.
struct AutostartEntry {
    QString id;      // "com.rangelreale.highraven.reporter"
    QString name;    // "High Raven Reporter"
    QString program; // its whole path
    QStringList arguments = {};
};

// Starting one of our programs at logon (docs/platforms.md, "Starting at logon"). The state is the
// system's, so a change made in its settings shows here.
class Autostart
{
public:
    enum class State {
        Off,
        On,
        Other,   // another copy of the program starts, such as one from another folder
        Refused, // it is set, but the user turned it off in the system's settings
    };

    virtual ~Autostart() = default;
    virtual State state() const = 0;
    // Turning it on also takes the place of another copy, and back a refusal. On failure gives
    // false and says why in `error`.
    virtual bool setOn(bool on, QString *error) = 0;
};

// "on", "off", "other" or "refused", for what one program tells another.
QString toText(Autostart::State state);

// The program that starts at sign-in: the UI, or the tray version of Reporter or the collector.
AutostartEntry autostartEntry(App app);

// The system's own, for High Raven, Reporter or the collector. Null for a copy that stays off it
// (see SystemChanges.h).
std::unique_ptr<Autostart> systemAutostart(const AppPaths &paths, App app);

// One per system; systemAutostart() calls it.
std::unique_ptr<Autostart> makeAutostart(const AutostartEntry &entry);

} // namespace highraven
