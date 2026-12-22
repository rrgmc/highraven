#pragma once

#include "secure/MachinePairing.h"
#include "secure/PinnedClient.h"

#include <QObject>
#include <QString>
#include <QTimer>

#include <chrono>
#include <memory>
#include <optional>

namespace highraven
{

// What a machine keeps of a collector it has paired with.
struct PairedCollector {
    Fingerprint fingerprint; // its ID
    QString name;
    QString host; // where it was reached
    quint16 port = 0;
    MachineTokens tokens;
};

// Pairs this machine with one collector, for Watcher's tray menu, its `pair` command and the UI:
// sends the messages of MachinePairing, and asks about once a second whether the collector's user
// has answered. Nothing is kept here: whoever gets paired() stores it.
//
// One try for one object. It never starts again by itself, as every try is one more chance for a
// program in between.
class MachinePairer : public QObject
{
    Q_OBJECT

public:
    enum class Failure {
        Unreachable,
        WrongServer, // another key than the one that discovery, or the file, said
        NotOpen,     // the collector is not open for pairing
        Busy,        // it is pairing another machine
        Refused,     // by the collector's user
        Expired,
        OtherVersion,
        Failed,   // an answer that makes no sense, or somebody changes the messages on the way
        Cancelled // from here
    };

    explicit MachinePairer(const QString &machineName, QObject *parent = nullptr);
    ~MachinePairer() override;

    // Before start(): asks for the token of a secondary too, for this machine's collector. The
    // collector's owner may give it or not.
    void setAsksSecondary(bool asks) { m_pairing.setAsksSecondary(asks); }

    // With `claimed`, the key that discovery heard of, another server is turned away at once.
    // Without, for an address typed by hand, the key is whatever is there. Either way only the
    // number proves it.
    void start(const QString &host, quint16 port, const std::optional<Fingerprint> &claimed);
    // With the collector of this machine, whose folder this is. Needs no number and no user. The
    // entry of `replacedToken`, the UI's token until now, leaves the collector's list for the new
    // one.
    void startLocally(const QString &collectorFolder, const QByteArray &replacedToken = {});

    // The user says that the collector shows the same number. The tokens are asked for only after
    // this and the collector's own Allow, whichever comes first.
    void confirm();
    // Stops, and tells the collector.
    void cancel();

    // For the tests: how long to wait between two questions to the collector, and for an answer.
    void setPollInterval(std::chrono::milliseconds interval) { m_poll.setInterval(interval); }
    void setAnswerLimit(std::chrono::milliseconds limit) { m_answerLimit = limit; }

signals:
    // Show both, and ask the user whether the collector shows the same number.
    void numberReady(const QString &number, const QString &collectorName);
    // The collector's user has clicked Allow. This side's confirm() may still be missing.
    void allowed();
    // One of these two ends it.
    void paired(const highraven::PairedCollector &collector);
    void failed(highraven::MachinePairer::Failure why, const QString &error);

private:
    enum class State { New, Starting, Comparing, Allowed, Collecting, Over };

    void connectTo(const QString &host, quint16 port, std::unique_ptr<PinnedClient> client);
    template <typename Handler>
    void post(const QJsonObject &message, Handler handler);
    void takeStart(const QJsonObject &answer);
    void poll();
    void collectWhenAgreed();
    void finishWith(const QJsonObject &answer, const QString &collectorName);
    void fail(Failure why, const QString &error);
    void failWith(const PinnedAnswer &answer);
    // Whether a question that got no answer may be asked again.
    bool mayAskAgain(const PinnedAnswer &answer);

    const QString m_machineName;
    MachinePairing m_pairing;
    std::unique_ptr<PinnedClient> m_client;
    QTimer m_poll;
    std::chrono::milliseconds m_answerLimit = std::chrono::seconds(5);
    State m_state = State::New;
    bool m_isConfirmed = false;
    int m_silences = 0;
};

} // namespace highraven
