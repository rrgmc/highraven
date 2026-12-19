#include "platform/gui/AppPicture.h"

#include <QImageReader>
#include <QTest>

#include <algorithm>

using namespace highraven;

class AppPictureTest : public QObject
{
    Q_OBJECT

private slots:
    void theFileIsTheDrawing_data();
    void theFileIsTheDrawing();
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
