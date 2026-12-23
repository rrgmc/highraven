#pragma once

#include "protocol/Notice.h"
#include "protocol/NtfyAddress.h"

#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QQueue>

#include <chrono>

class QNetworkReply;

namespace highraven
{

// Sends the notices to ntfy (docs/collector.md, "ntfy"), one at a time. One that does not arrive
// is logged and dropped: by the time that it would, it is old. Never sends a question.
class Ntfy : public QObject
{
    Q_OBJECT

public:
    Ntfy(NtfyAddress address, std::chrono::milliseconds limit, QObject *parent = nullptr);
    ~Ntfy() override;

    // What a tap on the notification does. The link is for the phone's own High Raven: without the
    // app nothing opens it, and a tap would no longer open ntfy.
    enum class Tap { OpensNtfy, OpensTheSession };

    // Whether it can go into a header as it is: only letters, digits and signs.
    static bool isToken(const QString &text);

    void send(const Notice &notice, Tap tap);

    // What is sent for it.
    static QJsonObject message(const Notice &notice, const QString &topic, Tap tap);

signals:
    // That notice was taken, or dropped.
    void done(qint64 noticeId, bool arrived);

private:
    struct Waiting {
        Notice notice;
        Tap tap = Tap::OpensNtfy;
    };

    void next();

    NtfyAddress m_address;
    const std::chrono::milliseconds m_limit;
    QNetworkAccessManager m_network;
    QQueue<Waiting> m_waiting;
    QPointer<QNetworkReply> m_reply;
};

} // namespace highraven
