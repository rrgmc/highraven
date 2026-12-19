#pragma once

#include <QByteArray>
#include <QString>

#include <memory>

namespace highraven
{

// The few things that we do with the Windows registry, always below HKEY_CURRENT_USER. Behind an
// interface, so that a test has one of its own.
class UserRegistry
{
public:
    virtual ~UserRegistry() = default;

    // The value `name` of `key`, such as "Software\\Classes\\highraven". An empty name is the key's
    // default value. Null when there is none of that type.
    virtual QString text(const QString &key, const QString &name) const = 0;
    virtual QByteArray binary(const QString &key, const QString &name) const = 0;
    // Makes the key when it is missing.
    virtual bool setText(const QString &key, const QString &name, const QString &value,
                         QString *error) = 0;
    // A value that is not there is fine.
    virtual bool remove(const QString &key, const QString &name, QString *error) = 0;
};

#ifdef Q_OS_WIN
std::unique_ptr<UserRegistry> systemRegistry();
#endif

} // namespace highraven
