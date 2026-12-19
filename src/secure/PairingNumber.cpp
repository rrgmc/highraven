#include "secure/PairingNumber.h"

#include <QCryptographicHash>
#include <QtEndian>

#include <initializer_list>

namespace highraven
{

namespace
{

// The label keeps a hash made for one purpose from being of use for another, and holds the
// version. Each part comes after its size, so no two lists of parts make the same bytes.
QByteArray hashOf(const char *label, std::initializer_list<QByteArray> parts)
{
    QCryptographicHash hash(QCryptographicHash::Sha256);
    const auto add = [&hash](const QByteArray &part) {
        const quint32 size = qToBigEndian(static_cast<quint32>(part.size()));
        hash.addData(QByteArrayView(reinterpret_cast<const char *>(&size), sizeof size));
        hash.addData(part);
    };
    add(label);
    for (const QByteArray &part : parts)
        add(part);
    return hash.result();
}

} // namespace

QByteArray machineKeyOf(const QByteArray &proof)
{
    return hashOf("highraven pairing 1: machine key", {proof});
}

QByteArray pairingCommitment(const QString &machineName, const QByteArray &machineKey,
                             const QByteArray &machineRandom)
{
    return hashOf("highraven pairing 1: commitment",
                  {machineName.toUtf8(), machineKey, machineRandom});
}

QString pairingNumber(const PairingValues &values)
{
    const QByteArray hash = hashOf("highraven pairing 1: number",
                                   {values.collector.bytes(), values.collectorName.toUtf8(),
                                    values.machineName.toUtf8(), values.machineKey,
                                    values.machineRandom, values.collectorRandom});
    // 64 bits for a million numbers: none is noticeably more likely.
    const auto large = qFromBigEndian<quint64>(hash.constData());
    return QStringLiteral("%1").arg(large % 1'000'000, 6, 10, QLatin1Char('0'));
}

} // namespace highraven
