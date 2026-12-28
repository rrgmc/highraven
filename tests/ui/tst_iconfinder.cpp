// Copied from tests/tst_iconfinder.cpp of favdir (https://github.com/rrgmc/favdir), and adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/favdir.txt
#include "ui/style/IconFinder.h"

#include "ui/style/ImageIcon.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QSysInfo>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;

namespace
{
void writeImage(const QString &path, int width, int height)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QImage image(width, height, QImage::Format_ARGB32);
    image.fill(Qt::darkCyan);
    QVERIFY2(image.save(path), qPrintable(path));
}

void writeFile(const QString &path, const QByteArray &content)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY2(file.open(QIODevice::WriteOnly), qPrintable(path));
    file.write(content);
}

QStringList relativeTo(const QString &root, const QStringList &paths)
{
    QStringList result;
    for (const QString &path : paths)
        result.append(QDir(root).relativeFilePath(path));
    return result;
}
} // namespace

class IconFinderTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        QVERIFY(m_tmp.isValid());
        // A fixed folder name, which the ranking compares file names with.
        m_root = m_tmp.filePath(QStringLiteral("myproj"));
        QDir(m_root).removeRecursively();
        QVERIFY(QDir().mkpath(m_root));
    }

    // Such as one on a server, which Windows would sign in to.
    void anSvgOpensNoOtherFile_data()
    {
        QTest::addColumn<QByteArray>("before");
        QTest::addColumn<QByteArray>("inside");
        const QByteArray image = "<image width='8' height='8' %1='%2'/>";
        const auto linked = [&image](const char *attribute, const char *link) {
            return QByteArray(image).replace("%1", attribute).replace("%2", link);
        };
        QTest::newRow("a path") << QByteArray() << linked("xlink:href", "FOLDER/red.png");
        QTest::newRow("without a prefix") << QByteArray() << linked("href", "FOLDER/red.png");
        QTest::newRow("beside it") << QByteArray() << linked("xlink:href", "red.png");
        QTest::newRow("an address")
            << QByteArray() << linked("xlink:href", "file://FOLDER/red.png");
        QTest::newRow("in an entity") << QByteArray("<!DOCTYPE svg [<!ENTITY at 'FOLDER'>]>")
                                      << linked("xlink:href", "&at;/red.png");
        const QByteArray other =
            "<svg xmlns='http://www.w3.org/2000/svg' "
            "xmlns:xlink='http://www.w3.org/1999/xlink' width='8' height='8'>" +
            linked("xlink:href", "FOLDER/red.png") + "</svg>";
        QTest::newRow("in an SVG that it holds") << QByteArray() << QByteArray("NESTED" + other);
        QTest::newRow("a style sheet")
            << QByteArray("<?xml-stylesheet type=\"text/css\" href=\"FOLDER/red.css\"?>")
            << QByteArray();
        // Qt does not take it for an SVG by its first bytes then, and reads it as one by its name.
        QTest::newRow("after many spaces")
            << QByteArray(200, ' ') << linked("xlink:href", "FOLDER/red.png");
    }

    void anSvgOpensNoOtherFile()
    {
        QFETCH(QByteArray, before);
        QFETCH(QByteArray, inside);
        const QByteArray folder = m_root.toUtf8();
        QImage red(8, 8, QImage::Format_ARGB32);
        red.fill(Qt::red);
        QVERIFY(red.save(m_root + QStringLiteral("/red.png")));
        writeFile(m_root + QStringLiteral("/red.css"), "rect { fill: #ff0000 }");
        inside.replace("FOLDER", folder);
        if (inside.startsWith("NESTED"))
            inside = "<image width='8' height='8' xlink:href='data:image/svg+xml;base64," +
                     inside.sliced(6).toBase64() + "'/>";
        const QString path = m_root + QStringLiteral("/icon.svg");
        writeFile(path, before.replace("FOLDER", folder) +
                            "<svg xmlns='http://www.w3.org/2000/svg' "
                            "xmlns:xlink='http://www.w3.org/1999/xlink' width='8' height='8'>"
                            "<rect width='8' height='8' fill='#0000ff'/>" +
                            inside + "</svg>");
        const QImage image = imageicon::read(path, 8);
        QVERIFY(!image.isNull());
        QCOMPARE(image.pixelColor(4, 4), QColor(Qt::blue));
        QCOMPARE(iconfinder::imageSizes(path), QList<QSize>{QSize(8, 8)});
    }

    void anSvgKeepsWhatItHolds()
    {
        QImage red(8, 8, QImage::Format_ARGB32);
        red.fill(Qt::red);
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        QVERIFY(red.save(&buffer, "PNG"));
        const QString path = m_root + QStringLiteral("/icon.svg");
        writeFile(path, "<?xml version='1.0'?><!-- one --><s:svg "
                        "xmlns:s='http://www.w3.org/2000/svg' "
                        "xmlns:l='http://www.w3.org/1999/xlink' "
                        "xmlns:xlink='http://www.w3.org/1999/xlink' width='16' height='8'>"
                        "<s:defs><s:rect id='a' width='8' height='8' fill='#0000ff'/></s:defs>"
                        "<s:use xlink:href='#a'/><s:image x='8' width='8' height='8' "
                        "xlink:href='data:image/png;base64," +
                            png.toBase64() + "'/></s:svg>");
        const QImage image = imageicon::read(path, 16);
        QCOMPARE(image.pixelColor(4, 8), QColor(Qt::blue));
        QCOMPARE(image.pixelColor(12, 8), QColor(Qt::red));
    }

    void ranksLikelyIconsFirst()
    {
        writeImage(m_root + QStringLiteral("/assets/icon-256.png"), 256, 256);
        writeImage(m_root + QStringLiteral("/assets/icon-16.png"), 16, 16);
        writeImage(m_root + QStringLiteral("/resources/myproj.png"), 128, 128);
        writeImage(m_root + QStringLiteral("/icons/app.png"), 64, 64);
        writeImage(m_root + QStringLiteral("/logo-banner.png"), 600, 200);

        QCOMPARE(relativeTo(m_root, iconfinder::find(m_root)),
                 (QStringList{
                     QStringLiteral("assets/icon-256.png"),
                     QStringLiteral("resources/myproj.png"),
                     QStringLiteral("assets/icon-16.png"),
                     QStringLiteral("icons/app.png"),
                     QStringLiteral("logo-banner.png"),
                 }));
    }

    void ignoresUnrelatedAndSkippedFiles()
    {
        writeImage(m_root + QStringLiteral("/photo.png"), 128, 128);
        writeImage(m_root + QStringLiteral("/docs/screenshot.png"), 800, 600);
        writeImage(m_root + QStringLiteral("/node_modules/pkg/icon.png"), 128, 128);
        writeImage(m_root + QStringLiteral("/build/icon.png"), 128, 128);
        writeImage(m_root + QStringLiteral("/.cache/icon.png"), 128, 128);
        writeImage(m_root + QStringLiteral("/a/b/c/d/e/f/g/icon.png"), 128, 128);
        writeFile(m_root + QStringLiteral("/res/layout/icon.xml"),
                  "<LinearLayout xmlns:android='http://schemas.android.com/apk/res/android' />");
        QVERIFY(iconfinder::find(m_root).isEmpty());
    }

    void findsInGithubFolderAndRespectsLimit()
    {
        writeImage(m_root + QStringLiteral("/.github/logo.png"), 128, 128);
        writeImage(m_root + QStringLiteral("/icon.png"), 128, 128);
        const QStringList found = iconfinder::find(m_root);
        QCOMPARE(found.size(), 2);
        QCOMPARE(QFileInfo(found.first()).fileName(), QStringLiteral("icon.png"));
        QCOMPARE(iconfinder::find(m_root, 1).size(), 1);
    }

    // Android keeps the launcher icon in res/mipmap-*, as XML (an adaptive icon or a vector
    // drawable) or as bitmaps per density, and names it ic_launcher.
    void findsAndroidLauncherIcons()
    {
        const QString res = m_root + QStringLiteral("/app/src/main/res");
        const QByteArray vector =
            "<vector xmlns:android='http://schemas.android.com/apk/res/android'\n"
            "    android:width='24dp' android:height='24dp'\n"
            "    android:viewportWidth='24' android:viewportHeight='24'>\n"
            "    <path android:fillColor='#FFFFFFFF' android:pathData='M0,0h24v24h-24z' />\n"
            "</vector>\n";
        writeFile(res + QStringLiteral("/mipmap-anydpi/ic_launcher.xml"),
                  "<adaptive-icon xmlns:android='http://schemas.android.com/apk/res/android'>\n"
                  "    <background android:drawable='@color/ic_launcher_background' />\n"
                  "    <foreground android:drawable='@drawable/ic_launcher_foreground' />\n"
                  "</adaptive-icon>\n");
        writeFile(res + QStringLiteral("/drawable/ic_launcher_foreground.xml"), vector);
        writeFile(res + QStringLiteral("/drawable/ic_power.xml"), vector);
        writeFile(res + QStringLiteral("/values/strings.xml"), "<resources />");

        QStringList found = relativeTo(m_root, iconfinder::find(m_root));
        QCOMPARE(found.value(0), QStringLiteral("app/src/main/res/mipmap-anydpi/ic_launcher.xml"));
        QVERIFY(!found.contains(QStringLiteral("app/src/main/res/drawable/ic_power.xml")));
        QVERIFY(!found.contains(QStringLiteral("app/src/main/res/values/strings.xml")));

        // A large bitmap of the launcher icon comes before the XML one, a small one after.
        writeImage(res + QStringLiteral("/mipmap-xxxhdpi/ic_launcher.png"), 192, 192);
        writeImage(res + QStringLiteral("/mipmap-mdpi/ic_launcher.png"), 48, 48);
        found = relativeTo(m_root, iconfinder::find(m_root));
        QCOMPARE(found.mid(0, 3),
                 (QStringList{
                     QStringLiteral("app/src/main/res/mipmap-xxxhdpi/ic_launcher.png"),
                     QStringLiteral("app/src/main/res/mipmap-anydpi/ic_launcher.xml"),
                     QStringLiteral("app/src/main/res/mipmap-mdpi/ic_launcher.png"),
                 }));
    }

    // An Android app one folder down, as in a repository whose main code is in another
    // language.
    void findsLauncherIconOfNestedAndroidApp()
    {
        writeImage(m_root +
                       QStringLiteral("/android/app/src/main/res/mipmap-xxhdpi/ic_launcher.png"),
                   144, 144);
        QCOMPARE(
            relativeTo(m_root, iconfinder::find(m_root)),
            QStringList{QStringLiteral("android/app/src/main/res/mipmap-xxhdpi/ic_launcher.png")});
    }

    // Both icon files of a cross-platform app: the one of the system that this runs on first. ICNS
    // tells image sizes only by decoding, which must not cost it its size score.
    void prefersTheSystemIconFormat()
    {
        QImage image(256, 256, QImage::Format_ARGB32);
        image.fill(Qt::darkCyan);
        QDir().mkpath(m_root + QStringLiteral("/resources"));
        const QString ico = m_root + QStringLiteral("/resources/myproj.ico");
        const QString icns = m_root + QStringLiteral("/resources/myproj.icns");
        QVERIFY(image.save(ico));
        QVERIFY(image.save(icns));
        QCOMPARE(iconfinder::imageSizes(icns), QList<QSize>{QSize(256, 256)});

        const bool macOS = QSysInfo::productType() == QLatin1String("macos");
        QCOMPARE(iconfinder::find(m_root),
                 macOS ? (QStringList{icns, ico}) : (QStringList{ico, icns}));
    }

    void missingFolderFindsNothing()
    {
        QVERIFY(iconfinder::find(m_root + QStringLiteral("/missing")).isEmpty());
    }

    // svg comes from qtsvg and icns and webp from qtimageformats, which the setup scripts install.
    void readableSuffixesIncludeIconFormats()
    {
        const QStringList suffixes = iconfinder::readableSuffixes();
        for (const char *suffix : {"png", "ico", "svg", "icns", "webp"})
            QVERIFY2(suffixes.contains(QLatin1String(suffix)), suffix);
    }

private:
    QTemporaryDir m_tmp;
    QString m_root;
};

QTEST_GUILESS_MAIN(IconFinderTest)
#include "tst_iconfinder.moc"
