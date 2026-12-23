#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"
#include "secure/PrivateStore.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <sys/stat.h>
#include <unistd.h>

using namespace highraven;
using namespace Qt::StringLiterals;

// What only these systems let a test do: links, modes and the mask of a new file.
class FileLinksTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup() { ::umask(m_mask); }
    void followsALinkOfTheUser_data();
    void followsALinkOfTheUser();
    void followsAFolderThatIsALink();
    void writesThroughALink();
    void refusesALinkForASecret();
    void refusesALinkOfAnotherUser();
    void refusesAFileInPlaceOfAFolder();
    void doesNotWaitForAPipe();

private:
    QString at(QLatin1StringView name) const { return m_folder->filePath(name); }

    std::unique_ptr<QTemporaryDir> m_folder;
    mode_t m_mask = 0;
};

namespace
{

mode_t modeOf(const QString &path)
{
    struct stat info = {};
    return ::lstat(QFile::encodeName(path).constData(), &info) == 0 ? info.st_mode & 07777 : 0;
}

QByteArray read(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// With all that the mask of a new file leaves, which is everything here.
bool write(const QString &path, const QByteArray &data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

bool link(const QString &target, const QString &path)
{
    return ::symlink(QFile::encodeName(target).constData(), QFile::encodeName(path).constData()) ==
           0;
}

} // namespace

void FileLinksTest::init()
{
    m_folder = std::make_unique<QTemporaryDir>();
    m_mask = ::umask(0);
}

void FileLinksTest::followsALinkOfTheUser_data()
{
    QTest::addColumn<QString>("target");
    QTest::newRow("absolute") << QString();
    QTest::newRow("relative") << u"../elsewhere/file"_s;
    QTest::newRow("to another link") << u"../elsewhere/link"_s;
}

void FileLinksTest::followsALinkOfTheUser()
{
    QFETCH(QString, target);
    // The folder of the link is a link too, so ".." is not where its path says.
    for (const auto name : {"disk"_L1, "disk/elsewhere"_L1, "disk/data"_L1})
        QVERIFY(QDir().mkdir(at(name)));
    const QString file = at("disk/elsewhere/file"_L1);
    QVERIFY(write(file, "text"));
    QVERIFY(link(u"file"_s, at("disk/elsewhere/link"_L1)));
    QVERIFY(link(at("disk/data"_L1), at("data"_L1)));
    const QString path = at("data/file"_L1);
    QVERIFY(link(target.isEmpty() ? file : target, path));
    QCOMPARE(modeOf(file), mode_t(0666));

    QString error;
    QVERIFY2(makePrivate(path, &error), qPrintable(error));
    QCOMPARE(modeOf(file), mode_t(0600));
    QVERIFY(::chmod(QFile::encodeName(file).constData(), 0644) == 0);
    QFile opened;
    QVERIFY2(openPrivate(opened, path, QIODevice::ReadWrite, &error), qPrintable(error));
    QCOMPARE(opened.readAll(), QByteArray("text"));
    QCOMPARE(modeOf(file), mode_t(0600));
    QVERIFY(QFileInfo(path).isSymLink());
}

void FileLinksTest::followsAFolderThatIsALink()
{
    QVERIFY(QDir().mkdir(at("disk"_L1)));
    QVERIFY(link(at("disk"_L1), at("data"_L1)));
    QString error;
    QVERIFY2(ensurePrivateFolder(at("data"_L1), &error), qPrintable(error));
    QCOMPARE(modeOf(at("disk"_L1)), mode_t(0700));
    QVERIFY(QFileInfo(at("data"_L1)).isSymLink());
    QVERIFY2(ensurePrivateFolder(at("data/one/two"_L1), &error), qPrintable(error));
    QCOMPARE(modeOf(at("disk/one"_L1)), mode_t(0700));
    QVERIFY2(writePrivate(at("data/secret"_L1), "token", &error), qPrintable(error));
    QCOMPARE(readPrivate(at("data/secret"_L1), &error), QByteArray("token"));
}

// Such as a configuration that is kept in a repository.
void FileLinksTest::writesThroughALink()
{
    QVERIFY(QDir().mkdir(at("dotfiles"_L1)));
    const QString file = at("dotfiles/config.json"_L1);
    const QString path = at("config.json"_L1);
    QVERIFY(link(u"dotfiles/config.json"_s, path));
    QString error;
    for (const QByteArray &data : {QByteArray("made"), QByteArray("replaced")}) {
        QVERIFY2(writePrivateFile(path, data, &error), qPrintable(error));
        QCOMPARE(read(file), data);
        QCOMPARE(modeOf(file), mode_t(0600));
        QVERIFY(QFileInfo(path).isSymLink());
    }
    QCOMPARE(QDir(at("dotfiles"_L1)).entryList(QDir::Files | QDir::Hidden).size(), 1);

    QVERIFY(link(u"circle"_s, at("circle"_L1)));
    QVERIFY(!writePrivateFile(at("circle"_L1), "x", &error));
    QVERIFY2(error.contains("circle"_L1), qPrintable(error));
}

void FileLinksTest::refusesALinkForASecret()
{
    QVERIFY(ensurePrivateFolder(at("own"_L1)));
    const QString file = at("elsewhere"_L1);
    const QString path = at("own/identity.pem"_L1);
    QString error;
    QVERIFY2(writePrivateFile(file, "key", &error), qPrintable(error));
    QVERIFY(link(file, path));
    QVERIFY(!readPrivate(path, &error));
    QVERIFY2(error.contains("it is a link"_L1), qPrintable(error));
    error.clear();
    QVERIFY(!writePrivate(path, "new", &error));
    QVERIFY2(error.contains("it is a link"_L1), qPrintable(error));
    QCOMPARE(read(file), QByteArray("key"));

    // One that leads nowhere is no reason to make another key.
    QVERIFY(QFile::remove(file));
    QVERIFY(!readPrivate(path, &error));
    QVERIFY2(error.contains("it is a link"_L1), qPrintable(error));
    QVERIFY(!writePrivate(path, "new", &error));
    QVERIFY(!QFile::exists(file));
}

void FileLinksTest::refusesALinkOfAnotherUser()
{
    if (::geteuid() != 0)
        QSKIP("only root can make a link for another user");
    QVERIFY(QDir().mkdir(at("ours"_L1)));
    QVERIFY(write(at("ours/file"_L1), "text"));
    QVERIFY(::chmod(QFile::encodeName(at("ours"_L1)).constData(), 0755) == 0);
    for (const auto name : {"ours"_L1, "ours/file"_L1}) {
        const QString path = at("planted"_L1);
        QVERIFY(link(at(name), path));
        QVERIFY(::lchown(QFile::encodeName(path).constData(), 12345, 12345) == 0);
        const mode_t before = modeOf(at(name));
        QString error;
        QFile file;
        QVERIFY(!ensurePrivateFolder(path, &error));
        QVERIFY2(error.contains("another user"_L1), qPrintable(error));
        QVERIFY(!makePrivate(path, &error));
        QVERIFY(!openPrivate(file, path, QIODevice::ReadWrite, &error));
        QVERIFY(!writePrivateFile(path, "x", &error));
        QCOMPARE(modeOf(at(name)), before);
        QVERIFY(QFile::remove(path));
    }
}

void FileLinksTest::refusesAFileInPlaceOfAFolder()
{
    const QString path = at("file"_L1);
    QVERIFY(write(path, "text"));
    QString error;
    QVERIFY(!ensurePrivateFolder(path, &error));
    QVERIFY2(error.contains("file: "_L1), qPrintable(error));
    QCOMPARE(modeOf(path), mode_t(0666));
}

void FileLinksTest::doesNotWaitForAPipe()
{
    const QString path = at("pipe"_L1);
    QVERIFY(::mkfifo(QFile::encodeName(path).constData(), 0600) == 0);
    QString error;
    QVERIFY(!readPrivate(path, &error));
    QVERIFY2(!error.isEmpty(), qPrintable(error));
}

QTEST_GUILESS_MAIN(FileLinksTest)
#include "tst_filelinks_posix.moc"
