#pragma once

#include "protocol/Machine.h"
#include "secure/CollectorPairing.h"

#include <QObject>
#include <QTimer>

#include <functional>
#include <utility>

namespace highraven
{

class Machines;

// Pairing on the collector's side, for whoever sits at it: the tray menu calls these functions
// itself, and the `pair` command and the UI of this computer call them through the API. Gives
// CollectorPairing its clock.
class PairingDesk : public QObject
{
    Q_OBJECT

public:
    PairingDesk(const Fingerprint &own, const QString &name, Machines &machines,
                QObject *parent = nullptr);

    void setLocalSecret(const QByteArray &secret) { m_pairing.setLocalSecret(secret); }
    // Gives the link for a phone or tablet, or nothing when none could reach the collector. Asked
    // at each open(), as the computer's addresses change.
    void setLinkSource(std::function<QString()> source) { m_linkSource = std::move(source); }
    // The collector's own key.
    const Fingerprint &fingerprint() const { return m_own; }

    // "Pair a machine…": for five minutes, or until one has paired.
    void open();
    void close();
    // Whether a machine may start now. Discovery tells it.
    bool isOpen() const { return m_state.isOpen; }
    const PairingState &state() const { return m_state; }
    // The user's answer to the request that was on the screen. False when it is gone. With
    // `secondary`, a machine that asked to work as a secondary gets its token too.
    bool allow(const QString &requestId, bool secondary = false);
    bool refuse(const QString &requestId);

    // POST /pair, from a machine.
    CollectorPairing::Answer answer(const QJsonObject &message, bool isFromHere);

signals:
    void changed(); // state()

private:
    void look();

    const Fingerprint m_own;
    CollectorPairing m_pairing;
    PairingState m_state;
    std::function<QString()> m_linkSource;
    QString m_link;
    QTimer m_tick;
};

} // namespace highraven
