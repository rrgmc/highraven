#include "secure/SecureRandom.h"

#include <windows.h>

#include <bcrypt.h>

namespace highraven
{

QByteArray secureRandom(qsizetype count)
{
    QByteArray bytes(count, Qt::Uninitialized);
    if (!BCRYPT_SUCCESS(BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(bytes.data()),
                                        static_cast<ULONG>(count),
                                        BCRYPT_USE_SYSTEM_PREFERRED_RNG)))
        qFatal("The system gives no secure random bytes");
    return bytes;
}

} // namespace highraven
