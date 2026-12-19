#include "secure/PrivateStore.h"

#include <QElapsedTimer>
#include <QTemporaryDir>
#include <QTest>

#include <thread>

#include <windows.h>

using namespace highraven;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

class PrivateStoreTest : public QObject
{
    Q_OBJECT

private slots:
    void waitsForAnotherProgram();
    void doesNotWaitForOneThatIsMissing();
};

// Opens it as a program does that shares it with nobody.
static HANDLE holdAlone(const QString &path)
{
    return CreateFileW(reinterpret_cast<const wchar_t *>(path.utf16()), GENERIC_READ, 0, nullptr,
                       OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
}

void PrivateStoreTest::waitsForAnotherProgram()
{
    const QTemporaryDir folder;
    const QString path = folder.filePath(u"private/secret"_s);
    QString error;
    QVERIFY2(writePrivate(path, "content", &error), qPrintable(error));
    const HANDLE held = holdAlone(path);
    QVERIFY(held != INVALID_HANDLE_VALUE);
    std::thread other([held] {
        std::this_thread::sleep_for(50ms);
        CloseHandle(held);
    });
    const auto data = readPrivate(path, &error);
    other.join();
    QVERIFY2(data, qPrintable(error));
    QCOMPARE(*data, QByteArray("content"));

    // Not for ever.
    const HANDLE kept = holdAlone(path);
    QVERIFY(kept != INVALID_HANDLE_VALUE);
    QVERIFY(!readPrivate(path, &error));
    QVERIFY(!error.isEmpty());
    CloseHandle(kept);
}

void PrivateStoreTest::doesNotWaitForOneThatIsMissing()
{
    const QTemporaryDir folder;
    QString error;
    QElapsedTimer timer;
    timer.start();
    QVERIFY(!readPrivate(folder.filePath(u"none"_s), &error));
    QVERIFY(timer.elapsed() < 100);
}

QTEST_GUILESS_MAIN(PrivateStoreTest)
#include "tst_privatestore_windows.moc"
