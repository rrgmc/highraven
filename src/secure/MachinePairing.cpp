#include "secure/MachinePairing.h"

#include "secure/Hex.h"
#include "secure/ShownName.h"
#include "secure/Tokens.h"

namespace highraven
{

using namespace Qt::StringLiterals;

MachinePairing::MachinePairing(const QString &machineName, const RandomSource &random)
    : m_proof(random(kPairingRandomSize))
{
    m_values.machineName = toShownName(machineName);
    m_values.machineKey = machineKeyOf(m_proof);
    m_values.machineRandom = random(kPairingRandomSize);
}

QJsonObject MachinePairing::start() const
{
    const QByteArray commitment =
        pairingCommitment(m_values.machineName, m_values.machineKey, m_values.machineRandom);
    QJsonObject start{{"step"_L1, "start"_L1},
                      {"version"_L1, kPairingVersion},
                      {"name"_L1, m_values.machineName},
                      {"machine_key"_L1, toHex(m_values.machineKey)},
                      {"commitment"_L1, toHex(commitment)}};
    if (m_asksSecondary)
        start.insert("secondary"_L1, true);
    return start;
}

std::optional<QJsonObject> MachinePairing::reveal(const QJsonObject &answer,
                                                  const Fingerprint &server)
{
    const QString id = answer.value("id"_L1).toString();
    const QString name = answer.value("name"_L1).toString();
    const std::optional<QByteArray> random =
        fromHex(answer.value("random"_L1).toString(), kPairingRandomSize);
    if (!m_number.isEmpty() || server.isNull() || id.isEmpty() || !isShownName(name) || !random)
        return std::nullopt;
    m_id = id;
    m_values.collector = server;
    m_values.collectorName = name;
    m_values.collectorRandom = *random;
    m_number = pairingNumber(m_values);
    QJsonObject reveal = message("reveal"_L1);
    reveal.insert("random"_L1, toHex(m_values.machineRandom));
    return reveal;
}

QJsonObject MachinePairing::status() const
{
    return message("status"_L1);
}

QJsonObject MachinePairing::collect() const
{
    QJsonObject collect = message("collect"_L1);
    collect.insert("proof"_L1, toHex(m_proof));
    return collect;
}

QJsonObject MachinePairing::cancel() const
{
    return message("cancel"_L1);
}

QJsonObject MachinePairing::message(QLatin1StringView step) const
{
    return {{"step"_L1, step}, {"id"_L1, m_id}};
}

std::optional<MachineTokens> MachinePairing::tokensIn(const QJsonObject &answer)
{
    const MachineTokens tokens{answer.value("reporter_token"_L1).toString().toUtf8(),
                               answer.value("ui_token"_L1).toString().toUtf8(),
                               answer.value("collector_token"_L1).toString().toUtf8()};
    if (kindOfToken(tokens.reporter) != TokenKind::Reporter ||
        kindOfToken(tokens.ui) != TokenKind::Ui ||
        (!tokens.collector.isEmpty() && kindOfToken(tokens.collector) != TokenKind::Collector))
        return std::nullopt;
    return tokens;
}

} // namespace highraven
