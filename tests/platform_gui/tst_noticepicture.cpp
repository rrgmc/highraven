// The pictures beside the notifications: what they are, not how they look (highraven_pictures
// draws them all, to look at).
#include "platform/gui/NoticePicture.h"

#include <QFileInfo>
#include <QSet>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;

class NoticePictureTest : public QObject
{
    Q_OBJECT

private slots:
    void drawsADisc();
    void coloursTellKindsApart();
    void writesOneFilePerKind();
};

void NoticePictureTest::drawsADisc()
{
    const QImage picture = noticePicture(u"needs_input"_s, 96);
    QCOMPARE(picture.size(), QSize(96, 96));
    QCOMPARE(qAlpha(picture.pixel(1, 1)), 0); // a corner, outside the disc
    QCOMPARE(qAlpha(picture.pixel(48, 10)), 255);
}

void NoticePictureTest::coloursTellKindsApart()
{
    // Near the edge, clear of the mark.
    const auto colour = [](const char *kind) {
        return noticePicture(QLatin1String(kind), 96).pixel(48, 88);
    };
    QSet<QRgb> colours{colour("needs_input"), colour("ci_failed"), colour("ready_to_merge"),
                       colour("pr_merged"), colour("stuck")};
    QCOMPARE(colours.size(), 5);
    QCOMPARE(colour("some_new_kind"), colour("other"));
}

void NoticePictureTest::writesOneFilePerKind()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString folder = dir.filePath(u"notices"_s);
    const QString file = writeNoticePicture(folder, u"ci_failed"_s);
    QCOMPARE(QFileInfo(file).fileName(), u"ci_failed.png"_s);
    QCOMPARE(QImage(file).size(), QSize(96, 96));
    QCOMPARE(writeNoticePicture(folder, u"ci_failed"_s), file);
    // A collector's kind never makes a name of its own.
    QCOMPARE(QFileInfo(writeNoticePicture(folder, u"../../evil"_s)).fileName(), u"other.png"_s);
}

QTEST_MAIN(NoticePictureTest)
#include "tst_noticepicture.moc"
