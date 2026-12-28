// The sounds that can be chosen for notifications on this system.
#include "platform/notify/SystemSounds.h"

#include <QSet>
#include <QTest>

using namespace highraven;

class SystemSoundsTest : public QObject
{
    Q_OBJECT

private slots:
    void namesAreTheirOwn();
    void anUnknownOneIsTheUsualOne();
};

void SystemSoundsTest::namesAreTheirOwn()
{
    QVERIFY(!systemSounds().isEmpty());
    QSet<QString> names{QString(), kDefaultSound};
    for (const SystemSound &sound : systemSounds()) {
        QVERIFY2(!names.contains(sound.name), qPrintable(sound.name));
        QVERIFY(!sound.text.isEmpty());
        names.insert(sound.name);
    }
}

void SystemSoundsTest::anUnknownOneIsTheUsualOne()
{
    QCOMPARE(knownSound(QStringLiteral("of another system")), kDefaultSound);
    QCOMPARE(knownSound(kDefaultSound), kDefaultSound);
    QCOMPARE(knownSound(QString()), QString()); // none
    const QString first = systemSounds().first().name;
    QCOMPARE(knownSound(first), first);
}

QTEST_GUILESS_MAIN(SystemSoundsTest)
#include "tst_systemsounds.moc"
