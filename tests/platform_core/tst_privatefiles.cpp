#include "platform/core/PrivateFiles.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;

class PrivateFilesTest : public QObject
{
    Q_OBJECT

private slots:
    void makesAPrivateFolder();
    void makesTheFoldersAboveItPrivate();
    void closesAnOpenOne();
    void protectsAFile();
    void saysWhatFailed();
};

namespace
{

bool writeFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write("text") == 4;
}

// Lets everyone read it, the way each system does it.
bool open(const QString &path)
{
    return QFile::setPermissions(path, QFile::permissions(path) | QFile::ReadOther |
                                           QFile::ReadGroup | QFile::ExeOther);
}

} // namespace

void PrivateFilesTest::makesAPrivateFolder()
{
    const QTemporaryDir folder;
    const QString path = folder.filePath(QStringLiteral("one/two"));
    QString error;
    QVERIFY2(ensurePrivateFolder(path, &error), qPrintable(error));
    QVERIFY(QDir(path).exists());
    QVERIFY(isPrivate(path));
    QVERIFY(writeFile(path + QStringLiteral("/file")));
    QVERIFY(QFile::exists(path + QStringLiteral("/file")));
    QVERIFY2(ensurePrivateFolder(path, &error), qPrintable(error)); // again, with a file in it
}

void PrivateFilesTest::makesTheFoldersAboveItPrivate()
{
    const QTemporaryDir folder;
    QVERIFY(open(folder.path()));
    const auto before = QFile::permissions(folder.path());
    QVERIFY(ensurePrivateFolder(folder.filePath(QStringLiteral("root/app/more"))));
    for (const char *path : {"root", "root/app", "root/app/more"})
        QVERIFY2(isPrivate(folder.filePath(QLatin1String(path))), path);
    QVERIFY(!isPrivate(folder.path())); // it was there
    QCOMPARE(QFile::permissions(folder.path()), before);
}

void PrivateFilesTest::closesAnOpenOne()
{
    const QTemporaryDir folder;
    const QString path = folder.filePath(QStringLiteral("open"));
    QVERIFY(QDir().mkpath(path));
    QVERIFY(open(path));
    if (isPrivate(path))
        QSKIP("This test cannot open a folder here");
    QVERIFY(ensurePrivateFolder(path));
    QVERIFY(isPrivate(path));
}

void PrivateFilesTest::protectsAFile()
{
    const QTemporaryDir folder;
    const QString path = folder.filePath(QStringLiteral("token"));
    QVERIFY(writeFile(path));
    QString error;
    QVERIFY2(makePrivate(path, &error), qPrintable(error));
    QVERIFY(isPrivate(path));
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), QByteArray("text"));
}

void PrivateFilesTest::saysWhatFailed()
{
    const QTemporaryDir folder;
    const QString file = folder.filePath(QStringLiteral("file"));
    QVERIFY(writeFile(file));
    QString error;
    QVERIFY(!ensurePrivateFolder(file + QStringLiteral("/below"), &error));
    QVERIFY2(error.contains(QStringLiteral("below")), qPrintable(error));
    error.clear();
    QVERIFY(!makePrivate(folder.filePath(QStringLiteral("missing")), &error));
    QVERIFY2(error.contains(QStringLiteral("missing")), qPrintable(error));
    QVERIFY(!isPrivate(folder.filePath(QStringLiteral("missing"))));
}

QTEST_GUILESS_MAIN(PrivateFilesTest)
#include "tst_privatefiles.moc"
