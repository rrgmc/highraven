#include "secure/SecureRandom.h"

#include <algorithm>

#include <sys/random.h>
#include <unistd.h>

namespace highraven
{

QByteArray secureRandom(qsizetype count)
{
    constexpr qsizetype kAtOnce = 256; // the most getentropy() gives
    QByteArray bytes(count, Qt::Uninitialized);
    for (qsizetype done = 0; done < count; done += kAtOnce) {
        const auto size = static_cast<size_t>(std::min(kAtOnce, count - done));
        if (::getentropy(bytes.data() + done, size) != 0)
            qFatal("The system gives no secure random bytes");
    }
    return bytes;
}

} // namespace highraven
