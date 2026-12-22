#pragma once

#include "discovery/CollectorSeeker.h"
#include "paired/PairedList.h"
#include "secure/MachinePairer.h"

#include <QObject>

#include <memory>
#include <vector>

namespace highraven
{

// "Connect to a collector…", for the UI, Watcher's tray menu and its `pair` command: finds the
// collectors, pairs with the one that the user picks, and stores it in the list that all programs
// of this computer share. Nothing here has a window.
class CollectorPairer : public QObject
{
    Q_OBJECT

public:
    struct Candidate {
        Fingerprint id;
        QString name;
        QString version;
        bool isOpen = false;    // for pairing, when it was asked
        bool isPaired = false;  // with this computer. It can be paired again
        QList<HostPort> places; // it can be reached in more than one way
        // The name of its primary, for a secondary that takes other computers (docs/one-app.md, "A
        // secondary for other computers"); empty for a primary. Never copied from.
        QString secondaryOf{};

        bool operator==(const Candidate &) const = default;
    };

    explicit CollectorPairer(const AppPaths &paths, QObject *parent = nullptr);
    ~CollectorPairer() override;

    // The list of those that answered, those that can be picked first. Anybody can answer with the
    // fingerprint of another collector. That only adds: a way to reach it, that it is open, or a
    // row of its own beside the collector's, and never changes what the collector's own answer
    // says.
    static QList<Candidate> candidatesOf(const QList<FoundCollector> &answers,
                                         const PairedList::Content &paired);

    // Asks the network, which takes a second. Then found().
    void seek();
    bool isSeeking() const { return m_seeker.isRunning(); }

    // For the tries from now on: asks for the token of a secondary too, for this computer's
    // collector, which the collector's owner may give or not (docs/protocol.md, "A secondary's
    // token"). paired() then has it, or not.
    void setAsksSecondary(bool asks) { m_asksSecondary = asks; }

    // One try. With a candidate, only the collector with its key is taken.
    void connectTo(const Candidate &candidate);
    // To what the user typed. False when that is no address.
    bool connectTo(const QString &address);
    // Whether one of these has been started and has not ended.
    bool isPairing() const { return m_isPairing; }
    // "They match". The collector's own Allow may come before or after it.
    void confirm();
    // Without failed() after it.
    void cancel();

signals:
    // `error` says why nobody could be asked, and is empty when nobody answered.
    void found(const QList<highraven::CollectorPairer::Candidate> &candidates,
               const QString &error);
    // Show the number, and ask whether the collector shows the same.
    void numberReady(const QString &number, const QString &collectorName);
    void allowed();
    // One of these two ends a try.
    void paired(const highraven::KnownCollector &collector);
    void failed(const QString &why); // in words for the user

private:
    void tryNext();
    void begin(const HostPort &place, const std::optional<Fingerprint> &claimed);
    void store(const PairedCollector &collector, const std::optional<HostPort> &byHand);
    void leave(const KnownCollector &old, const KnownCollector &now);
    void fail(const QString &why);

    const AppPaths m_paths;
    const PairedList m_list;
    CollectorSeeker m_seeker;
    std::unique_ptr<MachinePairer> m_pairer;
    std::vector<std::unique_ptr<PinnedClient>> m_probes; // also the last one that says goodbye
    int m_waiting = 0;                                   // probes without an answer
    Fingerprint m_tried;                                 // whom they look for
    QList<HostPort> m_left;                              // where no probe looked yet
    std::optional<HostPort> m_byHand;
    bool m_isPairing = false;
    bool m_asksSecondary = false;
};

} // namespace highraven
