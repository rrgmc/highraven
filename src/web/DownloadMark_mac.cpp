#include "web/DownloadMark.h"

#include <QUrl>

#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>

namespace highraven
{

bool markAsDownload(const QString &path)
{
    // The system adds the time and the name of the program. Without the address, which would stay
    // with the file wherever it goes.
    const void *keys[] = {kLSQuarantineTypeKey};
    const void *values[] = {kLSQuarantineTypeWebDownload};
    const CFDictionaryRef mark =
        CFDictionaryCreate(kCFAllocatorDefault, keys, values, 1, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);
    const CFURLRef file = QUrl::fromLocalFile(path).toCFURL();
    const bool isMarked =
        file && CFURLSetResourcePropertyForKey(file, kCFURLQuarantinePropertiesKey, mark, nullptr);
    if (file)
        CFRelease(file);
    CFRelease(mark);
    return isMarked;
}

} // namespace highraven
