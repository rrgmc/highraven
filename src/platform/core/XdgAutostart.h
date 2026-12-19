#pragma once

#include "platform/core/Autostart.h"

namespace highraven
{

// Linux: a desktop file in the autostart folder, as freedesktop.org's Desktop Application Autostart
// Specification says. A server without a desktop starts the headless program as a service instead.
class XdgAutostart : public Autostart
{
public:
    // `folder` is the user's autostart folder, which may not be there yet.
    XdgAutostart(AutostartEntry entry, const QString &folder);

    State state() const override;
    bool setOn(bool on, QString *error) override;

    QString file() const { return m_file; }

private:
    QString command() const;

    const AutostartEntry m_entry;
    const QString m_file;
};

} // namespace highraven
