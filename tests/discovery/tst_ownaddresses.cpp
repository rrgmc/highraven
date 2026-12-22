#include "discovery/OwnAddresses.h"
#include "secure/PairingLink.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>

using namespace highraven;
using namespace Qt::StringLiterals;

// Which addresses go into the code that a phone or tablet scans, with made-up networks.
class OwnAddressesTest : public QObject
{
    Q_OBJECT

private slots:
    void choosesForOthers_data();
    void choosesForOthers();
    void leavesTheZoneOut();
    void knowsInnerNetworks_data();
    void knowsInnerNetworks();
    void knowsAContainer();
    void looksAtThisComputer();
};

namespace
{

OwnAddress at(const char *address)
{
    return {QHostAddress(QString::fromLatin1(address))};
}

OwnAddress preferred(const char *address)
{
    return {QHostAddress(QString::fromLatin1(address)), true};
}

OwnAddress inner(const char *address)
{
    return {QHostAddress(QString::fromLatin1(address)), false, true};
}

} // namespace

void OwnAddressesTest::choosesForOthers_data()
{
    QTest::addColumn<QString>("listen");
    QTest::addColumn<QList<OwnAddress>>("own");
    QTest::addColumn<QStringList>("expected");
    const auto row = [](const char *name, const char *listen, const QList<OwnAddress> &own,
                        const QStringList &expected) {
        QTest::newRow(name) << QString::fromLatin1(listen) << own << expected;
    };
    row("one", "", {preferred("10.0.0.8")}, {u"10.0.0.8"_s});
    row("the preferred one first", "", {at("10.0.0.8"), preferred("172.20.1.5")},
        {u"172.20.1.5"_s, u"10.0.0.8"_s});
    row("private, then Tailscale, then public", "",
        {at("203.0.113.5"), at("100.64.0.3"), at("10.0.0.8")},
        {u"10.0.0.8"_s, u"100.64.0.3"_s, u"203.0.113.5"_s});
    row("a server with a public address", "", {preferred("203.0.113.5")}, {u"203.0.113.5"_s});
    row("nothing that stays here", "",
        {at("127.0.0.1"), at("169.254.7.7"), at("192.0.0.2"), at("::1"), at("fe80::1")}, {});
    row("no virtual machines", "", {inner("172.20.1.1"), at("10.0.0.8"), inner("10.9.0.1")},
        {u"10.0.0.8"_s});
    row("the real network behind a virtual switch", "",
        {{QHostAddress(u"10.0.0.8"_s), true, true}, inner("172.20.1.1")}, {u"10.0.0.8"_s});
    row("at most four", "",
        {at("10.0.0.1"), at("10.0.1.1"), at("10.0.2.1"), at("10.0.3.1"), preferred("10.0.4.1")},
        {u"10.0.4.1"_s, u"10.0.0.1"_s, u"10.0.1.1"_s, u"10.0.2.1"_s});
    row("each once", "", {at("10.0.0.8"), at("10.0.0.8")}, {u"10.0.0.8"_s});
    row("no IPv6 beside IPv4", "", {preferred("2001:db8::8"), at("10.0.0.8")}, {u"10.0.0.8"_s});
    row("IPv6 alone", "", {at("fd00::8"), preferred("2001:db8::8"), at("fe80::8")},
        {u"2001:db8::8"_s, u"fd00::8"_s});
    row("none", "", {}, {});
    row("listens on every address", "0.0.0.0", {at("10.0.0.8")}, {u"10.0.0.8"_s});
    row("listens on every address, IPv6", "::", {at("10.0.0.8")}, {u"10.0.0.8"_s});
    row("listens on one", "10.0.1.8", {preferred("10.0.0.8"), at("10.0.1.8")}, {u"10.0.1.8"_s});
    row("listens on one of virtual machines", "172.20.1.1",
        {preferred("10.0.0.8"), inner("172.20.1.1")}, {u"172.20.1.1"_s});
    row("listens on one of IPv6", "2001:db8::8", {preferred("10.0.0.8")}, {u"2001:db8::8"_s});
    row("listens here only", "127.0.0.1", {preferred("10.0.0.8")}, {});
}

void OwnAddressesTest::choosesForOthers()
{
    QFETCH(QString, listen);
    QFETCH(QList<OwnAddress>, own);
    QFETCH(QStringList, expected);
    QStringList chosen;
    const QList<QHostAddress> addresses = addressesForOthers(listen, own);
    for (const QHostAddress &one : addresses)
        chosen.append(one.toString());
    QCOMPARE(chosen, expected);
}

void OwnAddressesTest::leavesTheZoneOut()
{
    OwnAddress zoned = at("fd00::8");
    zoned.address.setScopeId(u"eth0"_s);
    QCOMPARE(addressesForOthers({}, {zoned}), QList{QHostAddress(u"fd00::8"_s)});
}

void OwnAddressesTest::knowsInnerNetworks_data()
{
    QTest::addColumn<bool>("isInner");
    for (const char *name :
         {"docker0", "br-0123456789ab", "veth12ab", "virbr0", "vmnet8", "vboxnet0", "bridge100",
          "vmenet0", "podman0", "vEthernet (WSL (Hyper-V firewall))", "vEthernet (Default Switch)",
          "VirtualBox Host-Only Network", "VMware Network Adapter VMnet8"})
        QTest::newRow(name) << true;
    for (const char *name : {"eth0", "enp3s0", "wlan0", "en0", "br0", "bridge0", "Ethernet",
                             "Wi-Fi", "tailscale0", "Tailscale", "utun4", "wg0", ""})
        QTest::newRow(*name ? name : "nothing") << false;
}

void OwnAddressesTest::knowsInnerNetworks()
{
    QFETCH(bool, isInner);
    const QString name = QString::fromLatin1(QTest::currentDataTag());
    QCOMPARE(isInnerNetwork(name == "nothing"_L1 ? QString() : name), isInner);
}

void OwnAddressesTest::knowsAContainer()
{
    const QTemporaryDir folder;
    const QDir root(folder.path());
    const auto isIn = [&root] { return isInAContainersNetwork(root.path()); };
    const auto touch = [&root](const QString &name) {
        QFile file(root.filePath(name));
        return file.open(QIODevice::WriteOnly);
    };
    QVERIFY(root.mkpath(u"sys/class/net/lo"_s));
    QVERIFY(root.mkpath(u"sys/class/net/eth0"_s));
    QVERIFY(!isIn()); // a computer
    QVERIFY(touch(u".dockerenv"_s));
    QVERIFY(isIn());
    // With --network host it sees the computer's card.
    QVERIFY(root.mkpath(u"sys/class/net/enp3s0/device"_s));
    QVERIFY(!isIn());
    QVERIFY(QDir(root.filePath(u"sys/class/net/enp3s0"_s)).removeRecursively());
    QVERIFY(QFile::remove(root.filePath(u".dockerenv"_s)));
    QVERIFY(root.mkpath(u"run"_s));
    QVERIFY(touch(u"run/.containerenv"_s)); // Podman
    QVERIFY(isIn());
}

// Whatever it has, all of it can go into a link.
void OwnAddressesTest::looksAtThisComputer()
{
    const QList<OwnAddress> own = ownAddresses();
    const QList<QHostAddress> chosen = addressesForOthers({}, own);
    QVERIFY(chosen.size() <= 4);
    for (const QHostAddress &one : chosen)
        QVERIFY(leadsToAnother(one));
    // At most one of each kind.
    QVERIFY(std::ranges::count_if(own, &OwnAddress::isPreferred) <= 2);
}

QTEST_GUILESS_MAIN(OwnAddressesTest)
#include "tst_ownaddresses.moc"
