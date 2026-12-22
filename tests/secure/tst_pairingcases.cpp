// The arithmetic of pairing, by the cases that the phone apps share (tests/cases/README.md).
#include "secure/Hex.h"
#include "secure/PairingNumber.h"
#include "support/SharedCases.h"

#include <QTest>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;

class PairingCasesTest : public QObject
{
    Q_OBJECT

private slots:
    void makesTheNumber_data()
    {
        QVERIFY(addSharedCases(u"pairing.json"_s,
                               {u"fingerprint"_s, u"collector_name"_s, u"machine_name"_s,
                                u"proof"_s, u"machine_random"_s, u"collector_random"_s}));
    }
    void makesTheNumber()
    {
        const QJsonObject input = caseInput();
        const auto bytes = [&input](QLatin1StringView key) {
            return fromHex(input.value(key).toString(), 32);
        };
        const auto fingerprint = Fingerprint::fromString(input.value("fingerprint"_L1).toString());
        const auto proof = bytes("proof"_L1);
        const auto machineRandom = bytes("machine_random"_L1);
        const auto collectorRandom = bytes("collector_random"_L1);
        QVERIFY(fingerprint && proof && machineRandom && collectorRandom);
        const QString machine = input.value("machine_name"_L1).toString();
        const QByteArray key = machineKeyOf(*proof);
        const QString number =
            pairingNumber({*fingerprint, input.value("collector_name"_L1).toString(), machine, key,
                           *machineRandom, *collectorRandom});
        COMPARE_WITH_CASE(
            (QJsonObject{{"machine_key"_L1, toHex(key)},
                         {"commitment"_L1, toHex(pairingCommitment(machine, key, *machineRandom))},
                         {"number"_L1, number}}));
    }
};

QTEST_GUILESS_MAIN(PairingCasesTest)
#include "tst_pairingcases.moc"
