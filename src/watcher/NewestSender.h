#pragma once

#include "platform/core/WallClock.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QTimer>

#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <vector>

namespace highraven
{

class CollectorLink;
class CollectorWatch;
class PinnedReply;
struct PinnedAnswer;

// Sends the newest reading of each thing to every paired collector, over the connection that is
// there. They are kept in memory alone: an old reading is worth nothing, so none waits on disk. A
// collector gets all of them again whenever it is back.
class NewestSender : public QObject
{
    Q_OBJECT

public:
    struct Options {
        QByteArray path;
        QString what; // for the log, when a collector refuses it: "how much of a plan is used"
        qsizetype most = 1; // how many go in one request
        std::function<QJsonObject(const QJsonArray &readings)> body;
        // From then on a reading is not sent any more. Without it, each is until a newer one comes.
        std::optional<std::chrono::milliseconds> goodFor = {};
        // After an answer that is none.
        std::chrono::milliseconds pause = std::chrono::seconds(30);
        std::chrono::milliseconds answerLimit = std::chrono::seconds(30);
    };

    // The collectors must outlive it.
    NewestSender(const CollectorWatch &collectors, Options options, QObject *parent = nullptr);
    ~NewestSender() override;

    // In place of the last one of the same key.
    void send(const QString &key, const QJsonObject &reading);
    // Whatever was not sent yet is not.
    void forget();
    // Sends nothing more.
    void stop();

    // A request is on its way.
    bool isSending() const;

private:
    struct Reading {
        QJsonObject json;
        WallClock::time_point at;
    };
    struct Target {
        QPointer<CollectorLink> link;
        QSet<QString> waiting;
        QPointer<PinnedReply> reply;
        QTimer retry;
        bool wasAnswering = false;
    };

    void follow();
    void linkChanged(Target &target);
    void sendNext(Target &target);
    void sent(Target &target, const PinnedAnswer &answer, const QSet<QString> &keys);
    void dropOld();

    const CollectorWatch &m_collectors;
    const Options m_options;
    std::map<QString, Reading> m_readings;
    std::vector<std::unique_ptr<Target>> m_targets;
    bool m_isStopped = false;
};

} // namespace highraven
