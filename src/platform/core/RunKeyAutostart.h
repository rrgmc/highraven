#pragma once

#include "platform/core/Autostart.h"
#include "platform/core/UserRegistry.h"

namespace highraven
{

// Windows: a value of the user's Run key. Task Manager and the Settings app turn an entry off in a
// key of their own, and leave the value.
class RunKeyAutostart : public Autostart
{
public:
    static const QString kRunKey;
    static const QString kApprovedKey;

    RunKeyAutostart(AutostartEntry entry, std::unique_ptr<UserRegistry> registry);

    State state() const override;
    bool setOn(bool on, QString *error) override;

private:
    QString command() const;

    const AutostartEntry m_entry;
    const std::unique_ptr<UserRegistry> m_registry;
};

} // namespace highraven
