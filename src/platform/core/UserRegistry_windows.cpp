#include "platform/core/UserRegistry.h"

#include <windows.h>

#include <string>

namespace highraven
{

namespace
{

const wchar_t *wide(const QString &text)
{
    return reinterpret_cast<const wchar_t *>(text.utf16());
}

bool finish(LSTATUS status, QString *error)
{
    if (status == ERROR_SUCCESS)
        return true;
    if (error)
        *error = qt_error_string(static_cast<int>(status));
    return false;
}

class SystemRegistry : public UserRegistry
{
public:
    QString text(const QString &key, const QString &name) const override
    {
        const QByteArray data = read(key, name, RRF_RT_REG_SZ);
        if (data.isNull())
            return {};
        // Its size has the zero at the end.
        return QString::fromWCharArray(reinterpret_cast<const wchar_t *>(data.constData()));
    }

    QByteArray binary(const QString &key, const QString &name) const override
    {
        return read(key, name, RRF_RT_REG_BINARY);
    }

    bool setText(const QString &key, const QString &name, const QString &value,
                 QString *error) override
    {
        return finish(RegSetKeyValueW(HKEY_CURRENT_USER, wide(key), wide(name), REG_SZ,
                                      value.utf16(),
                                      static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t))),
                      error);
    }

    bool remove(const QString &key, const QString &name, QString *error) override
    {
        const LSTATUS status = RegDeleteKeyValueW(HKEY_CURRENT_USER, wide(key), wide(name));
        return finish(status == ERROR_FILE_NOT_FOUND || status == ERROR_PATH_NOT_FOUND
                          ? ERROR_SUCCESS
                          : status,
                      error);
    }

private:
    static QByteArray read(const QString &key, const QString &name, DWORD type)
    {
        DWORD size = 0;
        if (RegGetValueW(HKEY_CURRENT_USER, wide(key), wide(name), type, nullptr, nullptr, &size) !=
            ERROR_SUCCESS)
            return {};
        QByteArray data(static_cast<qsizetype>(size), '\0');
        if (RegGetValueW(HKEY_CURRENT_USER, wide(key), wide(name), type, nullptr, data.data(),
                         &size) != ERROR_SUCCESS)
            return {};
        data.truncate(static_cast<qsizetype>(size));
        return data;
    }
};

} // namespace

std::unique_ptr<UserRegistry> systemRegistry()
{
    return std::make_unique<SystemRegistry>();
}

} // namespace highraven
