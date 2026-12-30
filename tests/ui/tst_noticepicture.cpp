// The square picture of a notification: what it holds, not how it looks (highraven_pictures draws
// it).
#include "ui/rows/NoticePicture.h"
#include "ui/style/IconLibrary.h"

#include <QBuffer>
#include <QFileInfo>
#include <QPainter>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;

namespace
{

Notice sample()
{
    Notice notice;
    notice.id = 35;
    notice.kind = u"ci_failed"_s;
    notice.project = u"example/web-shop"_s;
    return notice;
}

} // namespace

class NoticePictureTest : public QObject
{
    Q_OBJECT

private slots:
    void shortensAProjectToInitials_data();
    void shortensAProjectToInitials();
    void keepsTheColorOfAProject();
    void showsTheChosenIcon();
    void paintsAProjectAlone();
    void showsTheStatus();
    void leavesOutAProjectThatIsNotThere();
    void goesRoundAFewFiles();
};

void NoticePictureTest::shortensAProjectToInitials_data()
{
    QTest::addColumn<QString>("project");
    QTest::addColumn<QString>("initials");
    QTest::newRow("one word") << u"example/shop"_s << u"SH"_s;
    QTest::newRow("words") << u"example/web-shop_tools"_s << u"WS"_s;
    QTest::newRow("no owner") << u"shop"_s << u"SH"_s;
    QTest::newRow("one letter") << u"example/x"_s << u"X"_s;
    QTest::newRow("other letters") << u"example/água"_s << u"ÁG"_s;
    QTest::newRow("no letters") << u"example/--"_s << u"?"_s;
}

void NoticePictureTest::shortensAProjectToInitials()
{
    QFETCH(const QString, project);
    QTEST(NoticePicture::initials(project), "initials");
}

void NoticePictureTest::keepsTheColorOfAProject()
{
    // Written down, as another version is to give the same ones.
    QCOMPARE(NoticePicture::projectColor(u"example/shop"_s).name(), u"#6b21a8"_s);
    QCOMPARE(NoticePicture::projectColor(u"example/web"_s).name(), u"#1d4ed8"_s);
    QCOMPARE(NoticePicture::projectColor(u"Example/Shop"_s),
             NoticePicture::projectColor(u"example/shop"_s));
}

void NoticePictureTest::showsTheChosenIcon()
{
    const QImage plain = NoticePicture::draw(sample(), {});
    PillLooks looks;
    looks.set(u"project"_s, u"example/other"_s, {u"lucide:bird"_s, PillLook::Shows::Name, {}});
    QCOMPARE(NoticePicture::draw(sample(), looks), plain);
    // One of a newer version is as none.
    looks.set(u"project"_s, u"example/web-shop"_s,
              {u"lucide:not-there"_s, PillLook::Shows::Name, {}});
    QCOMPARE(NoticePicture::draw(sample(), looks), plain);
    looks.set(u"project"_s, u"example/web-shop"_s, {u"lucide:bird"_s, PillLook::Shows::Name, {}});
    QVERIFY(NoticePicture::draw(sample(), looks) != plain);

    QImage image(PillLook::kImageSide, PillLook::kImageSide, QImage::Format_ARGB32);
    image.fill(Qt::red);
    QByteArray png;
    QBuffer buffer(&png);
    QVERIFY(buffer.open(QIODevice::WriteOnly) && image.save(&buffer, "PNG"));
    looks.set(u"project"_s, u"example/web-shop"_s,
              {PillLook::imageId(png), PillLook::Shows::Name, {}, png});
    iconlibrary::addImages(looks);
    QCOMPARE(NoticePicture::draw(sample(), looks).pixelColor(60, 60), QColor(Qt::red));
}

// In a list it is small, and has all of its square.
void NoticePictureTest::paintsAProjectAlone()
{
    const auto painted = [](const QString &project, const QString &icon) {
        QImage image(40, 40, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        NoticePicture::paintProject(painter, QRectF(4, 4, 32, 32), project, icon);
        return image;
    };
    const QImage shop = painted(u"example/shop"_s, {});
    const QColor color = NoticePicture::projectColor(u"example/shop"_s);
    QCOMPARE(shop.pixelColor(20, 5), color);
    QCOMPARE(shop.pixelColor(20, 34), color);
    QCOMPARE(shop.pixelColor(20, 2).alpha(), 0);
    QVERIFY(painted(u"example/web"_s, {}) != shop);
    QVERIFY(painted(u"example/shop"_s, u"lucide:bird"_s) != shop);
    QCOMPARE(painted(u"example/shop"_s, u"lucide:not-there"_s), shop);
}

void NoticePictureTest::showsTheStatus()
{
    Notice other = sample();
    other.kind = u"needs_input"_s;
    const QImage failed = NoticePicture::draw(sample(), {});
    const QImage needs = NoticePicture::draw(other, {});
    QCOMPARE(failed.size(), QSize(NoticePicture::kSide, NoticePicture::kSide));
    // Only the badge differs, at the lower right.
    const QRect project(0, 0, NoticePicture::kSide / 2, NoticePicture::kSide / 2);
    QCOMPARE(needs.copy(project), failed.copy(project));
    QVERIFY(needs != failed);
    other.kind = u"may_need_input"_s;
    QVERIFY(NoticePicture::draw(other, {}) != needs);
}

void NoticePictureTest::leavesOutAProjectThatIsNotThere()
{
    Notice notice;
    notice.kind = u"main_away"_s;
    const QImage image = NoticePicture::draw(notice, {});
    // The sign alone, in the middle.
    QVERIFY(qAlpha(image.pixel(image.rect().center())) > 0);
    QCOMPARE(image.pixel(40, 128), image.pixel(NoticePicture::kSide - 40, 128));
}

void NoticePictureTest::goesRoundAFewFiles()
{
    const QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Notice notice = sample();
    const QString first = NoticePicture::write(dir.path(), notice, {});
    QCOMPARE(QFileInfo(first).fileName(), u"project-3.png"_s);
    QVERIFY(!QImage(first).isNull());
    // macOS takes it away.
    QVERIFY(QFile::remove(first));
    notice.id += NoticePicture::kFiles;
    QCOMPARE(NoticePicture::write(dir.path(), notice, {}), first);
    QVERIFY(QFile::exists(first));
}

QTEST_MAIN(NoticePictureTest)
#include "tst_noticepicture.moc"
