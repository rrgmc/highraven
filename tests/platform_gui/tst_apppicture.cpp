#include "platform/gui/AppPicture.h"

#include <QFile>
#include <QHash>
#include <QImageReader>
#include <QTest>
#include <QtEndian>

#include <algorithm>

using namespace highraven;

class AppPictureTest : public QObject
{
    Q_OBJECT

private slots:
    void theFileIsTheDrawing_data();
    void theFileIsTheDrawing();
    void macReadsTheSmallSizes_data() { theFileIsTheDrawing_data(); }
    void macReadsTheSmallSizes();
    void macLeavesRoom();
};

void AppPictureTest::theFileIsTheDrawing_data()
{
    QTest::addColumn<App>("app");
    QTest::newRow("highraven") << App::Ui;
    QTest::newRow("highraven-reporter-tray") << App::Reporter;
    QTest::newRow("highraven-collector-tray") << App::Collector;
}

// Says when the drawing changed and the target `highraven_icons` was not run. Not to the last
// bit, as compilers round differently.
void AppPictureTest::theFileIsTheDrawing()
{
    QFETCH(App, app);
    QImageReader reader(
        QStringLiteral(HIGHRAVEN_RESOURCES "/%1.ico").arg(QLatin1String(QTest::currentDataTag())));
    QCOMPARE(reader.imageCount(), 9);
    for (int i = 0; i < reader.imageCount(); ++i) {
        QVERIFY(reader.jumpToImage(i));
        const QImage file = reader.read().convertToFormat(QImage::Format_ARGB32_Premultiplied);
        QVERIFY2(!file.isNull(), qPrintable(reader.errorString()));
        const QImage drawn = appPicture(app, file.width());
        QCOMPARE(file.size(), drawn.size());
        int worst = 0;
        for (int y = 0; y < file.height(); ++y) {
            for (int x = 0; x < file.width(); ++x) {
                const QRgb a = file.pixel(x, y);
                const QRgb b = drawn.pixel(x, y);
                worst =
                    std::max({worst, std::abs(qRed(a) - qRed(b)), std::abs(qGreen(a) - qGreen(b)),
                              std::abs(qBlue(a) - qBlue(b)), std::abs(qAlpha(a) - qAlpha(b))});
            }
        }
        QVERIFY2(worst <= 8,
                 qPrintable(
                     QStringLiteral("%1 pixels wide: differs by %2").arg(file.width()).arg(worst)));
    }
}

// macOS shows noise for a PNG at 16 and 32 pixels: there it wants the channels, after "ARGB".
void AppPictureTest::macReadsTheSmallSizes()
{
    QFile file(
        QStringLiteral(HIGHRAVEN_RESOURCES "/%1.icns").arg(QLatin1String(QTest::currentDataTag())));
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray all = file.readAll();
    QHash<QByteArray, QByteArray> entries;
    for (qsizetype at = 8; at + 8 <= all.size();) {
        const quint32 size = qFromBigEndian<quint32>(all.constData() + at + 4);
        QVERIFY(size >= 8 && at + size <= all.size());
        entries.insert(all.sliced(at, 4), all.sliced(at + 8, size - 8));
        at += size;
    }
    QCOMPARE(entries.size(), 10);
    QVERIFY(entries.value("ic04").startsWith("ARGB"));
    QVERIFY(entries.value("ic05").startsWith("ARGB"));
    QVERIFY(entries.value("ic10").startsWith("\x89PNG"));
}

void AppPictureTest::macLeavesRoom()
{
    const QImage mac = appPicture(App::Ui, 1024, IconGrid::Mac);
    QCOMPARE(qAlpha(mac.pixel(99, 512)), 0);
    QCOMPARE(qAlpha(mac.pixel(100, 512)), 255);
    QCOMPARE(qAlpha(mac.pixel(923, 512)), 255);
    QCOMPARE(qAlpha(mac.pixel(924, 512)), 0);
}

QTEST_GUILESS_MAIN(AppPictureTest)
#include "tst_apppicture.moc"
