#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"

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
    void opensAPrivateFile();
    void opensASecret();
    void replacesAFile();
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

void PrivateFilesTest::opensAPrivateFile()
{
    const QTemporaryDir folder;
    const QString path = folder.filePath(QStringLiteral("private/log"));
    QVERIFY(ensurePrivateFolder(folder.filePath(QStringLiteral("private"))));
    QString error;
    QFile file;
    QVERIFY2(openPrivate(file, path, QIODevice::Append, &error), qPrintable(error));
    QVERIFY(isPrivate(path));
    QCOMPARE(file.write("one"), 3);
    file.close();

    // One that others can read, as after a change by hand: what it holds stays.
    QVERIFY(open(path));
    QFile again;
    QVERIFY2(openPrivate(again, path, QIODevice::Append | QIODevice::Unbuffered, &error),
             qPrintable(error));
    QVERIFY(isPrivate(path));
    QCOMPARE(again.write("two"), 3);
    QCOMPARE(again.size(), 6);
    again.close();
    QFile both;
    QVERIFY2(openPrivate(both, path, QIODevice::ReadWrite, &error), qPrintable(error));
    QCOMPARE(both.readAll(), QByteArray("onetwo"));

    QFile missing;
    QVERIFY(!openPrivate(missing, folder.filePath(QStringLiteral("missing/log")),
                         QIODevice::ReadWrite, &error));
    QVERIFY2(error.contains(QStringLiteral("missing")), qPrintable(error));
    QVERIFY(!missing.isOpen());
}

void PrivateFilesTest::opensASecret()
{
    const QTemporaryDir folder;
    const QString path = folder.filePath(QStringLiteral("private/secret"));
    QVERIFY(ensurePrivateFolder(folder.filePath(QStringLiteral("private"))));
    QString error;
    QFile missing;
    QVERIFY(!openSecret(missing, path, &error));
    QVERIFY2(error.contains(QStringLiteral("secret")), qPrintable(error));
    QVERIFY(mayHoldSecret(path, &error));
    QVERIFY2(writePrivateFile(path, "token", &error), qPrintable(error));
    QVERIFY(mayHoldSecret(path, &error));
    QFile file;
    QVERIFY2(openSecret(file, path, &error), qPrintable(error));
    QCOMPARE(file.readAll(), QByteArray("token"));
    file.close();

    QVERIFY(open(path));
    if (isPrivate(path))
        QSKIP("This test cannot open a file here");
    QFile opened;
    QVERIFY(!openSecret(opened, path, &error));
    QVERIFY2(error.contains(QStringLiteral("other users can open it")), qPrintable(error));
    QVERIFY(!opened.isOpen());
}

void PrivateFilesTest::replacesAFile()
{
    const QTemporaryDir folder;
    const QString path = folder.filePath(QStringLiteral("private/file"));
    QVERIFY(ensurePrivateFolder(folder.filePath(QStringLiteral("private"))));
    QString error;
    for (const QByteArray &data : {QByteArray("one"), QByteArray(), QByteArray("another")}) {
        QVERIFY2(writePrivateFile(path, data, &error), qPrintable(error));
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), data);
        QVERIFY(isPrivate(path));
    }
    // Nothing of its own is left beside it, also when it fails.
    QVERIFY(QDir().mkdir(folder.filePath(QStringLiteral("private/folder"))));
    QVERIFY(!writePrivateFile(folder.filePath(QStringLiteral("private/folder")), "x", &error));
    QVERIFY2(error.contains(QStringLiteral("folder: ")), qPrintable(error));
    const QDir made(folder.filePath(QStringLiteral("private")));
    QCOMPARE(made.entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot),
             QStringList({QStringLiteral("file"), QStringLiteral("folder")}));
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
