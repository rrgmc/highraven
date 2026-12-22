#include "secure/CollectorPairing.h"

#include "secure/Hex.h"
#include "secure/MachinePairing.h"
#include "secure/PairingNumber.h"

#include <QCryptographicHash>
#include <QSet>
#include <QTest>

using namespace highraven;
using namespace std::chrono_literals;
using Answer = CollectorPairing::Answer;
using Time = CollectorPairing::Time;
using WhyClosed = CollectorPairing::WhyClosed;

// The messages of pairing with no network and no clock. The two sides over TLS are in
// tst_machinepairer.
class PairingTest : public QObject
{
    Q_OBJECT

private slots:
    void init();

    void makesTheSameNumberForTheSameValues();
    void everythingChangesTheNumber();
    void pairs();
    void givesAViewerOneToken();
    void givesTheTokensAgain();
    void givesNoTokensBeforeAllow();
    void givesNoTokensWithoutTheProof();
    void keepsNothingWhenItCannotBeStored();

    void answersNobodyWhenClosed();
    void closesAfterFiveMinutes();
    void takesOneAtATime();
    void countsATryAtTheFirstMessage();
    void closesAfterTheLastTry();
    void startsAgainWhenOpenedAgain();

    void refusesAChangedValue();
    void refusesALateValue();
    void cannotChangeAValueOnceShown();
    void refusesAReplayedStart();
    void refusesMessagesOfAnotherPairing();
    void forgetsASilentMachine();
    void waitsForTheOtherUserOnlySoLong();
    void saysWhenItWasRefused();
    void endsWhenTheMachineCancels();
    void allowsOnlyWhatWasOnTheScreen();

    void aProgramInBetweenThatRelaysShowsAnotherNumber();
    void aProgramInBetweenWithItsOwnValuesShowsAnotherNumber();
    void aProgramInBetweenCannotChooseAfterSeeing();
    void aProgramInBetweenCannotCollect();

    void pairsItsOwnMachineWithTheSecret();
    void refusesALocalRequestThatIsNot_data();
    void refusesALocalRequestThatIsNot();

    void refusesMalformedMessages_data();
    void refusesMalformedMessages();
    void refusesAnotherVersion();
    void theMachineRefusesMalformedAnswers();

private:
    Answer send(const QJsonObject &message) { return m_collector->handle(message, false, m_now); }
    // Brings a machine to the point where both numbers show.
    void showNumbers(MachinePairing &machine);
    QString error(const Answer &answer) const
    {
        return answer.body.value(QStringLiteral("error")).toString();
    }
    QString reason(const Answer &answer) const
    {
        return answer.body.value(QStringLiteral("reason")).toString();
    }
    QString requestId()
    {
        return m_collector->request(m_now).value_or(CollectorPairing::Request()).id;
    }

    // Known values, always other ones, so that no test depends on chance.
    RandomSource m_random;
    quint64 m_randomCount = 0;
    Time m_now;
    Fingerprint m_key = Fingerprint::ofPublicKey("the collector's key");
    std::optional<CollectorPairing> m_collector;
    QList<PairedMachine> m_stored;
    bool m_canStore = true;
};

void PairingTest::init()
{
    m_randomCount = 0;
    m_random = [this](qsizetype count) {
        QByteArray bytes;
        while (bytes.size() < count)
            bytes += QCryptographicHash::hash(QByteArray::number(++m_randomCount),
                                              QCryptographicHash::Sha256);
        return bytes.first(count);
    };
    m_now = Time() + 1h;
    m_stored.clear();
    m_canStore = true;
    m_collector.emplace(
        m_key, QStringLiteral("home"),
        [this](const PairedMachine &machine) {
            if (m_canStore)
                m_stored.append(machine);
            return m_canStore;
        },
        m_random);
    m_collector->open(m_now);
}

void PairingTest::showNumbers(MachinePairing &machine)
{
    const Answer started = send(machine.start());
    QCOMPARE(started.status, 200);
    const auto reveal = machine.reveal(started.body, m_key);
    QVERIFY(reveal);
    const Answer revealed = send(*reveal);
    QCOMPARE(revealed.status, 200);
    QVERIFY(m_collector->request(m_now));
}

// Worked out by another program from the description in docs/protocol.md.
void PairingTest::makesTheSameNumberForTheSameValues()
{
    const QByteArray proof(32, '\x01');
    const QByteArray machineKey = machineKeyOf(proof);
    QCOMPARE(toHex(machineKey),
             QStringLiteral("cbfc7b0d74f61f95ba9b04675f7ef3874dfe7ae11541f57a100bba26baa70a49"));
    QCOMPARE(toHex(pairingCommitment(QStringLiteral("laptop"), machineKey, QByteArray(32, '\x02'))),
             QStringLiteral("8eab4b70599af45c19e81ca3f4ce0ab944ed6143a28ad65e64178fd7853607bc"));
    QCOMPARE(pairingNumber({Fingerprint::ofPublicKey("a key"), QStringLiteral("home"),
                            QStringLiteral("laptop"), machineKey, QByteArray(32, '\x02'),
                            QByteArray(32, '\x03')}),
             QStringLiteral("263021"));
}

void PairingTest::everythingChangesTheNumber()
{
    const PairingValues values{m_key,        QStringLiteral("home"), QStringLiteral("laptop"),
                               m_random(32), m_random(32),           m_random(32)};
    QSet<QString> numbers{pairingNumber(values)};
    const auto with = [&](auto change) {
        PairingValues changed = values;
        change(changed);
        numbers.insert(pairingNumber(changed));
    };
    with([](auto &v) { v.collector = Fingerprint::ofPublicKey("another key"); });
    with([](auto &v) { v.collectorName = QStringLiteral("work"); });
    with([](auto &v) { v.machineName = QStringLiteral("desktop"); });
    with([&](auto &v) { v.machineKey = m_random(32); });
    with([&](auto &v) { v.machineRandom = m_random(32); });
    with([&](auto &v) { v.collectorRandom = m_random(32); });
    with([](auto &v) { std::swap(v.machineRandom, v.collectorRandom); });
    // The same letters, cut elsewhere.
    with([](auto &v) {
        v.collectorName = QStringLiteral("homel");
        v.machineName = QStringLiteral("aptop");
    });
    QCOMPARE(numbers.size(), 9);
    for (const QString &number : std::as_const(numbers))
        QCOMPARE(number.size(), 6);
}

void PairingTest::pairs()
{
    QVERIFY(m_collector->isOpen(m_now));
    QCOMPARE(m_collector->remaining(m_now), 5min);
    MachinePairing machine(QStringLiteral("laptop"), m_random);
    QVERIFY(machine.number().isEmpty());
    const Answer started = send(machine.start());
    QVERIFY(!m_collector->request(m_now)); // no number yet, so nothing to show
    QVERIFY(send(*machine.reveal(started.body, m_key)).status == 200);

    const auto request = m_collector->request(m_now);
    QVERIFY(request);
    QCOMPARE(request->machine, QStringLiteral("laptop"));
    QCOMPARE(machine.collectorName(), QStringLiteral("home"));
    QCOMPARE(request->number, machine.number());
    QCOMPARE(request->number.size(), 6);
    QVERIFY(!request->isAllowed);
    QCOMPARE(send(machine.status()).body.value(QStringLiteral("state")), QStringLiteral("waiting"));

    QVERIFY(m_collector->allow(request->id, m_now));
    QVERIFY(m_collector->request(m_now)->isAllowed);
    QVERIFY(!m_collector->isOpen(m_now)); // one opening, one machine
    QCOMPARE(m_collector->whyClosed(), WhyClosed::Paired);
    QCOMPARE(send(machine.status()).body.value(QStringLiteral("state")), QStringLiteral("allowed"));
    QVERIFY(m_stored.isEmpty());

    const Answer collected = send(machine.collect());
    QCOMPARE(collected.status, 200);
    const auto tokens = MachinePairing::tokensIn(collected.body);
    QVERIFY(tokens);
    QCOMPARE(m_stored.size(), 1);
    QCOMPARE(m_stored.first().name, QStringLiteral("laptop"));
    QVERIFY(!m_stored.first().isLocal);
    QVERIFY(m_stored.first().watcherToken.matches(tokens->watcher));
    QVERIFY(m_stored.first().uiToken.matches(tokens->ui));
    QVERIFY(!m_stored.first().uiToken.matches(tokens->watcher));
    QVERIFY(!m_collector->request(m_now)); // the user has nothing left to do
}

// docs/protocol.md, "A viewer's token": the same number and the same two yeses.
void PairingTest::givesAViewerOneToken()
{
    MachinePairing phone(QStringLiteral("phone"), m_random);
    phone.setAsksSecondary(true); // which means nothing to a viewer
    QJsonObject start = phone.start();
    start.insert(QStringLiteral("kind"), QStringLiteral("viewer"));
    const Answer started = send(start);
    QCOMPARE(started.status, 200);
    QCOMPARE(send(*phone.reveal(started.body, m_key)).status, 200);
    const auto request = m_collector->request(m_now);
    QVERIFY(request);
    QVERIFY(request->isViewer && !request->asksSecondary);
    QCOMPARE(request->number, phone.number());
    QCOMPARE(send(phone.collect()).status, 409);
    QVERIFY(m_collector->allow(request->id, m_now, true));
    const Answer collected = send(phone.collect());
    QCOMPARE(collected.status, 200);
    QCOMPARE(collected.body.keys(), QStringList{QStringLiteral("viewer_token")});
    const QByteArray token =
        collected.body.value(QStringLiteral("viewer_token")).toString().toLatin1();
    QCOMPARE(kindOfToken(token), TokenKind::Viewer);
    QCOMPARE(m_stored.size(), 1);
    QVERIFY(m_stored.first().isViewer() && !m_stored.first().isLocal);
    QVERIFY(m_stored.first().viewerToken.matches(token));
    QVERIFY(m_stored.first().watcherToken.isNull() && m_stored.first().uiToken.isNull() &&
            m_stored.first().collectorToken.isNull());
    QCOMPARE(send(phone.collect()).body, collected.body);
    QCOMPARE(m_stored.size(), 1);
    // A computer takes it for nothing.
    QVERIFY(!MachinePairing::tokensIn(collected.body));

    // Another kind is refused, and uses up no try. With the secret of this computer, so is this
    // one.
    m_collector->open(m_now);
    MachinePairing other(QStringLiteral("other"), m_random);
    start = other.start();
    start.insert(QStringLiteral("kind"), QStringLiteral("watch"));
    for (int i = 0; i < CollectorPairing::kTries + 1; ++i) {
        const Answer refused = send(start);
        QCOMPARE(refused.status, 400);
        QCOMPARE(error(refused), QStringLiteral("unknown_kind"));
    }
    QVERIFY(m_collector->isOpen(m_now));
    const QByteArray secret = m_random(32);
    m_collector->setLocalSecret(secret);
    const Answer local = m_collector->handle({{QStringLiteral("step"), QStringLiteral("local")},
                                              {QStringLiteral("version"), kPairingVersion},
                                              {QStringLiteral("name"), QStringLiteral("phone")},
                                              {QStringLiteral("kind"), QStringLiteral("viewer")},
                                              {QStringLiteral("secret"), toHex(secret)}},
                                             true, m_now);
    QCOMPARE(error(local), QStringLiteral("unknown_kind"));
    QCOMPARE(m_stored.size(), 1);
}

void PairingTest::givesTheTokensAgain()
{
    MachinePairing machine(QStringLiteral("laptop"), m_random);
    showNumbers(machine);
    QVERIFY(m_collector->allow(requestId(), m_now));
    const Answer first = send(machine.collect());
    m_now += 30s; // the first answer was lost on the way
    QCOMPARE(send(machine.collect()).body, first.body);
    QCOMPARE(m_stored.size(), 1);
    m_now += CollectorPairing::kCollectWithin;
    const Answer late = send(machine.collect());
    QCOMPARE(late.status, 410);
    QVERIFY(!MachinePairing::tokensIn(late.body));
}

void PairingTest::givesNoTokensBeforeAllow()
{
    MachinePairing machine(QStringLiteral("laptop"), m_random);
    showNumbers(machine);
    const Answer early = send(machine.collect());
    QCOMPARE(early.status, 409);
    QCOMPARE(error(early), QStringLiteral("pairing_waiting"));
    QVERIFY(m_stored.isEmpty());
    QVERIFY(m_collector->allow(requestId(), m_now)); // asking early does no harm
    QCOMPARE(send(machine.collect()).status, 200);
}

void PairingTest::givesNoTokensWithoutTheProof()
{
    MachinePairing machine(QStringLiteral("laptop"), m_random);
    showNumbers(machine);
    QVERIFY(m_collector->allow(requestId(), m_now));
    QJsonObject stolen = machine.collect();
    stolen.insert(QStringLiteral("proof"), toHex(m_random(32)));
    const Answer answer = send(stolen);
    QCOMPARE(answer.status, 410);
    QCOMPARE(reason(answer), QStringLiteral("failed"));
    QCOMPARE(send(machine.collect()).status, 410); // and there is no second guess
    QVERIFY(m_stored.isEmpty());
}

void PairingTest::keepsNothingWhenItCannotBeStored()
{
    MachinePairing machine(QStringLiteral("laptop"), m_random);
    showNumbers(machine);
    QVERIFY(m_collector->allow(requestId(), m_now));
    m_canStore = false;
    const Answer answer = send(machine.collect());
    QCOMPARE(answer.status, 500);
    QVERIFY(!MachinePairing::tokensIn(answer.body));
    m_canStore = true;
    QCOMPARE(send(machine.collect()).status, 410);
}

void PairingTest::answersNobodyWhenClosed()
{
    m_collector->close(m_now);
    QVERIFY(!m_collector->isOpen(m_now));
    QCOMPARE(m_collector->whyClosed(), WhyClosed::ByUser);
    const Answer answer = send(MachinePairing(QStringLiteral("laptop"), m_random).start());
    QCOMPARE(answer.status, 403);
    QCOMPARE(error(answer), QStringLiteral("pairing_closed"));
    QVERIFY(!m_collector->request(m_now));
}

void PairingTest::closesAfterFiveMinutes()
{
    m_now += 4min + 55s;
    QVERIFY(m_collector->isOpen(m_now));
    QCOMPARE(m_collector->remaining(m_now), 5s);
    MachinePairing machine(QStringLiteral("laptop"), m_random);
    showNumbers(machine);
    const QString id = requestId();
    m_now += 5s;
    QVERIFY(!m_collector->isOpen(m_now));
    QCOMPARE(m_collector->whyClosed(), WhyClosed::Expired);
    QCOMPARE(m_collector->remaining(m_now), 0s);
    QVERIFY(!m_collector->allow(id, m_now));
    const Answer answer = send(machine.status());
    QCOMPARE(answer.status, 410);
    QCOMPARE(reason(answer), QStringLiteral("expired"));
    QCOMPARE(send(MachinePairing(QStringLiteral("other"), m_random).start()).status, 403);
}

void PairingTest::takesOneAtATime()
{
    MachinePairing first(QStringLiteral("laptop"), m_random);
    showNumbers(first);
    const QString number = m_collector->request(m_now)->number;
    for (int i = 0; i < 20; ++i) {
        const Answer answer = send(MachinePairing(QStringLiteral("other"), m_random).start());
        QCOMPARE(answer.status, 409);
        QCOMPARE(error(answer), QStringLiteral("pairing_busy"));
        QVERIFY(!answer.body.contains(QStringLiteral("random")));
    }
    // They neither take its place nor use up the tries.
    QCOMPARE(m_collector->request(m_now)->number, number);
    QVERIFY(m_collector->allow(requestId(), m_now));
    QCOMPARE(send(first.collect()).status, 200);
}

void PairingTest::countsATryAtTheFirstMessage()
{
    // A program in between that starts, works out the number, and leaves before it is shown.
    for (int i = 0; i < CollectorPairing::kTries; ++i) {
        QVERIFY(m_collector->isOpen(m_now));
        MachinePairing machine(QStringLiteral("laptop"), m_random);
        const Answer started = send(machine.start());
        QCOMPARE(started.status, 200);
        QVERIFY(machine.reveal(started.body, m_key));
        QCOMPARE(send(machine.cancel()).status, 200);
    }
    QVERIFY(!m_collector->isOpen(m_now));
    QCOMPARE(m_collector->whyClosed(), WhyClosed::TooManyTries);
    QCOMPARE(send(MachinePairing(QStringLiteral("laptop"), m_random).start()).status, 403);
}

void PairingTest::closesAfterTheLastTry()
{
    for (int i = 0; i < CollectorPairing::kTries - 1; ++i) {
        MachinePairing machine(QStringLiteral("other"), m_random);
        showNumbers(machine);
        QVERIFY(m_collector->refuse(requestId(), m_now));
    }
    // The last one still works.
    MachinePairing machine(QStringLiteral("laptop"), m_random);
    showNumbers(machine);
    QVERIFY(!m_collector->isOpen(m_now));
    QVERIFY(m_collector->allow(requestId(), m_now));
    QCOMPARE(send(machine.collect()).status, 200);
    QCOMPARE(m_collector->whyClosed(), WhyClosed::Paired);
}

void PairingTest::startsAgainWhenOpenedAgain()
{
    MachinePairing before(QStringLiteral("laptop"), m_random);
    showNumbers(before);
    const QString id = requestId();
    m_now += 4min;
    m_collector->open(m_now);
    QCOMPARE(m_collector->remaining(m_now), 5min);
    QVERIFY(!m_collector->request(m_now));
    QVERIFY(!m_collector->allow(id, m_now));
    QCOMPARE(send(before.status()).status, 410);
    for (int i = 0; i < CollectorPairing::kTries; ++i) {
        MachinePairing machine(QStringLiteral("laptop"), m_random);
        showNumbers(machine);
        QVERIFY(m_collector->refuse(requestId(), m_now));
    }
}

void PairingTest::refusesAChangedValue()
{
    MachinePairing machine(QStringLiteral("laptop"), m_random);
    QJsonObject reveal = *machine.reveal(send(machine.start()).body, m_key);
    const QJsonObject right = reveal;
    reveal.insert(QStringLiteral("random"), toHex(m_random(32)));
    const Answer answer = send(reveal);
    QCOMPARE(answer.status, 410);
    QCOMPARE(reason(answer), QStringLiteral("failed"));
    QVERIFY(!m_collector->request(m_now));
    QCOMPARE(send(right).status, 410); // the right one does not bring it back
}

void PairingTest::refusesALateValue()
{
    MachinePairing machine(QStringLiteral("laptop"), m_random);
    const QJsonObject reveal = *machine.reveal(send(machine.start()).body, m_key);
    m_now += CollectorPairing::kRevealWithin;
    const Answer answer = send(reveal);
    QCOMPARE(answer.status, 410);
    QCOMPARE(reason(answer), QStringLiteral("expired"));
    QVERIFY(!m_collector->request(m_now));
    MachinePairing next(QStringLiteral("laptop"), m_random);
    showNumbers(next); // it is no longer in the way
}

void PairingTest::cannotChangeAValueOnceShown()
{
    MachinePairing machine(QStringLiteral("laptop"), m_random);
    const QJsonObject reveal = *machine.reveal(send(machine.start()).body, m_key);
    QCOMPARE(send(reveal).status, 200);
    const QString number = m_collector->request(m_now)->number;
    QCOMPARE(send(reveal).status, 200); // sent again by the network
    QJsonObject other = reveal;
    other.insert(QStringLiteral("random"), toHex(m_random(32)));
    QCOMPARE(send(other).status, 400);
    QCOMPARE(m_collector->request(m_now)->number, number);
}

void PairingTest::refusesAReplayedStart()
{
    // All that a machine sent in an earlier pairing, once more.
    MachinePairing machine(QStringLiteral("laptop"), m_random);
    const QJsonObject start = machine.start();
    const QJsonObject reveal = *machine.reveal(send(start).body, m_key);
    QCOMPARE(send(reveal).status, 200);
    const QString number = m_collector->request(m_now)->number;
    const QString id = requestId();
    QVERIFY(m_collector->allow(id, m_now));
    QCOMPARE(send(machine.collect()).status, 200);

    m_now += 10min;
    m_collector->open(m_now);
    const Answer started = send(start);
    QCOMPARE(started.status, 200);
    QCOMPARE(send(reveal).status, 410); // the old ID
    QJsonObject renamed = reveal;
    renamed.insert(QStringLiteral("id"), started.body.value(QStringLiteral("id")));
    QCOMPARE(send(renamed).status, 200);
    // The collector's own value is new, so the number is too.
    QVERIFY(m_collector->request(m_now)->number != number);
    QVERIFY(!m_collector->allow(id, m_now));
    QCOMPARE(send(machine.collect()).status, 410);
}

void PairingTest::refusesMessagesOfAnotherPairing()
{
    MachinePairing machine(QStringLiteral("laptop"), m_random);
    showNumbers(machine);
    for (const QString &id : {QString(), QStringLiteral("0"), toHex(m_random(16))}) {
        for (const char *step : {"reveal", "status", "collect", "cancel"}) {
            const Answer answer = send({{QStringLiteral("step"), QString::fromLatin1(step)},
                                        {QStringLiteral("id"), id},
                                        {QStringLiteral("random"), toHex(m_random(32))},
                                        {QStringLiteral("proof"), toHex(m_random(32))}});
            QCOMPARE(answer.status, 410);
            QCOMPARE(reason(answer), QStringLiteral("unknown"));
        }
    }
    QVERIFY(m_collector->request(m_now));
}

void PairingTest::forgetsASilentMachine()
{
    MachinePairing machine(QStringLiteral("laptop"), m_random);
    showNumbers(machine);
    for (int i = 0; i < 10; ++i) { // it goes on asking
        m_now += CollectorPairing::kQuietFor - 1s;
        QCOMPARE(send(machine.status()).status, 200);
    }
    m_now += CollectorPairing::kQuietFor;
    QVERIFY(!m_collector->request(m_now));
    QVERIFY(m_collector->isOpen(m_now));
    QCOMPARE(reason(send(machine.status())), QStringLiteral("expired"));
}

void PairingTest::waitsForTheOtherUserOnlySoLong()
{
    MachinePairing machine(QStringLiteral("laptop"), m_random);
    m_now += 4min + 50s;
    showNumbers(machine);
    QVERIFY(m_collector->allow(requestId(), m_now));
    // Past the five minutes, which no longer matter once it is allowed.
    for (int i = 0; i < 11; ++i) {
        m_now += 10s;
        QCOMPARE(send(machine.status()).status, 200);
    }
    m_now += 10s;
    QCOMPARE(send(machine.collect()).status, 410);
    QVERIFY(m_stored.isEmpty());
}

void PairingTest::saysWhenItWasRefused()
{
    MachinePairing machine(QStringLiteral("laptop"), m_random);
    showNumbers(machine);
    QVERIFY(m_collector->refuse(requestId(), m_now));
    QCOMPARE(reason(send(machine.status())), QStringLiteral("refused"));
    QVERIFY(!m_collector->request(m_now));

    // Also after Allow, as long as the tokens are not handed over.
    MachinePairing second(QStringLiteral("laptop"), m_random);
    showNumbers(second);
    const QString id = requestId();
    QVERIFY(m_collector->allow(id, m_now));
    QVERIFY(m_collector->refuse(id, m_now));
    QCOMPARE(send(second.collect()).status, 410);
    QVERIFY(m_stored.isEmpty());
}

void PairingTest::endsWhenTheMachineCancels()
{
    MachinePairing machine(QStringLiteral("laptop"), m_random);
    showNumbers(machine);
    const QString id = requestId();
    QCOMPARE(send(machine.cancel()).status, 200);
    QVERIFY(!m_collector->request(m_now));
    QVERIFY(!m_collector->allow(id, m_now));
    QVERIFY(m_collector->isOpen(m_now));
}

void PairingTest::allowsOnlyWhatWasOnTheScreen()
{
    MachinePairing machine(QStringLiteral("laptop"), m_random);
    showNumbers(machine);
    const QString seen = requestId();
    QCOMPARE(send(machine.cancel()).status, 200);
    // Another one takes its place while the user moves the mouse to the button.
    MachinePairing other(QStringLiteral("laptop"), m_random);
    showNumbers(other);
    QVERIFY(!m_collector->allow(seen, m_now));
    QVERIFY(!m_collector->refuse(seen, m_now));
    QCOMPARE(send(other.collect()).status, 409);
    QVERIFY(!m_collector->allow(QString(), m_now));
}

// A program in between ends the machine's TLS with a key of its own, and speaks to the collector
// itself. These are the ways it can go on.

void PairingTest::aProgramInBetweenThatRelaysShowsAnotherNumber()
{
    const Fingerprint between = Fingerprint::ofPublicKey("the key of the program in between");
    MachinePairing machine(QStringLiteral("laptop"), m_random);
    const Answer started = send(machine.start());
    const auto reveal = machine.reveal(started.body, between);
    QVERIFY(reveal);
    QCOMPARE(send(*reveal).status, 200);
    // Every value is the same on both sides but for the key that each has seen.
    QVERIFY(m_collector->request(m_now)->number != machine.number());
}

void PairingTest::aProgramInBetweenWithItsOwnValuesShowsAnotherNumber()
{
    const Fingerprint between = Fingerprint::ofPublicKey("the key of the program in between");
    int equal = 0;
    for (int i = 0; i < 1000; ++i) {
        m_collector->open(m_now);
        MachinePairing victim(QStringLiteral("laptop"), m_random);
        MachinePairing attacker(QStringLiteral("laptop"), m_random); // to the real collector
        CollectorPairing fake(
            between, QStringLiteral("home"), [](auto &) { return true; },
            m_random); // to the victim
        fake.open(m_now);
        if (i % 2 == 0) {
            // It may let either side go first, and so know one of the two numbers early.
            showNumbers(attacker);
            QVERIFY(victim.reveal(fake.handle(victim.start(), false, m_now).body, between));
        } else {
            QVERIFY(victim.reveal(fake.handle(victim.start(), false, m_now).body, between));
            showNumbers(attacker);
        }
        equal += m_collector->request(m_now)->number == victim.number() ? 1 : 0;
    }
    QCOMPARE(equal, 0); // one in a million each; the values of this test are always the same
}

void PairingTest::aProgramInBetweenCannotChooseAfterSeeing()
{
    // To the collector it is a machine. Once it has the collector's value it can look for a value
    // of its own that gives the number the victim already shows.
    MachinePairing victim(QStringLiteral("laptop"), m_random);
    const Fingerprint between = Fingerprint::ofPublicKey("the key of the program in between");
    QVERIFY(victim.reveal({{QStringLiteral("id"), QStringLiteral("1")},
                           {QStringLiteral("name"), QStringLiteral("home")},
                           {QStringLiteral("random"), toHex(m_random(32))}},
                          between));

    const QByteArray machineKey = machineKeyOf(m_random(32));
    const QByteArray promised = m_random(32);
    const Answer started =
        send({{QStringLiteral("step"), QStringLiteral("start")},
              {QStringLiteral("version"), kPairingVersion},
              {QStringLiteral("name"), QStringLiteral("laptop")},
              {QStringLiteral("machine_key"), toHex(machineKey)},
              {QStringLiteral("commitment"),
               toHex(pairingCommitment(QStringLiteral("laptop"), machineKey, promised))}});
    QCOMPARE(started.status, 200);
    PairingValues values{m_key,
                         QStringLiteral("home"),
                         QStringLiteral("laptop"),
                         machineKey,
                         promised,
                         *fromHex(started.body.value(QStringLiteral("random")).toString(), 32)};
    // Three equal digits are enough to show that it can look, and that looking is of no use.
    const QStringView wanted = QStringView(victim.number()).first(3);
    while (!pairingNumber(values).startsWith(wanted))
        values.machineRandom = m_random(32);
    const Answer answer = send({{QStringLiteral("step"), QStringLiteral("reveal")},
                                {QStringLiteral("id"), started.body.value(QStringLiteral("id"))},
                                {QStringLiteral("random"), toHex(values.machineRandom)}});
    QCOMPARE(answer.status, 410);
    QVERIFY(!m_collector->request(m_now));
}

void PairingTest::aProgramInBetweenCannotCollect()
{
    // Even with everything the machine has sent, and with Allow clicked, it lacks the proof, which
    // is only sent by a machine whose user has compared the numbers.
    MachinePairing machine(QStringLiteral("laptop"), m_random);
    const QJsonObject start = machine.start();
    showNumbers(machine);
    QVERIFY(m_collector->allow(requestId(), m_now));
    const Answer answer =
        send({{QStringLiteral("step"), QStringLiteral("collect")},
              {QStringLiteral("id"), machine.status().value(QStringLiteral("id"))},
              {QStringLiteral("proof"), start.value(QStringLiteral("machine_key"))}});
    QCOMPARE(answer.status, 410);
    QVERIFY(m_stored.isEmpty());
}

void PairingTest::pairsItsOwnMachineWithTheSecret()
{
    const QByteArray secret = m_random(32);
    m_collector->setLocalSecret(secret);
    m_collector->close(m_now); // the user has not opened anything
    const QJsonObject message{{QStringLiteral("step"), QStringLiteral("local")},
                              {QStringLiteral("version"), kPairingVersion},
                              {QStringLiteral("name"), QStringLiteral("desktop")},
                              {QStringLiteral("secret"), toHex(secret)}};
    // Watcher and the UI may both come.
    for (int i = 1; i <= 2; ++i) {
        const Answer answer = m_collector->handle(message, true, m_now);
        QCOMPARE(answer.status, 200);
        const auto tokens = MachinePairing::tokensIn(answer.body);
        QVERIFY(tokens);
        QCOMPARE(m_stored.size(), i);
        QVERIFY(m_stored.last().isLocal);
        QVERIFY(m_stored.last().uiToken.matches(tokens->ui));
        QVERIFY(m_stored.last().replacedToken.isEmpty());
    }
    QVERIFY(!m_collector->isOpen(m_now));
    // One that was paired over the network says which entry the new one takes the place of.
    QJsonObject again = message;
    again.insert(QStringLiteral("replaces"), QStringLiteral("hru_old"));
    QCOMPARE(m_collector->handle(again, true, m_now).status, 200);
    QCOMPARE(m_stored.last().replacedToken, QByteArray("hru_old"));
    m_canStore = false;
    QCOMPARE(m_collector->handle(message, true, m_now).status, 500);
}

void PairingTest::refusesALocalRequestThatIsNot_data()
{
    QTest::addColumn<bool>("isFromHere");
    QTest::addColumn<bool>("hasSecret");
    QTest::addColumn<bool>("isRight");
    QTest::newRow("from another machine") << false << true << true;
    QTest::newRow("another secret") << true << true << false;
    QTest::newRow("a collector without one") << true << false << true;
}

void PairingTest::refusesALocalRequestThatIsNot()
{
    QFETCH(bool, isFromHere);
    QFETCH(bool, hasSecret);
    QFETCH(bool, isRight);
    const QByteArray secret = m_random(32);
    if (hasSecret)
        m_collector->setLocalSecret(secret);
    const Answer answer =
        m_collector->handle({{QStringLiteral("step"), QStringLiteral("local")},
                             {QStringLiteral("version"), kPairingVersion},
                             {QStringLiteral("name"), QStringLiteral("desktop")},
                             {QStringLiteral("secret"), toHex(isRight ? secret : m_random(32))}},
                            isFromHere, m_now);
    QCOMPARE(answer.status, 403);
    QCOMPARE(error(answer), QStringLiteral("forbidden"));
    QVERIFY(m_stored.isEmpty());
}

void PairingTest::refusesMalformedMessages_data()
{
    QTest::addColumn<QJsonObject>("message");
    const QString hex(64, QLatin1Char('a'));
    const QJsonObject good{{QStringLiteral("step"), QStringLiteral("start")},
                           {QStringLiteral("version"), 1},
                           {QStringLiteral("name"), QStringLiteral("laptop")},
                           {QStringLiteral("machine_key"), hex},
                           {QStringLiteral("commitment"), hex}};
    const auto with = [&](const char *key, const QJsonValue &value) {
        QJsonObject message = good;
        message.insert(QString::fromLatin1(key), value);
        return message;
    };
    QTest::newRow("no name") << with("name", {});
    QTest::newRow("a number as the name") << with("name", 5);
    QTest::newRow("a long name") << with("name", QString(65, QLatin1Char('x')));
    QTest::newRow("a name of two lines") << with("name", QStringLiteral("laptop\nallow me"));
    QTest::newRow("a name that turns the text") << with("name", QStringLiteral("a\u202eb"));
    QTest::newRow("no key") << with("machine_key", {});
    QTest::newRow("a short key") << with("machine_key", hex.chopped(2));
    QTest::newRow("a key in upper case") << with("machine_key", hex.toUpper());
    QTest::newRow("no commitment") << with("commitment", {});
    QTest::newRow("a long commitment") << with("commitment", hex + hex);
}

void PairingTest::refusesMalformedMessages()
{
    QFETCH(QJsonObject, message);
    for (int i = 0; i < CollectorPairing::kTries + 1; ++i) {
        const Answer answer = send(message);
        QCOMPARE(answer.status, 400);
        QCOMPARE(error(answer), QStringLiteral("bad_request"));
    }
    QVERIFY(m_collector->isOpen(m_now)); // they tell nobody anything, so they use up no try
}

void PairingTest::refusesAnotherVersion()
{
    for (const QJsonValue &version : {QJsonValue(), QJsonValue(0), QJsonValue(2)}) {
        QJsonObject start = MachinePairing(QStringLiteral("laptop"), m_random).start();
        start.insert(QStringLiteral("version"), version);
        const Answer answer = send(start);
        QCOMPARE(answer.status, 426);
        QCOMPARE(error(answer), QStringLiteral("protocol_version"));
        QCOMPARE(answer.body.value(QStringLiteral("version")), 1);
    }
    QCOMPARE(send({}).status, 410);
    QCOMPARE(send({{QStringLiteral("step"), QStringLiteral("dance")}}).status, 410);
}

void PairingTest::theMachineRefusesMalformedAnswers()
{
    const QJsonObject good{{QStringLiteral("id"), QStringLiteral("1")},
                           {QStringLiteral("name"), QStringLiteral("home")},
                           {QStringLiteral("random"), toHex(m_random(32))}};
    const auto isTaken = [&](const char *key, const QJsonValue &value) {
        QJsonObject answer = good;
        answer.insert(QString::fromLatin1(key), value);
        MachinePairing machine(QStringLiteral("laptop"), m_random);
        return machine.reveal(answer, m_key).has_value();
    };
    QVERIFY(isTaken("name", QStringLiteral("home")));
    QVERIFY(!isTaken("id", QString()));
    QVERIFY(!isTaken("name", QStringLiteral("home\u202e")));
    QVERIFY(!isTaken("random", QString()));
    QVERIFY(!isTaken("random", QStringLiteral("00")));

    MachinePairing machine(QStringLiteral("laptop"), m_random);
    QVERIFY(!machine.reveal(good, Fingerprint())); // no key was seen
    QVERIFY(machine.reveal(good, m_key));
    QVERIFY(!machine.reveal(good, m_key)); // a second value for the same try

    const QString watcher = QString::fromLatin1(newToken(TokenKind::Watcher));
    const QString ui = QString::fromLatin1(newToken(TokenKind::Ui));
    const auto tokens = [](const QString &first, const QString &second) {
        return MachinePairing::tokensIn({{QStringLiteral("reporter_token"), first},
                                         {QStringLiteral("ui_token"), second}})
            .has_value();
    };
    QVERIFY(tokens(watcher, ui));
    QVERIFY(!tokens(ui, watcher));
    QVERIFY(!tokens(watcher, QString()));

    // A secondary's (docs/protocol.md, "A secondary's token").
    const auto withCollector = [&](const QString &token) {
        return MachinePairing::tokensIn({{QStringLiteral("reporter_token"), watcher},
                                         {QStringLiteral("ui_token"), ui},
                                         {QStringLiteral("collector_token"), token}});
    };
    const QByteArray collector = newToken(TokenKind::Collector);
    QCOMPARE(withCollector(QString::fromLatin1(collector))->collector, collector);
    QVERIFY(withCollector(QString())->collector.isEmpty());
    QVERIFY(!withCollector(ui));
    QVERIFY(!machine.start().contains(QStringLiteral("secondary")));
    machine.setAsksSecondary(true);
    QCOMPARE(machine.start().value(QStringLiteral("secondary")), QJsonValue(true));
}

QTEST_GUILESS_MAIN(PairingTest)
#include "tst_pairing.moc"
