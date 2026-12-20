#pragma once

#include <QJsonValue>
#include <QString>
#include <QUrl>

#include <optional>

namespace highraven
{

// "ntfy" in the collector's config.json: where the notices for the phone go.
struct NtfyAddress {
    QUrl server; // where it is published, such as "http://ntfy.example/"; empty for nowhere
    QString topic;
    QString token; // empty for none

    bool isSet() const { return !topic.isEmpty(); }
    // The whole address, as it is in the file. Empty when it is not set.
    QString address() const { return isSet() ? server.toString() + topic : QString(); }

    bool operator==(const NtfyAddress &) const = default;

    // Reads {"address": "http://ntfy.example/topic", "token": "…"}. Gives nothing for something
    // wrong, and says what in `error`, without the token.
    static std::optional<NtfyAddress> fromJson(const QJsonValue &json, QString &error);
};

} // namespace highraven
