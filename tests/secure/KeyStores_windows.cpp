#include "secure/KeyStores.h"

#include "secure/CollectorIdentity.h"
#include "secure/Der.h"

#include <QHash>

#include <windows.h>

#include <ncrypt.h>
#include <wincrypt.h>

#include <algorithm>

namespace highraven
{

namespace
{

// The moduli of the user's keys in Windows' newer store, by name.
QHash<QString, QByteArray> newerKeys()
{
    QHash<QString, QByteArray> keys;
    NCRYPT_PROV_HANDLE provider = 0;
    if (NCryptOpenStorageProvider(&provider, MS_KEY_STORAGE_PROVIDER, 0) != ERROR_SUCCESS)
        return keys;
    NCryptKeyName *name = nullptr;
    void *state = nullptr;
    while (NCryptEnumKeys(provider, nullptr, &name, &state, NCRYPT_SILENT_FLAG) == ERROR_SUCCESS) {
        NCRYPT_KEY_HANDLE key = 0;
        if (NCryptOpenKey(provider, &key, name->pszName, name->dwLegacyKeySpec,
                          NCRYPT_SILENT_FLAG) == ERROR_SUCCESS) {
            DWORD size = 0;
            QByteArray blob(4096, '\0');
            if (NCryptExportKey(
                    key, 0, BCRYPT_RSAPUBLIC_BLOB, nullptr, reinterpret_cast<PBYTE>(blob.data()),
                    static_cast<DWORD>(blob.size()), &size, NCRYPT_SILENT_FLAG) == ERROR_SUCCESS)
                keys.insert(QString::fromWCharArray(name->pszName), blob.first(size));
            NCryptFreeObject(key);
        }
        NCryptFreeBuffer(name);
    }
    if (state)
        NCryptFreeBuffer(state);
    NCryptFreeObject(provider);
    return keys;
}

// The same for the older store, whose numbers have their lowest byte first.
QHash<QString, QByteArray> olderKeys()
{
    QHash<QString, QByteArray> keys;
    HCRYPTPROV provider = 0;
    if (!CryptAcquireContextW(&provider, nullptr, MS_ENH_RSA_AES_PROV_W, PROV_RSA_AES,
                              CRYPT_VERIFYCONTEXT | CRYPT_SILENT))
        return keys;
    QByteArrayList names;
    QByteArray name(1024, '\0');
    auto size = static_cast<DWORD>(name.size());
    for (DWORD which = CRYPT_FIRST; CryptGetProvParam(
             provider, PP_ENUMCONTAINERS, reinterpret_cast<BYTE *>(name.data()), &size, which);
         which = CRYPT_NEXT, size = static_cast<DWORD>(name.size()))
        names.append(QByteArray(name.constData()));
    CryptReleaseContext(provider, 0);

    for (const QByteArray &container : std::as_const(names)) {
        if (!CryptAcquireContextA(&provider, container.constData(), MS_ENH_RSA_AES_PROV_A,
                                  PROV_RSA_AES, CRYPT_SILENT))
            continue;
        for (const DWORD purpose : {DWORD(AT_KEYEXCHANGE), DWORD(AT_SIGNATURE)}) {
            HCRYPTKEY key = 0;
            if (!CryptGetUserKey(provider, purpose, &key))
                continue;
            QByteArray blob(4096, '\0');
            auto length = static_cast<DWORD>(blob.size());
            if (CryptExportKey(key, 0, PUBLICKEYBLOB, 0, reinterpret_cast<BYTE *>(blob.data()),
                               &length)) {
                blob.truncate(static_cast<qsizetype>(length));
                std::reverse(blob.begin(), blob.end());
                keys.insert(QString::fromLatin1(container) + QString::number(purpose), blob);
            }
            CryptDestroyKey(key);
        }
        CryptReleaseContext(provider, 0);
    }
    return keys;
}

} // namespace

QStringList placesInKeyStores(const CollectorIdentity &identity)
{
    QStringList places;
    const QByteArray certificate = identity.certificate().toDer();
    for (const wchar_t *name : {L"MY", L"CA", L"Root", L"TrustedPeople", L"AddressBook"}) {
        const HCERTSTORE store =
            CertOpenStore(CERT_STORE_PROV_SYSTEM_W, 0, 0,
                          CERT_SYSTEM_STORE_CURRENT_USER | CERT_STORE_READONLY_FLAG |
                              CERT_STORE_OPEN_EXISTING_FLAG,
                          name);
        if (!store)
            continue;
        PCCERT_CONTEXT found = nullptr;
        while ((found = CertEnumCertificatesInStore(store, found))) {
            if (certificate ==
                QByteArrayView(found->pbCertEncoded, static_cast<qsizetype>(found->cbCertEncoded)))
                places.append(QStringLiteral("certificate store ") + QString::fromWCharArray(name));
        }
        CertCloseStore(store, 0);
    }

    const QByteArray modulus =
        readRsaPrivateKey(identity.key().toDer()).value_or(RsaNumbers()).modulus;
    if (modulus.isEmpty())
        return {QStringLiteral("the key could not be read")};
    const auto look = [&](const QHash<QString, QByteArray> &keys, const QString &store) {
        for (const auto &[name, blob] : keys.asKeyValueRange()) {
            if (blob.contains(modulus))
                places.append(store + name);
        }
    };
    look(newerKeys(), QStringLiteral("key store: "));
    look(olderKeys(), QStringLiteral("older key store: "));
    return places;
}

} // namespace highraven
