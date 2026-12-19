#include "forge/ForgeClient.h"

#include "protocol/Text.h"

#include <QUrl>

namespace highraven
{

using namespace Qt::StringLiterals;

int maxItems(ForgeKind kind)
{
    // GitLab has no way to ask about several things at once.
    return kind == ForgeKind::GitHub ? 20 : 5;
}

ForgeAnswer noAnswer(ForgeAnswer::Outcome outcome, qsizetype itemCount, const QString &error)
{
    ForgeAnswer answer;
    answer.outcome = outcome;
    answer.results = QList<ForgeResult>(itemCount);
    answer.error = error;
    return answer;
}

QString forLog(const QString &text, const ForgeEntry &entry)
{
    QString clean = text;
    clean.replace(QString::fromUtf8(entry.token), u"…"_s);
    return cleanLine(clean, 200);
}

QString cleanUrl(const QString &url)
{
    constexpr qsizetype kMaxUrl = 2000;
    const QUrl parsed(url, QUrl::StrictMode);
    const bool isWeb = parsed.scheme() == "https"_L1 || parsed.scheme() == "http"_L1;
    return url.size() <= kMaxUrl && parsed.isValid() && isWeb && !parsed.host().isEmpty()
               ? url
               : QString();
}

QString cleanText(const QString &text)
{
    return cleanLine(text);
}

std::optional<ForgeQuota> quotaIn(const QHttpHeaders &headers, const QString &prefix)
{
    const auto limit = numberIn(headers, prefix + "limit"_L1);
    const auto remaining = numberIn(headers, prefix + "remaining"_L1);
    if (!limit || !remaining)
        return std::nullopt;
    constexpr qint64 kMax = 1'000'000'000'000; // also a time in seconds, far beyond any
    ForgeQuota quota;
    quota.limit = std::min(*limit, kMax);
    quota.remaining = std::min(*remaining, kMax);
    if (const auto reset = numberIn(headers, prefix + "reset"_L1))
        quota.resetAt = Time(std::chrono::seconds(std::min(*reset, kMax)));
    return quota;
}

std::optional<std::chrono::seconds> retryAfterIn(const QHttpHeaders &headers)
{
    const auto seconds = numberIn(headers, "retry-after");
    if (!seconds)
        return std::nullopt;
    return std::chrono::seconds(std::min<qint64>(*seconds, 1'000'000'000));
}

} // namespace highraven
