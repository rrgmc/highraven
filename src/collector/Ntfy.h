#pragma once

#include "protocol/Notice.h"

#include <QJsonValue>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QQueue>
#include <QUrl>

#include <chrono>
#include <optional>

class QNetworkReply;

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

// Sends the notices to ntfy (docs/collector.md, "ntfy"), one at a time. One that does not arrive
// is logged and dropped: by the time that it would, it is old. Never sends a question.
class Ntfy : public QObject
{
    Q_OBJECT

public:
    Ntfy(NtfyAddress address, std::chrono::milliseconds limit, QObject *parent = nullptr);
    ~Ntfy() override;

    void send(const Notice &notice);

    // What is sent for it.
    static QJsonObject message(const Notice &notice, const QString &topic);

signals:
    // That notice was taken, or dropped.
    void done(qint64 noticeId, bool arrived);

private:
    void next();

    const NtfyAddress m_address;
    const std::chrono::milliseconds m_limit;
    QNetworkAccessManager m_network;
    QQueue<Notice> m_waiting;
    QPointer<QNetworkReply> m_reply;
};

} // namespace highraven
