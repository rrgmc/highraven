#pragma once

#include <QJsonValue>
#include <QString>

#include <optional>

namespace highraven
{

// "notify" in the collector's config.json: which kinds of notices are on.
struct NoticeRules {
    bool ciFailed = false;
    bool prMerged = false;

    // Reads {"ci_failed": true}. What is not there keeps its default. Gives nothing for a wrong
    // name or value, and says which in `error`.
    static std::optional<NoticeRules> fromJson(const QJsonValue &json, QString &error);
};

} // namespace highraven
