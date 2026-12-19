#pragma once

#include "secure/Fingerprint.h"

#include <QByteArray>
#include <QString>

namespace highraven
{

// The arithmetic of pairing (docs/protocol.md, "Pairing", says why it is like this).

inline constexpr int kPairingVersion = 1;
// Of the two random values, and of the machine's proof.
inline constexpr qsizetype kPairingRandomSize = 32;

// What the two sides agree on. Each fills it with what it has seen itself, so a program in between
// cannot give both the same.
struct PairingValues {
    Fingerprint collector; // of the key at the other end of the machine's connection, or its own
    QString collectorName;
    QString machineName;
    QByteArray machineKey; // machineKeyOf() the machine's proof
    QByteArray machineRandom;
    QByteArray collectorRandom;
};

// A machine has no key of its own. For one pairing this stands in for it: whoever can show the
// proof is the machine that the number was about.
QByteArray machineKeyOf(const QByteArray &proof);

// Fixes the machine's random value without showing it.
QByteArray pairingCommitment(const QString &machineName, const QByteArray &machineKey,
                             const QByteArray &machineRandom);

// The six digits that both sides show, such as "042317".
QString pairingNumber(const PairingValues &values);

} // namespace highraven
