// Copied from tests/tst_androidicon.cpp of favdir (https://github.com/rrgmc/favdir), and adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/favdir.txt
#include "ui/style/AndroidIcon.h"

#include <QDir>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;

namespace
{
void writeFile(const QString &path, const QByteArray &content)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY2(file.open(QIODevice::WriteOnly), qPrintable(path));
    file.write(content);
}

// Within a few steps of `expected` in each channel: edges are antialiased.
bool near(QRgb actual, QColor expected)
{
    return std::abs(qRed(actual) - expected.red()) <= 8 &&
           std::abs(qGreen(actual) - expected.green()) <= 8 &&
           std::abs(qBlue(actual) - expected.blue()) <= 8 &&
           std::abs(qAlpha(actual) - expected.alpha()) <= 8;
}

QString describe(QRgb c)
{
    return QStringLiteral("rgba(%1, %2, %3, %4)")
        .arg(qRed(c))
        .arg(qGreen(c))
        .arg(qBlue(c))
        .arg(qAlpha(c));
}

#define QVERIFY_PIXEL(image, x, y, color)                                                          \
    QVERIFY2(near((image).pixel((x), (y)), (color)),                                               \
             qPrintable(QStringLiteral("(%1, %2) is %3")                                           \
                            .arg(x)                                                                \
                            .arg(y)                                                                \
                            .arg(describe((image).pixel((x), (y))))))

const QColor Transparent(0, 0, 0, 0);
} // namespace

class AndroidIconTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        QVERIFY(m_tmp.isValid());
        m_res = m_tmp.filePath(QStringLiteral("res"));
        QDir(m_res).removeRecursively();
        QVERIFY(QDir().mkpath(m_res));
        writeFile(m_res + QStringLiteral("/values/colors.xml"),
                  "<?xml version='1.0' encoding='utf-8'?>\n"
                  "<resources>\n"
                  "    <color name='brand'>#FF0000</color>\n"
                  "    <color name='ic_launcher_background'>@color/green</color>\n"
                  "    <color name='green'>#00FF00</color>\n"
                  "</resources>\n");
        writeFile(m_res + QStringLiteral("/values-night/colors.xml"),
                  "<resources>\n"
                  "    <color name='brand'>#0000FF</color>\n"
                  "</resources>\n");
    }

    // A vector drawable: its own size, a referenced colour, and a group that scales and moves.
    void drawsVectorDrawable()
    {
        const QString path = m_res + QStringLiteral("/drawable/ic_test.xml");
        writeFile(
            path,
            "<vector xmlns:android='http://schemas.android.com/apk/res/android'\n"
            "    android:width='24dp' android:height='24dp'\n"
            "    android:viewportWidth='24' android:viewportHeight='24'>\n"
            "    <group android:scaleX='2' android:scaleY='2' android:translateX='4' "
            "android:translateY='4'>\n"
            "        <path android:fillColor='@color/brand' android:pathData='M0,0h4v4h-4z' />\n"
            "    </group>\n"
            "    <path android:strokeColor='#FF000000' android:pathData='M20,0L20,24' />\n"
            "</vector>\n");
        QVERIFY(androidicon::isIconXml(path));
        const QImage image = androidicon::render(path, 48);
        QCOMPARE(image.size(), QSize(48, 48));
        // The square covers 4..12 of 24 units: 8..24 of 48 pixels. The path without a stroke
        // width draws nothing.
        QVERIFY_PIXEL(image, 16, 16, QColor(Qt::red));
        QVERIFY_PIXEL(image, 4, 4, Transparent);
        QVERIFY_PIXEL(image, 30, 16, Transparent);
        QVERIFY_PIXEL(image, 41, 16, Transparent);
    }

    // An adaptive icon: the launcher's view of the middle 72 units, rounded, background
    // behind foreground.
    void drawsAdaptiveIcon()
    {
        writeFile(
            m_res + QStringLiteral("/drawable/ic_launcher_foreground.xml"),
            "<vector xmlns:android='http://schemas.android.com/apk/res/android'\n"
            "    android:width='108dp' android:height='108dp'\n"
            "    android:viewportWidth='108' android:viewportHeight='108'>\n"
            "    <path android:fillColor='#FFFFFFFF' android:pathData='M44,44h20v20h-20z' />\n"
            "</vector>\n");
        const QString path = m_res + QStringLiteral("/mipmap-anydpi-v26/ic_launcher.xml");
        writeFile(path,
                  "<?xml version='1.0' encoding='utf-8'?>\n"
                  "<adaptive-icon xmlns:android='http://schemas.android.com/apk/res/android'>\n"
                  "    <background android:drawable='@color/ic_launcher_background' />\n"
                  "    <foreground android:drawable='@drawable/ic_launcher_foreground' />\n"
                  "    <monochrome android:drawable='@drawable/ic_launcher_foreground' />\n"
                  "</adaptive-icon>\n");
        QVERIFY(androidicon::isIconXml(path));
        const QImage image = androidicon::render(path, 72);
        QCOMPARE(image.size(), QSize(72, 72));
        QVERIFY_PIXEL(image, 36, 36, QColor(Qt::white));
        QVERIFY_PIXEL(image, 10, 36, QColor(Qt::green));
        QVERIFY_PIXEL(image, 0, 0, Transparent); // outside the rounded corner
    }

    // Layers can be bitmaps, insets and gradients too.
    void drawsBitmapLayerAndGradient()
    {
        QImage bitmap(64, 64, QImage::Format_ARGB32);
        bitmap.fill(Qt::blue);
        QDir().mkpath(m_res + QStringLiteral("/mipmap-xxxhdpi"));
        QVERIFY(bitmap.save(m_res + QStringLiteral("/mipmap-xxxhdpi/ic_launcher_foreground.png")));
        writeFile(m_res + QStringLiteral("/drawable/fg_inset.xml"),
                  "<inset xmlns:android='http://schemas.android.com/apk/res/android'\n"
                  "    android:drawable='@mipmap/ic_launcher_foreground' android:inset='25%' />\n");
        writeFile(
            m_res + QStringLiteral("/drawable/bg_gradient.xml"),
            "<vector xmlns:android='http://schemas.android.com/apk/res/android'\n"
            "    xmlns:aapt='http://schemas.android.com/aapt'\n"
            "    android:width='108dp' android:height='108dp'\n"
            "    android:viewportWidth='108' android:viewportHeight='108'>\n"
            "    <path android:pathData='M0,0h108v108h-108z'>\n"
            "        <aapt:attr name='android:fillColor'>\n"
            "            <gradient android:type='linear' android:startX='0' android:startY='0'\n"
            "                android:endX='108' android:endY='0'\n"
            "                android:startColor='#FF000000' android:endColor='#FFFFFFFF' />\n"
            "        </aapt:attr>\n"
            "    </path>\n"
            "</vector>\n");
        const QString path = m_res + QStringLiteral("/mipmap-anydpi/ic_launcher.xml");
        writeFile(path,
                  "<adaptive-icon xmlns:android='http://schemas.android.com/apk/res/android'>\n"
                  "    <background android:drawable='@drawable/bg_gradient' />\n"
                  "    <foreground android:drawable='@drawable/fg_inset' />\n"
                  "</adaptive-icon>\n");
        const QImage image = androidicon::render(path, 72);
        QVERIFY(!image.isNull());
        QVERIFY_PIXEL(image, 36, 36, QColor(Qt::blue));
        // The gradient runs from black at the left to white at the right of 108 units.
        const QRgb left = image.pixel(4, 36);
        const QRgb right = image.pixel(67, 36);
        QVERIFY2(qRed(left) < qRed(right) && qAlpha(left) == 255, qPrintable(describe(left)));
    }

    void rejectsOtherXml()
    {
        const QString layout = m_res + QStringLiteral("/layout/icon.xml");
        writeFile(layout,
                  "<LinearLayout xmlns:android='http://schemas.android.com/apk/res/android' />");
        QVERIFY(!androidicon::isIconXml(layout));
        QVERIFY(androidicon::toSvg(layout).isEmpty());
        QVERIFY(androidicon::render(layout, 32).isNull());

        const QString broken = m_res + QStringLiteral("/drawable/broken.xml");
        writeFile(broken, "<vector");
        QVERIFY(androidicon::render(broken, 32).isNull());

        // An adaptive icon whose foreground is missing draws nothing.
        const QString missing = m_res + QStringLiteral("/mipmap-anydpi/missing.xml");
        writeFile(missing,
                  "<adaptive-icon xmlns:android='http://schemas.android.com/apk/res/android'>\n"
                  "    <background android:drawable='@color/brand' />\n"
                  "    <foreground android:drawable='@drawable/nothing_here' />\n"
                  "</adaptive-icon>\n");
        QVERIFY(androidicon::isIconXml(missing));
        QVERIFY(androidicon::render(missing, 32).isNull());
    }

private:
    QTemporaryDir m_tmp;
    QString m_res;
};

QTEST_MAIN(AndroidIconTest)
#include "tst_androidicon.moc"
