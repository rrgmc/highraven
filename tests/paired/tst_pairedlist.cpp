#include "paired/PairedList.h"
#include "platform/core/PrivateFiles.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <QTimeZone>

#include <array>
#include <memory>
#include <thread>
#include <vector>

using namespace highraven;
using namespace Qt::StringLiterals;

namespace
{

KnownCollector made(const QString &name, bool isLocal = false)
{
    KnownCollector collector;
    collector.id = Fingerprint::ofPublicKey(name.toUtf8());
    collector.name = name;
    collector.isLocal = isLocal;
    collector.watcherToken = "hrr_" + name.toUtf8();
    collector.uiToken = "hru_" + name.toUtf8();
    return collector;
}

QStringList namesOf(const PairedList::Content &content)
{
    QStringList names;
    for (const KnownCollector &collector : content.collectors)
        names.append(collector.name);
    return names;
}

} // namespace

class PairedListTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void isEmptyWithoutAFile();
    void keepsEverything();
    void movesToANewPrimary();
    void isReadableByItsOwnerOnly();
    void refusesADamagedFile_data();
    void refusesADamagedFile();
    void ranksANewOne();
    void replacesOnePairedAgain();
    void remembersAnOwnOneThatWasTakenOff();
    void losesNoChangeOfAnother();
    void readsPlaces_data();
    void readsPlaces();
    void namesTheMachine();

private:
    PairedList::Content load()
    {
        QString error;
        const auto content = PairedList(*m_paths).load(&error);
        if (!content)
            qWarning("%s", qPrintable(error));
        return content.value_or(PairedList::Content());
    }

    std::unique_ptr<QTemporaryDir> m_folder;
    std::unique_ptr<AppPaths> m_paths;
};

void PairedListTest::init()
{
    m_folder = std::make_unique<QTemporaryDir>();
    m_paths = std::make_unique<AppPaths>(m_folder->path());
}

void PairedListTest::isEmptyWithoutAFile()
{
    QString error;
    const auto content = PairedList(*m_paths).load(&error);
    QVERIFY(content && content->collectors.isEmpty());
    QVERIFY(error.isEmpty());
}

void PairedListTest::keepsEverything()
{
    KnownCollector home = made(u"Home \u00e9\u4e2d"_s);
    home.last = HostPort{u"192.0.2.7"_s, 47611};
    home.byHand = {{u"home.example"_s, 47611}, {u"2001:db8::7"_s, 1234}};
    home.collectorToken = "hrc_home"; // this computer's collector is a secondary of it
    QCOMPARE(home.token(TokenKind::Collector), QByteArray("hrc_home"));
    // Which secondaries may take its place.
    home.successors = {1766311200000, {{u"Laptop"_s, Fingerprint::ofPublicKey("laptop")}}};
    const KnownCollector own = made(u"laptop"_s, true);
    QString error;
    QVERIFY2(PairedList(*m_paths).change(
                 [&](PairedList::Content &content) {
                     content.add(home);
                     content.add(own);
                     content.declined.append(Fingerprint::ofPublicKey("old"));
                 },
                 &error),
             qPrintable(error));
    const PairedList::Content content = load();
    QCOMPARE(content.collectors, (QList<KnownCollector>{home, own}));
    QCOMPARE(content.declined, QList{Fingerprint::ofPublicKey("old")});
}

// docs/protocol.md, "A computer moving".
void PairedListTest::movesToANewPrimary()
{
    KnownCollector home = made(u"Home"_s);
    home.collectorToken = "hrc_home";
    const KnownCollector office = made(u"Office"_s);
    KnownCollector laptop = made(u"Laptop"_s);
    laptop.watcherToken = "hrr_new";
    laptop.uiToken = "hru_new";
    laptop.last = HostPort{u"laptop.example"_s, 47611};
    const QDateTime at = QDateTime::fromMSecsSinceEpoch(1766311200000, QTimeZone::UTC);
    QString error;
    const PairedList list(*m_paths);
    QVERIFY2(list.change(
                 [&](PairedList::Content &content) {
                     content.add(home);
                     content.add(office);
                     content.useInstead(office.id);
                     content.moving.append({home.id, laptop.id, QByteArray(64, 'a')});
                     content.moving.append({office.id, laptop.id, QByteArray(64, 'b')});
                     QVERIFY(!content.moveTo(made(u"Away"_s).id, laptop, at));
                     QVERIFY(!content.moveTo(home.id, home, at));
                     QVERIFY(content.moveTo(home.id, laptop, at));
                 },
                 &error),
             qPrintable(error));
    // In Home's place, the main one, and Home aside with when.
    PairedList::Content content = load();
    QCOMPARE(namesOf(content), (QStringList{u"Laptop"_s, u"Office"_s}));
    QCOMPARE(content.collectors.first(), laptop);
    QCOMPARE(content.moved.size(), 1);
    QCOMPARE(content.moved.first().collector, home);
    QVERIFY(content.moved.first().to == laptop.id);
    QCOMPARE(content.moved.first().at, at);
    QCOMPARE(content.moving.size(), 1); // the yes for Home is done
    QVERIFY(content.moving.first().from == office.id);
    QCOMPARE(content.moving.first().key, QByteArray(64, 'b'));
    QVERIFY(!content.standIn); // it stood in for Home
    // What a secondary of Home on this computer copies from now.
    QVERIFY(content.movedTo(home.id) && content.movedTo(home.id)->id == laptop.id);
    QVERIFY(!content.movedTo(office.id)); // on the list
    QVERIFY(!content.movedTo(made(u"Away"_s).id));

    // One that is on the list already keeps its own tokens, and its place goes.
    KnownCollector told = laptop;
    told.watcherToken.clear();
    told.uiToken.clear();
    told.collectorToken = "hrc_laptop";
    told.last = HostPort{u"192.0.2.9"_s, 47611};
    QVERIFY(content.moveTo(office.id, told, at.addDays(1)));
    QCOMPARE(namesOf(content), QStringList{u"Laptop"_s});
    QCOMPARE(content.collectors.first().watcherToken, QByteArray("hrr_new"));
    QCOMPARE(content.collectors.first().collectorToken, QByteArray("hrc_laptop"));
    QCOMPARE(content.collectors.first().last, told.last);
    QCOMPARE(content.moved.size(), 2);
    QVERIFY(content.moving.isEmpty());

    // Through each move, to the one on the list; never round a circle.
    const KnownCollector desk = made(u"Desk"_s);
    QVERIFY(content.moveTo(laptop.id, desk, at.addDays(2)));
    QVERIFY(content.movedTo(home.id) && content.movedTo(home.id)->id == desk.id);
    QVERIFY(content.movedTo(laptop.id) && content.movedTo(laptop.id)->id == desk.id);
    content.collectors.clear();
    content.moved.append({desk, home.id, at});
    QVERIFY(!content.movedTo(home.id));
}

void PairedListTest::isReadableByItsOwnerOnly()
{
    QString error;
    const PairedList list(*m_paths);
    QVERIFY(
        list.change([](PairedList::Content &content) { content.add(made(u"home"_s)); }, &error));
    QVERIFY(isPrivate(list.path()));
    QVERIFY(isPrivate(QFileInfo(list.path()).path()));
}

void PairedListTest::refusesADamagedFile_data()
{
    QTest::addColumn<QByteArray>("text");
    QTest::newRow("nothing") << QByteArray();
    QTest::newRow("no JSON") << QByteArray("{");
    QTest::newRow("a newer one") << QByteArray(R"({"version": 2, "collectors": []})");
    QTest::newRow("an entry") << QByteArray(R"({"version": 1, "collectors": [{"name": "x"}]})");
}

// Never read as "no collectors", which the next change would then write over it.
void PairedListTest::refusesADamagedFile()
{
    QFETCH(const QByteArray, text);
    QString error;
    const PairedList list(*m_paths);
    QVERIFY(
        list.change([](PairedList::Content &content) { content.add(made(u"home"_s)); }, &error));
    QFile file(list.path());
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(text);
    file.close();
    QVERIFY(!list.load(&error));
    QVERIFY2(error.contains("collectors.json"_L1), qPrintable(error));
    QVERIFY(!list.change([](PairedList::Content &content) { content.add(made(u"x"_s)); }, &error));
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), text);
}

void PairedListTest::ranksANewOne()
{
    PairedList::Content content;
    content.add(made(u"own"_s, true));
    content.add(made(u"home"_s));
    content.add(made(u"office"_s));
    QCOMPARE(namesOf(content), (QStringList{u"home"_s, u"office"_s, u"own"_s}));
    content.add(made(u"own 2"_s, true));
    QCOMPARE(content.collectors.last().name, u"own 2"_s);
}

void PairedListTest::replacesOnePairedAgain()
{
    PairedList::Content content;
    KnownCollector home = made(u"home"_s);
    home.byHand = {{u"home.example"_s, 47611}};
    content.add(home);
    content.add(made(u"office"_s));
    KnownCollector again = made(u"home"_s);
    again.name = u"new name"_s;
    again.uiToken = "hru_new";
    again.byHand = {{u"192.0.2.7"_s, 47611}};
    content.add(again);
    QCOMPARE(namesOf(content), (QStringList{u"new name"_s, u"office"_s}));
    QCOMPARE(content.collectors.first().uiToken, QByteArray("hru_new"));
    QCOMPARE(content.collectors.first().byHand.size(), 2);
}

void PairedListTest::remembersAnOwnOneThatWasTakenOff()
{
    PairedList::Content content;
    const KnownCollector own = made(u"own"_s, true);
    content.add(own);
    content.add(made(u"home"_s));
    QVERIFY(content.remove(own.id));
    QVERIFY(content.remove(made(u"home"_s).id));
    QVERIFY(!content.remove(own.id));
    QCOMPARE(content.declined, QList{own.id});
    content.add(own); // by hand
    QVERIFY(content.declined.isEmpty());
}

// Watcher and the UI both write it.
void PairedListTest::losesNoChangeOfAnother()
{
    std::array<QStringList, 4> errors;
    std::vector<std::thread> writers;
    for (int writer = 0; writer < 4; ++writer) {
        writers.emplace_back([this, writer, &failed = errors[writer]] {
            const PairedList list(*m_paths);
            for (int i = 0; i < 5; ++i) {
                QString error;
                bool done = false;
                // A change waits 5 s for the others, which is too short while the disk is stalled:
                // it says so, and is made again. Less than the 30 s after which QLockFile takes a
                // lock that was left behind, so that one still fails this.
                for (int attempt = 0; !done && attempt < 4; ++attempt) {
                    done = list.change(
                        [&](PairedList::Content &content) {
                            content.add(made(u"%1-%2"_s.arg(writer).arg(i)));
                        },
                        &error);
                    if (!done && !error.contains("in use"_L1))
                        break;
                }
                if (!done)
                    failed.append(error);
            }
        });
    }
    for (std::thread &writer : writers)
        writer.join();
    for (const QStringList &failed : errors)
        QCOMPARE(failed.join(u'\n'), QString());
    QCOMPARE(load().collectors.size(), 20);
}

void PairedListTest::readsPlaces_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<QString>("place"); // empty for none
    QTest::newRow("a name") << u" home "_s << u"home:47611"_s;
    QTest::newRow("a port") << u"home.example:1234"_s << u"home.example:1234"_s;
    QTest::newRow("an address") << u"192.0.2.7"_s << u"192.0.2.7:47611"_s;
    QTest::newRow("a link") << u"https://192.0.2.7:1234/"_s << u"192.0.2.7:1234"_s;
    QTest::newRow("IPv6") << u"2001:db8::7"_s << u"[2001:db8::7]:47611"_s;
    QTest::newRow("IPv6 and a port") << u"[2001:db8::7]:1234"_s << u"[2001:db8::7]:1234"_s;
    QTest::newRow("nothing") << u" "_s << QString();
    QTest::newRow("words") << u"my home"_s << QString();
    QTest::newRow("a path") << u"home/x"_s << QString();
    QTest::newRow("a user") << u"me@home"_s << QString();
    QTest::newRow("a wrong port") << u"home:99999"_s << QString();
    QTest::newRow("no port") << u"home:0"_s << QString();
}

void PairedListTest::readsPlaces()
{
    QFETCH(const QString, text);
    QFETCH(const QString, place);
    const auto read = HostPort::parse(text, 47611);
    QCOMPARE(read ? read->toString() : QString(), place);
    if (read)
        QCOMPARE(HostPort::parse(read->toString(), 0), read);
}

void PairedListTest::namesTheMachine()
{
    const QString system = machineName(*m_paths);
    QVERIFY(!system.isEmpty());
    QVERIFY(QDir().mkpath(m_paths->dataFolder(App::Watcher)));
    QFile file(m_paths->configFile(App::Watcher));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(R"({"heartbeat_seconds": 5})");
    file.close();
    QCOMPARE(machineName(*m_paths), system);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(R"({"machine": " work laptop "})");
    file.close();
    QCOMPARE(machineName(*m_paths), u"work laptop"_s);
}

QTEST_GUILESS_MAIN(PairedListTest)
#include "tst_pairedlist.moc"
