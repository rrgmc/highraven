#include "platform/core/LogFile.h"

#include "platform/core/PrivateFiles.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;

class LogFileTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup() { stopLoggingToFile(); }
    void isPrivateFromTheStart();
    void closesAnOlderOne();
    void beginsAgain();

private:
    QString file() const { return m_folder->filePath(QStringLiteral("own/test.log")); }

    std::unique_ptr<QTemporaryDir> m_folder;
};

namespace
{

QByteArray read(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

void LogFileTest::init()
{
    m_folder = std::make_unique<QTemporaryDir>();
    QVERIFY(ensurePrivateFolder(m_folder->filePath(QStringLiteral("own"))));
}

void LogFileTest::isPrivateFromTheStart()
{
    QVERIFY(logToFile(file()));
    QVERIFY(isPrivate(file()));
    qInfo("a line");
    QVERIFY(read(file()).endsWith(" info: a line\n"));
    QVERIFY(!logToFile(file())); // one at a time
}

void LogFileTest::closesAnOlderOne()
{
    QFile old(file());
    QVERIFY(old.open(QIODevice::WriteOnly));
    old.write("before\n");
    old.close();
    QVERIFY(QFile::setPermissions(file(), QFile::permissions(file()) | QFile::ReadGroup |
                                              QFile::ReadOther));
    QVERIFY(logToFile(file()));
    QVERIFY(isPrivate(file()));
    qInfo("after");
    QVERIFY(read(file()).startsWith("before\n"));
    QVERIFY(read(file()).endsWith(" info: after\n"));
}

void LogFileTest::beginsAgain()
{
    QFile old(file());
    QVERIFY(old.open(QIODevice::WriteOnly));
    old.write(QByteArray(1024 * 1024 + 1, 'x'));
    old.close();
    QVERIFY(logToFile(file()));
    qInfo("in the next one");
    QVERIFY(isPrivate(file()));
    QVERIFY(read(file()).endsWith(" info: in the next one\n"));
    QVERIFY(QFile(file()).size() < 100);
    const QString kept = file() + QStringLiteral(".1");
    QCOMPARE(QFile(kept).size(), 1024 * 1024 + 1);
    QVERIFY(isPrivate(kept));
}

QTEST_GUILESS_MAIN(LogFileTest)
#include "tst_logfile.moc"
