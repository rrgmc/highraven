#include "secure/StoredKey.h"

#include "secure/CollectorIdentity.h"
#include "secure/Der.h"

#include <windows.h>

#include <bcrypt.h>
#include <ncrypt.h>

namespace highraven
{

namespace
{

// NCryptFreeObject for whatever way out.
struct Handle {
    NCRYPT_HANDLE value = 0;

    Handle() = default;
    ~Handle()
    {
        if (value)
            NCryptFreeObject(value);
    }
    Q_DISABLE_COPY_MOVE(Handle)
};

bool holds(NCRYPT_KEY_HANDLE key, const QByteArray &modulus)
{
    QByteArray blob(4096, '\0');
    DWORD size = 0;
    return NCryptExportKey(key, 0, BCRYPT_RSAPUBLIC_BLOB, nullptr,
                           reinterpret_cast<PBYTE>(blob.data()), static_cast<DWORD>(blob.size()),
                           &size, NCRYPT_SILENT_FLAG) == ERROR_SUCCESS &&
           blob.first(static_cast<qsizetype>(size)).endsWith(modulus);
}

} // namespace

bool removeStoredKey(const CollectorIdentity &identity, QString *error)
{
    const auto failed = [error](const char *what, SECURITY_STATUS status) {
        *error = QStringLiteral("%1 failed with 0x%2")
                     .arg(QLatin1StringView(what))
                     .arg(static_cast<quint32>(status), 8, 16, QLatin1Char('0'));
        return false;
    };
    Handle provider;
    SECURITY_STATUS status = NCryptOpenStorageProvider(&provider.value, MS_KEY_STORAGE_PROVIDER, 0);
    if (status != ERROR_SUCCESS)
        return failed("NCryptOpenStorageProvider", status);

    const QString name = identity.certificate().subjectInfo(QSslCertificate::CommonName).value(0);
    Handle key;
    status = NCryptOpenKey(provider.value, &key.value,
                           reinterpret_cast<const wchar_t *>(name.utf16()), 0, NCRYPT_SILENT_FLAG);
    if (status == NTE_BAD_KEYSET) // there is none
        return true;
    if (status != ERROR_SUCCESS)
        return failed("NCryptOpenKey", status);

    const std::optional<RsaNumbers> numbers = readRsaPrivateKey(identity.key().toDer());
    if (!numbers || !holds(key.value, numbers->modulus)) {
        *error = QStringLiteral("the stored key \"%1\" is not this collector's").arg(name);
        return false;
    }
    status = NCryptDeleteKey(key.value, NCRYPT_SILENT_FLAG);
    if (status != ERROR_SUCCESS)
        return failed("NCryptDeleteKey", status);
    key.value = 0; // deleting it frees it
    return true;
}

} // namespace highraven
