#include "platform/channel/SessionLink.h"

#include <QUrl>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr auto kStart = "highraven:session/"_L1;
constexpr qsizetype kMaxLength = 1000;

} // namespace

QString sessionLink(const QString &sessionId)
{
    return kStart + QString::fromLatin1(QUrl::toPercentEncoding(sessionId));
}

bool isSessionLink(const QString &text)
{
    return text.startsWith(kStart, Qt::CaseInsensitive);
}

QString sessionOfLink(const QString &link)
{
    if (!isSessionLink(link) || link.size() > kMaxLength)
        return {};
    const QString id =
        QUrl::fromPercentEncoding(QStringView(link).sliced(kStart.size()).toUtf8()).trimmed();
    for (const QChar c : id) {
        if (!c.isPrint())
            return {};
    }
    return id;
}

} // namespace highraven
