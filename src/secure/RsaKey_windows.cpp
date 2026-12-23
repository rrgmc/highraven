#include "secure/RsaKey.h"

#include "secure/Der.h"

#include <QCryptographicHash>
#include <QScopeGuard>

#include <windows.h>

#include <bcrypt.h>

#include <cstring>
#include <memory>
#include <type_traits>

namespace highraven
{

namespace
{

struct KeyDestroyer {
    void operator()(BCRYPT_KEY_HANDLE key) const { BCryptDestroyKey(key); }
};
using Key = std::unique_ptr<std::remove_pointer_t<BCRYPT_KEY_HANDLE>, KeyDestroyer>;

QByteArray failed(const char *what, NTSTATUS status, QString *error)
{
    *error = QStringLiteral("%1 failed with 0x%2")
                 .arg(QLatin1StringView(what))
                 .arg(static_cast<quint32>(status), 8, 16, QLatin1Char('0'));
    return {};
}

PUCHAR bytesOf(QByteArray &data)
{
    return reinterpret_cast<PUCHAR>(data.data());
}

// So that no part of a private key stays in memory that is given back. Only for what is not shared,
// as data() makes a copy of the rest.
void wipe(QByteArray &data)
{
    SecureZeroMemory(data.data(), static_cast<SIZE_T>(data.size()));
}

void wipe(RsaNumbers &numbers)
{
    for (QByteArray *number : {&numbers.privateExponent, &numbers.prime1, &numbers.prime2,
                               &numbers.exponent1, &numbers.exponent2, &numbers.coefficient})
        wipe(*number);
}

} // namespace

// These keys live in this process only: BCrypt, unlike NCrypt, has no store to put one in.
QByteArray makeRsaKey(int bits, QString *error)
{
    BCRYPT_KEY_HANDLE handle = nullptr;
    NTSTATUS status =
        BCryptGenerateKeyPair(BCRYPT_RSA_ALG_HANDLE, &handle, static_cast<ULONG>(bits), 0);
    if (!BCRYPT_SUCCESS(status))
        return failed("BCryptGenerateKeyPair", status, error);
    const Key key(handle);
    status = BCryptFinalizeKeyPair(key.get(), 0);
    if (!BCRYPT_SUCCESS(status))
        return failed("BCryptFinalizeKeyPair", status, error);

    ULONG size = 0;
    status = BCryptExportKey(key.get(), nullptr, BCRYPT_RSAFULLPRIVATE_BLOB, nullptr, 0, &size, 0);
    QByteArray blob(static_cast<qsizetype>(size), '\0');
    RsaNumbers numbers;
    const auto wiped = qScopeGuard([&] {
        wipe(blob);
        wipe(numbers);
    });
    if (BCRYPT_SUCCESS(status)) {
        status = BCryptExportKey(key.get(), nullptr, BCRYPT_RSAFULLPRIVATE_BLOB, bytesOf(blob),
                                 size, &size, 0);
    }
    if (!BCRYPT_SUCCESS(status))
        return failed("BCryptExportKey", status, error);

    BCRYPT_RSAKEY_BLOB header = {};
    std::memcpy(&header, blob.constData(), sizeof header);
    qsizetype at = sizeof header;
    const auto take = [&](ULONG count) {
        const QByteArray number = blob.mid(at, static_cast<qsizetype>(count));
        at += static_cast<qsizetype>(count);
        return number;
    };
    numbers.publicExponent = take(header.cbPublicExp);
    numbers.modulus = take(header.cbModulus);
    numbers.prime1 = take(header.cbPrime1);
    numbers.prime2 = take(header.cbPrime2);
    numbers.exponent1 = take(header.cbPrime1);
    numbers.exponent2 = take(header.cbPrime2);
    numbers.coefficient = take(header.cbPrime1);
    numbers.privateExponent = take(header.cbModulus);
    return rsaPrivateKeyDer(numbers);
}

QByteArray signWithRsaKey(const QByteArray &key, const QByteArray &data, QString *error)
{
    std::optional<RsaNumbers> numbers = readRsaPrivateKey(key);
    if (!numbers) {
        *error = QStringLiteral("not an RSA key");
        return {};
    }
    BCRYPT_RSAKEY_BLOB header = {};
    header.Magic = BCRYPT_RSAPRIVATE_MAGIC;
    header.BitLength = static_cast<ULONG>(numbers->modulus.size() * 8);
    header.cbPublicExp = static_cast<ULONG>(numbers->publicExponent.size());
    header.cbModulus = static_cast<ULONG>(numbers->modulus.size());
    header.cbPrime1 = static_cast<ULONG>(numbers->prime1.size());
    header.cbPrime2 = static_cast<ULONG>(numbers->prime2.size());
    QByteArray blob;
    const auto wiped = qScopeGuard([&] {
        wipe(blob);
        wipe(*numbers);
    });
    // Its whole size at once, or it would leave copies behind as it grows.
    blob.reserve(static_cast<qsizetype>(sizeof header + header.cbPublicExp + header.cbModulus +
                                        header.cbPrime1 + header.cbPrime2));
    blob.append(reinterpret_cast<const char *>(&header), sizeof header);
    for (const QByteArray *number :
         {&numbers->publicExponent, &numbers->modulus, &numbers->prime1, &numbers->prime2})
        blob += *number;

    BCRYPT_KEY_HANDLE handle = nullptr;
    NTSTATUS status =
        BCryptImportKeyPair(BCRYPT_RSA_ALG_HANDLE, nullptr, BCRYPT_RSAPRIVATE_BLOB, &handle,
                            bytesOf(blob), static_cast<ULONG>(blob.size()), 0);
    if (!BCRYPT_SUCCESS(status))
        return failed("BCryptImportKeyPair", status, error);
    const Key owned(handle);

    BCRYPT_PKCS1_PADDING_INFO padding{BCRYPT_SHA256_ALGORITHM};
    QByteArray hash = QCryptographicHash::hash(data, QCryptographicHash::Sha256);
    QByteArray signature(numbers->modulus.size(), '\0');
    ULONG size = 0;
    status = BCryptSignHash(owned.get(), &padding, bytesOf(hash), static_cast<ULONG>(hash.size()),
                            bytesOf(signature), static_cast<ULONG>(signature.size()), &size,
                            BCRYPT_PAD_PKCS1);
    if (!BCRYPT_SUCCESS(status))
        return failed("BCryptSignHash", status, error);
    signature.truncate(static_cast<qsizetype>(size));
    return signature;
}

} // namespace highraven
