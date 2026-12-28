#include "web/DownloadMark.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#ifdef Q_OS_MACOS
#include <sys/xattr.h>
#endif

using namespace highraven;
using namespace Qt::StringLiterals;

class DownloadMarkTest : public QObject
{
    Q_OBJECT

private slots:
    void marksAFile()
    {
        const QTemporaryDir folder;
        const QString path = folder.filePath(u"a tool é.command"_s);
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("echo hi");
        file.close();

        QVERIFY(markAsDownload(path));
#ifdef Q_OS_MACOS
        QByteArray mark(200, '\0');
        const ssize_t size = getxattr(QFile::encodeName(path).constData(), "com.apple.quarantine",
                                      mark.data(), size_t(mark.size()), 0, 0);
        QVERIFY(size > 0);
#elif defined(Q_OS_WIN)
        QFile mark(path + u":Zone.Identifier"_s);
        QVERIFY(mark.open(QIODevice::ReadOnly));
        QVERIFY(mark.readAll().contains("ZoneId=3"));
#endif
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), "echo hi");
    }

#ifndef Q_OS_LINUX
    void saysWhenItCannot()
    {
        const QTemporaryDir folder;
        QVERIFY(!markAsDownload(folder.filePath(u"none/file"_s)));
    }
#endif
};

QTEST_GUILESS_MAIN(DownloadMarkTest)
#include "tst_downloadmark.moc"
