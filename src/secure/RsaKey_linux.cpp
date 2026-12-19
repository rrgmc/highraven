#include "secure/RsaKey.h"

#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/rsa.h>
#include <openssl/x509.h>

#include <array>
#include <memory>

namespace highraven
{

namespace
{

struct Freer {
    void operator()(EVP_PKEY *key) const { EVP_PKEY_free(key); }
    void operator()(EVP_MD_CTX *context) const { EVP_MD_CTX_free(context); }
    void operator()(EVP_PKEY_CTX *context) const { EVP_PKEY_CTX_free(context); }
};
using Key = std::unique_ptr<EVP_PKEY, Freer>;
using Context = std::unique_ptr<EVP_MD_CTX, Freer>;
using KeyContext = std::unique_ptr<EVP_PKEY_CTX, Freer>;

QByteArray failed(const char *what, QString *error)
{
    std::array<char, 256> text{};
    ERR_error_string_n(ERR_get_error(), text.data(), text.size());
    ERR_clear_error();
    *error = QStringLiteral("%1 failed: %2")
                 .arg(QLatin1StringView(what), QString::fromLatin1(text.data()));
    return {};
}

} // namespace

QByteArray makeRsaKey(int bits, QString *error)
{
    const Key key(EVP_PKEY_Q_keygen(nullptr, nullptr, "RSA", static_cast<size_t>(bits)));
    if (!key)
        return failed("EVP_PKEY_Q_keygen", error);
    // The "traditional" encoding, which is PKCS#1 for RSA.
    const int size = i2d_PrivateKey(key.get(), nullptr);
    if (size <= 0)
        return failed("i2d_PrivateKey", error);
    QByteArray der(size, '\0');
    auto *at = reinterpret_cast<unsigned char *>(der.data());
    if (i2d_PrivateKey(key.get(), &at) != size)
        return failed("i2d_PrivateKey", error);
    return der;
}

QByteArray signWithRsaKey(const QByteArray &key, const QByteArray &data, QString *error)
{
    const auto *at = reinterpret_cast<const unsigned char *>(key.constData());
    const Key imported(d2i_PrivateKey(EVP_PKEY_RSA, nullptr, &at, static_cast<long>(key.size())));
    if (!imported)
        return failed("d2i_PrivateKey", error);
    // OpenSSL corrects a damaged prime without a word as it signs, so the signature would not show
    // it.
    const KeyContext check(EVP_PKEY_CTX_new(imported.get(), nullptr));
    if (!check || EVP_PKEY_check(check.get()) != 1)
        return failed("EVP_PKEY_check", error);
    const Context context(EVP_MD_CTX_new());
    const auto *message = reinterpret_cast<const unsigned char *>(data.constData());
    const auto length = static_cast<size_t>(data.size());
    size_t size = 0;
    if (!context ||
        EVP_DigestSignInit(context.get(), nullptr, EVP_sha256(), nullptr, imported.get()) != 1 ||
        EVP_DigestSign(context.get(), nullptr, &size, message, length) != 1)
        return failed("EVP_DigestSign", error);
    QByteArray signature(static_cast<qsizetype>(size), '\0');
    if (EVP_DigestSign(context.get(), reinterpret_cast<unsigned char *>(signature.data()), &size,
                       message, length) != 1)
        return failed("EVP_DigestSign", error);
    signature.truncate(static_cast<qsizetype>(size));
    return signature;
}

} // namespace highraven
