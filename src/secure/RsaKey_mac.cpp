#include "secure/RsaKey.h"

#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>

#include <memory>
#include <type_traits>

namespace highraven
{

namespace
{

struct Releaser {
    void operator()(CFTypeRef object) const { CFRelease(object); }
};
template <typename Ref>
using Owned = std::unique_ptr<std::remove_pointer_t<Ref>, Releaser>;

QByteArray failed(const char *what, CFErrorRef problem, QString *error)
{
    const Owned<CFErrorRef> owned(problem);
    *error = QStringLiteral("%1 failed").arg(QLatin1StringView(what));
    if (owned) {
        const Owned<CFStringRef> text(CFErrorCopyDescription(owned.get()));
        *error += QStringLiteral(": ") + QString::fromCFString(text.get());
    }
    return {};
}

Owned<CFMutableDictionaryRef> attributes()
{
    Owned<CFMutableDictionaryRef> dictionary(CFDictionaryCreateMutable(
        nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
    CFDictionarySetValue(dictionary.get(), kSecAttrKeyType, kSecAttrKeyTypeRSA);
    return dictionary;
}

} // namespace

QByteArray makeRsaKey(int bits, QString *error)
{
    const Owned<CFMutableDictionaryRef> wanted = attributes();
    const Owned<CFNumberRef> size(CFNumberCreate(nullptr, kCFNumberIntType, &bits));
    CFDictionarySetValue(wanted.get(), kSecAttrKeySizeInBits, size.get());
    // In memory only: no keychain item, and so no question to the user.
    CFDictionarySetValue(wanted.get(), kSecAttrIsPermanent, kCFBooleanFalse);
    CFErrorRef problem = nullptr;
    const Owned<SecKeyRef> key(SecKeyCreateRandomKey(wanted.get(), &problem));
    if (!key)
        return failed("SecKeyCreateRandomKey", problem, error);
    const Owned<CFDataRef> data(SecKeyCopyExternalRepresentation(key.get(), &problem));
    if (!data)
        return failed("SecKeyCopyExternalRepresentation", problem, error);
    return QByteArray::fromCFData(data.get());
}

QByteArray signWithRsaKey(const QByteArray &key, const QByteArray &data, QString *error)
{
    const Owned<CFMutableDictionaryRef> description = attributes();
    CFDictionarySetValue(description.get(), kSecAttrKeyClass, kSecAttrKeyClassPrivate);
    const Owned<CFDataRef> keyData(key.toCFData());
    CFErrorRef problem = nullptr;
    const Owned<SecKeyRef> imported(
        SecKeyCreateWithData(keyData.get(), description.get(), &problem));
    if (!imported)
        return failed("SecKeyCreateWithData", problem, error);
    const Owned<CFDataRef> message(data.toCFData());
    const Owned<CFDataRef> signature(
        SecKeyCreateSignature(imported.get(), kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256,
                              message.get(), &problem));
    if (!signature)
        return failed("SecKeyCreateSignature", problem, error);
    return QByteArray::fromCFData(signature.get());
}

} // namespace highraven
