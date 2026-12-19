#include "secure/CollectorIdentity.h"

#include "platform/core/PrivateFiles.h"
#include "secure/Der.h"
#include "secure/KeyStores.h"
#include "secure/RsaKey.h"
#include "secure/SecureRandom.h"
#include "secure/TestTls.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;
using WhenMissing = CollectorIdentity::WhenMissing;

class CollectorIdentityTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void randomBytesDiffer();
    void writesAFingerprintOneWay();
    void makesOneAtTheFirstStart();
    void keepsIt();
    void refusesAMissingOneWhenAsked();
    void refusesADamagedOne_data();
    void refusesADamagedOne();
    void refusesHalvesOfTwo();
    void refusesAFileOthersCanOpen();
    void saysWhyItCannotBeWritten();
    void leavesNothingInTheKeyStores();

private:
    // Puts the identity made at the start into a folder of its own.
    QString copyTo(const QTemporaryDir &folder, const QByteArray &content) const;

    QTemporaryDir m_folder;
    QByteArray m_pem;
    Fingerprint m_fingerprint;
};

namespace
{

QByteArray read(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

void letOthersRead(const QString &path)
{
    // Qt does not touch access lists, so on Windows the system's own tool does it.
    const QString tool = QStandardPaths::findExecutable(QStringLiteral("icacls"));
    if (tool.isEmpty())
        QFile::setPermissions(path, QFile::permissions(path) | QFile::ReadOther);
    else
        QProcess::execute(tool, {QDir::toNativeSeparators(path), QStringLiteral("/grant"),
                                 QStringLiteral("*S-1-1-0:R"), QStringLiteral("/q")});
}

} // namespace

void CollectorIdentityTest::initTestCase()
{
    QString error;
    const auto identity = CollectorIdentity::open(m_folder.path(), WhenMissing::Create, &error);
    QVERIFY2(identity, qPrintable(error));
    m_fingerprint = identity->fingerprint();
    m_pem = read(CollectorIdentity::fileIn(m_folder.path()));
}

QString CollectorIdentityTest::copyTo(const QTemporaryDir &folder, const QByteArray &content) const
{
    const QString path = folder.filePath(QStringLiteral("collector"));
    ensurePrivateFolder(path);
    QFile file(CollectorIdentity::fileIn(path));
    if (file.open(QIODevice::WriteOnly))
        file.write(content);
    file.close();
    makePrivate(file.fileName());
    return path;
}

void CollectorIdentityTest::randomBytesDiffer()
{
    for (const qsizetype count : {1, 32, 256, 257, 1000})
        QCOMPARE(secureRandom(count).size(), count);
    QVERIFY(secureRandom(32) != secureRandom(32));
    // The last part of a long one is filled as well.
    QVERIFY(secureRandom(600).last(64) != QByteArray(64, '\0'));
}

void CollectorIdentityTest::writesAFingerprintOneWay()
{
    const Fingerprint fingerprint = Fingerprint::ofPublicKey("a key");
    const QString text = fingerprint.toString();
    QCOMPARE(text,
             QStringLiteral("8fa3aab2faa9b79e0a0398da5b5abd0780142442a5be80b9a64608d718cb1fcd"));
    QCOMPARE(Fingerprint::fromString(text), fingerprint);
    QVERIFY(!Fingerprint::fromString(text.toUpper()));
    QVERIFY(!Fingerprint::fromString(text.chopped(1)));
    QVERIFY(!Fingerprint::fromString(text + QLatin1Char('0')));
    QVERIFY(!Fingerprint::fromString(QLatin1Char(' ') + text.chopped(1)));
    QVERIFY(!Fingerprint::fromString(QString()));
    QVERIFY(Fingerprint::of(QSslCertificate()).isNull());
    QVERIFY(fingerprint != Fingerprint());
}

void CollectorIdentityTest::makesOneAtTheFirstStart()
{
    const QString file = CollectorIdentity::fileIn(m_folder.path());
    QVERIFY(isPrivate(file));
    QCOMPARE(QDir(m_folder.path()).entryList(QDir::Files | QDir::Hidden),
             QStringList{QStringLiteral("identity.pem")}); // nothing left from writing it

    const QSslCertificate certificate(m_pem, QSsl::Pem);
    QVERIFY(!certificate.isNull());
    QVERIFY(certificate.isSelfSigned());
    QCOMPARE(
        certificate.subjectInfo(QSslCertificate::CommonName),
        QStringList{QStringLiteral("High Raven collector ") + m_fingerprint.toString().first(16)});
    QCOMPARE(certificate.effectiveDate().date(), QDate(2020, 1, 1));
    QCOMPARE(certificate.expiryDate().date(), QDate(2099, 12, 31));
    QCOMPARE(certificate.publicKey().algorithm(), QSsl::Rsa);
    QCOMPARE(certificate.publicKey().length(), 3072);
    // What another program works out from the certificate alone.
    QCOMPARE(Fingerprint::of(certificate), m_fingerprint);

    const QTemporaryDir other;
    QString error;
    const auto second = CollectorIdentity::open(other.path(), WhenMissing::Create, &error);
    QVERIFY2(second, qPrintable(error));
    QVERIFY(second->fingerprint() != m_fingerprint);
    QVERIFY(second->certificate().serialNumber() != certificate.serialNumber());
}

void CollectorIdentityTest::keepsIt()
{
    QString error;
    for (const WhenMissing whenMissing : {WhenMissing::Create, WhenMissing::Refuse}) {
        const auto identity = CollectorIdentity::open(m_folder.path(), whenMissing, &error);
        QVERIFY2(identity, qPrintable(error));
        QCOMPARE(identity->fingerprint(), m_fingerprint);
    }
    QCOMPARE(read(CollectorIdentity::fileIn(m_folder.path())), m_pem);
}

void CollectorIdentityTest::refusesAMissingOneWhenAsked()
{
    const QTemporaryDir folder;
    QString error;
    QVERIFY(!CollectorIdentity::open(folder.path(), WhenMissing::Refuse, &error));
    QVERIFY2(error.contains(QStringLiteral("identity.pem is missing")), qPrintable(error));
    QVERIFY(QDir(folder.path()).isEmpty());
}

void CollectorIdentityTest::refusesADamagedOne_data()
{
    QTest::addColumn<QByteArray>("content");
    QTest::addColumn<QString>("reason");

    const QByteArray keyLine = "-----BEGIN RSA PRIVATE KEY-----";
    const qsizetype keyAt = m_pem.indexOf(keyLine);
    const QByteArray certificate = m_pem.first(keyAt);
    const QByteArray key = m_pem.sliced(keyAt);
    // Another letter in the middle of a block: still base64, but another value.
    const auto changed = [](QByteArray text, qsizetype at) {
        while (text.at(at) == '\n')
            ++at;
        text[at] = text.at(at) == 'A' ? 'B' : 'A';
        return text;
    };
    const QString noKey = QStringLiteral("its key is missing or damaged");
    const QString noCertificate = QStringLiteral("its certificate is missing or damaged");
    const QString notTogether = QStringLiteral("do not belong together");

    QTest::newRow("empty") << QByteArray() << noKey;
    QTest::newRow("other text") << QByteArray("hello\n") << noKey;
    QTest::newRow("no key") << certificate << noKey;
    QTest::newRow("no certificate") << key << noCertificate;
    QTest::newRow("cut") << m_pem.first(m_pem.size() - 200) << noKey;
    QTest::newRow("key twice") << m_pem + key << noKey;
    QTest::newRow("not base64") << m_pem.replace(keyAt + 100, 1, "!") << noKey;
    m_pem = certificate + key; // replace() changes it
    QTest::newRow("changed modulus") << certificate + changed(key, 200) << notTogether;
    QTest::newRow("changed prime") << certificate + changed(key, key.size() * 6 / 10) << QString();
    QTest::newRow("changed certificate key")
        << changed(certificate, certificate.size() / 2) << noKey;
    QTest::newRow("changed signature")
        << changed(certificate, certificate.size() - 200) + key << notTogether;
    QTest::newRow("changed name") << changed(certificate, 150) + key << QString();
}

void CollectorIdentityTest::refusesADamagedOne()
{
    QFETCH(QByteArray, content);
    QFETCH(QString, reason);
    const QTemporaryDir folder;
    const QString path = copyTo(folder, content);
    QString error;
    QVERIFY(!CollectorIdentity::open(path, WhenMissing::Create, &error));
    QVERIFY2(error.contains(QStringLiteral("identity.pem: ")) && error.contains(reason),
             qPrintable(error));
    QCOMPARE(read(CollectorIdentity::fileIn(path)), content); // left as it was
}

void CollectorIdentityTest::refusesHalvesOfTwo()
{
    const QTemporaryDir other;
    QString error;
    QVERIFY(CollectorIdentity::open(other.path(), WhenMissing::Create, &error));
    const QByteArray second = read(CollectorIdentity::fileIn(other.path()));
    const qsizetype keyAt = second.indexOf("-----BEGIN RSA PRIVATE KEY-----");
    const QTemporaryDir folder;
    const QString path =
        copyTo(folder, m_pem.first(m_pem.indexOf("-----BEGIN RSA PRIVATE KEY-----")) +
                           second.sliced(keyAt));
    QVERIFY(!CollectorIdentity::open(path, WhenMissing::Create, &error));
    QVERIFY2(error.contains(QStringLiteral("do not belong together")), qPrintable(error));
}

void CollectorIdentityTest::refusesAFileOthersCanOpen()
{
    const QTemporaryDir folder;
    const QString path = copyTo(folder, m_pem);
    const QString file = CollectorIdentity::fileIn(path);
    letOthersRead(file);
    QVERIFY(!isPrivate(file));
    QString error;
    QVERIFY(!CollectorIdentity::open(path, WhenMissing::Create, &error));
    QVERIFY2(error.contains(QStringLiteral("other users can open it")), qPrintable(error));
}

void CollectorIdentityTest::saysWhyItCannotBeWritten()
{
    const QTemporaryDir folder;
    QFile file(folder.filePath(QStringLiteral("file")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    QString error;
    QVERIFY(!CollectorIdentity::open(file.fileName(), WhenMissing::Create, &error));
    QVERIFY(!error.isEmpty());
}

void CollectorIdentityTest::leavesNothingInTheKeyStores()
{
    QString error;
    const auto identity = CollectorIdentity::open(m_folder.path(), WhenMissing::Refuse, &error);
    QVERIFY2(identity, qPrintable(error));
    QCOMPARE(placesInKeyStores(*identity), QStringList());
}

HIGHRAVEN_TLS_TEST_MAIN(CollectorIdentityTest)
#include "tst_collectoridentity.moc"
