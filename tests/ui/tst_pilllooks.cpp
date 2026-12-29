#include "ui/rows/FieldPills.h"
#include "ui/sessions/FoundIconsDialog.h"
#include "ui/sessions/IconPicker.h"
#include "ui/sessions/PillLookEditor.h"
#include "ui/style/IconLibrary.h"
#include "ui/style/ImageIcon.h"

#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QLineEdit>
#include <QListView>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QSet>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>

using namespace highraven;
using namespace Qt::StringLiterals;

namespace
{

constexpr int kSide = 48;

QImage drawn(const QString &id, const QColor &ink, const QColor &ground)
{
    QImage image(kSide, kSide, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    iconlibrary::paint(painter, QRectF(0, 0, kSide, kSide), id, ink, ground);
    return image;
}

// The most opaque color of the picture; clear when nothing is painted.
QColor inkOf(const QImage &image)
{
    QRgb best = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (qAlpha(image.pixel(x, y)) > qAlpha(best))
                best = image.pixel(x, y);
        }
    }
    return QColor::fromRgba(best);
}

const SessionField kLaptop{GroupLevel::Machine, u"a-laptop-with-a-long-name"_s};
const SessionField kWork{GroupLevel::Account, u"work"_s};

PillLooks iconFor(const SessionField &field)
{
    PillLooks looks;
    looks.set(toText(field.level), field.text, {u"lucide:laptop"_s, PillLook::Shows::Icon, {}});
    return looks;
}

} // namespace

class PillLooksTest : public QObject
{
    Q_OBJECT

private slots:
    void everyIconDrawsInItsBox();
    void searchFinds_data();
    void searchFinds();
    void searchPutsTheTitleFirst();
    void aLogoKeepsItsColor();
    void aPillShowsItsLook();
    void aProjectGoesByItsShortName();
    void anIconAloneMakesTheColumnNarrow();
    void aNarrowPillStaysWholeWhenOthersAreCut();
    void thePickerGivesTheChosenIcon();
    void theEditorGivesTheLook();
    void aShortTextThatSaysNothingIsTheFullName();
    void anImageKeepsItsShape();
    void theEditorTakesAnImage();
    void theEditorFindsAnIconInAFolder();
};

// The shapes of an icon are joined into one path, where a wrong move sends the next one off.
void PillLooksTest::everyIconDrawsInItsBox()
{
    constexpr int box = 24;
    constexpr int around = 24;
    const QRect allowed = QRect(around, around, box, box).adjusted(-1, -1, 1, 1);
    QVERIFY(iconlibrary::all().size() > 5000);
    QSet<QString> ids;
    for (const iconlibrary::Icon &icon : iconlibrary::all()) {
        QVERIFY2(!ids.contains(icon.id), qPrintable(icon.id));
        ids.insert(icon.id);
        QVERIFY2(!icon.title.isEmpty(), qPrintable(icon.id));

        QImage image(box + 2 * around, box + 2 * around, QImage::Format_ARGB32);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        iconlibrary::paint(painter, QRectF(around, around, box, box), icon.id, Qt::black,
                           Qt::white);
        painter.end();
        QVERIFY2(inkOf(image).alpha() > 0, qPrintable(icon.id));
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                if (!allowed.contains(x, y))
                    QVERIFY2(qAlpha(image.pixel(x, y)) == 0, qPrintable(icon.id));
            }
        }
    }
}

void PillLooksTest::searchFinds_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<QString>("id");
    QTest::newRow("a logo") << "claude" << "brand:claude";
    QTest::newRow("another name of it") << "openai" << "brand:openai";
    QTest::newRow("two words") << "square terminal" << "lucide:square-terminal";
    QTest::newRow("a keyword") << "computer" << "lucide:laptop";
}

void PillLooksTest::searchFinds()
{
    QFETCH(const QString, text);
    QFETCH(const QString, id);
    const QList<const iconlibrary::Icon *> found = iconlibrary::search(text);
    QVERIFY(std::ranges::any_of(found, [&](const auto *icon) { return icon->id == id; }));
}

void PillLooksTest::searchPutsTheTitleFirst()
{
    const QList<const iconlibrary::Icon *> found = iconlibrary::search(u"laptop"_s);
    QVERIFY(!found.isEmpty());
    QCOMPARE(found.first()->id, u"lucide:laptop"_s);
    QCOMPARE(iconlibrary::search(u" "_s).size(), iconlibrary::all().size());
    QVERIFY(iconlibrary::search(u"no such icon"_s).isEmpty());
}

void PillLooksTest::aLogoKeepsItsColor()
{
    QCOMPARE(inkOf(drawn(u"brand:claude"_s, Qt::black, Qt::white)), QColor(0xd9, 0x77, 0x57));
    // It is black, which nobody would see there.
    QCOMPARE(inkOf(drawn(u"brand:openai"_s, Qt::white, Qt::black)), QColor(Qt::white));
    QCOMPARE(inkOf(drawn(u"lucide:laptop"_s, Qt::blue, Qt::white)), QColor(Qt::blue));
    QCOMPARE(inkOf(drawn(u"newer:thing"_s, Qt::blue, Qt::white)).alpha(), 0);
}

void PillLooksTest::aPillShowsItsLook()
{
    const RowStyle style{QFont(), QPalette()};
    RowDrawing drawing;
    RowLine line(drawing, style, 0, 1000, 0, style.lineHeight());
    PillLooks looks = iconFor(kLaptop);
    looks.set(u"account"_s, u"work"_s, {{}, PillLook::Shows::Text, u"W"_s});
    FieldPills::add(line, {kLaptop, kWork}, looks);
    QCOMPARE(drawing.parts.size(), 2);
    QCOMPARE(drawing.parts[0].text, QString());
    QCOMPARE(drawing.parts[0].chosenIcon, u"lucide:laptop"_s);
    QVERIFY(drawing.parts[0].toolTip.contains(kLaptop.text));
    QCOMPARE(drawing.parts[1].text, u"W"_s);
    QVERIFY(drawing.parts[1].toolTip.contains(kWork.text));
}

void PillLooksTest::aProjectGoesByItsShortName()
{
    const SessionField shop{GroupLevel::Project, u"example/shop"_s};
    const auto partOf = [&](const PillLooks &looks) {
        const RowStyle style{QFont(), QPalette()};
        RowDrawing drawing;
        RowLine line(drawing, style, 0, 1000, 0, style.lineHeight());
        FieldPills::add(line, {shop}, looks);
        return drawing.parts.front();
    };
    QCOMPARE(partOf({}).text, u"shop"_s);
    QVERIFY(partOf({}).toolTip.contains(u"example/shop"_s));
    // Who wants the account writes it.
    PillLooks looks;
    looks.set(u"project"_s, shop.text, {{}, PillLook::Shows::Text, shop.text});
    QCOMPARE(partOf(looks).text, shop.text);
    // Not another project of the same name.
    looks = {};
    looks.set(u"project"_s, u"sample/shop"_s, {{}, PillLook::Shows::Text, u"Other"_s});
    QCOMPARE(partOf(looks).text, u"shop"_s);
}

void PillLooksTest::anIconAloneMakesTheColumnNarrow()
{
    const RowStyle style{QFont(), QPalette()};
    RowDrawing drawing;
    const RowLine line(drawing, style, 0, 1000, 0, style.lineHeight());
    SessionRow row;
    row.fields = {kLaptop};
    const auto wide = FieldPills::columnsOf(line, {row}, {});
    const auto narrow = FieldPills::columnsOf(line, {row}, iconFor(kLaptop));
    QCOMPARE(narrow.size(), 1);
    QCOMPARE(narrow.front().width, line.pillWidth({}));
    QVERIFY(narrow.front().width * 3 < wide.front().width);
}

void PillLooksTest::aNarrowPillStaysWholeWhenOthersAreCut()
{
    const RowStyle style{QFont(), QPalette()};
    RowDrawing drawing;
    const RowLine measure(drawing, style, 0, 1000, 0, style.lineHeight());
    const PillLooks looks = iconFor(kWork);
    const int whole = FieldPills::width(measure, {kLaptop, kWork}, looks);
    RowLine line(drawing, style, 0, whole - 20, 0, style.lineHeight());
    FieldPills::add(line, {kLaptop, kWork}, looks);
    QCOMPARE(drawing.parts.size(), 2);
    QVERIFY(drawing.parts[0].rect.width() < measure.pillWidth(kLaptop.text));
    QCOMPARE(drawing.parts[1].rect.width(), measure.pillWidth({}));
}

void PillLooksTest::thePickerGivesTheChosenIcon()
{
    IconPicker picker(u"lucide:house"_s);
    QCOMPARE(picker.icon(), u"lucide:house"_s);
    auto *search = picker.findChild<QLineEdit *>(u"search"_s);
    auto *ok = picker.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
    search->setText(u"no such icon"_s);
    QVERIFY(!ok->isEnabled());
    search->setText(u"laptop"_s);
    QVERIFY(ok->isEnabled());
    QCOMPARE(picker.icon(), u"lucide:laptop"_s);
}

void PillLooksTest::theEditorGivesTheLook()
{
    const PillLook before{u"lucide:laptop"_s, PillLook::Shows::Icon, u"Lap"_s};
    PillLookEditor editor;
    QSignalSpy changed(&editor, &PillLookEditor::changed);
    QVERIFY(editor.look().isPlain());
    editor.setLook(before);
    QCOMPARE(editor.look(), before);
    QCOMPARE(changed.size(), 0); // only what the user does

    editor.findChild<QRadioButton *>(u"showsName"_s)->click();
    QCOMPARE(changed.size(), 1);
    editor.findChild<QPushButton *>(u"ownIcon"_s)->click();
    QCOMPARE(changed.size(), 2);
    QCOMPARE(editor.look(), PillLook());
}

void PillLooksTest::aShortTextThatSaysNothingIsTheFullName()
{
    PillLookEditor editor;
    editor.findChild<QRadioButton *>(u"showsText"_s)->click();
    QCOMPARE(editor.look(), PillLook());
    QTest::keyClicks(editor.findChild<QLineEdit *>(u"text"_s), u" My  lap "_s);
    QCOMPARE(editor.look(), (PillLook{{}, PillLook::Shows::Text, u"My lap"_s}));
}

void PillLooksTest::anImageKeepsItsShape()
{
    const QTemporaryDir dir;
    const QString path = dir.filePath(u"wide.png"_s);
    QImage wide(400, 200, QImage::Format_ARGB32);
    wide.fill(Qt::red);
    QVERIFY(wide.save(path));
    const QImage icon = QImage::fromData(imageicon::toPng(path), "PNG");
    QCOMPARE(icon.size(), QSize(PillLook::kImageSide, PillLook::kImageSide));
    QCOMPARE(icon.pixelColor(64, 64), QColor(Qt::red));
    QCOMPARE(icon.pixelColor(64, 10).alpha(), 0); // a bar over it
    QVERIFY(imageicon::toPng(dir.filePath(u"missing.png"_s)).isEmpty());

    // An SVG is drawn at that size, and noise is the largest that a PNG can be.
    const QString drawing = dir.filePath(u"logo.svg"_s);
    QFile svg(drawing);
    QVERIFY(svg.open(QIODevice::WriteOnly));
    svg.write("<svg xmlns='http://www.w3.org/2000/svg' width='8' height='8'>"
              "<rect width='4' height='8' fill='#0000ff'/></svg>");
    svg.close();
    const QImage drawn = imageicon::read(drawing, 128);
    QCOMPARE(drawn.pixelColor(62, 64), QColor(Qt::blue));
    QCOMPARE(drawn.pixelColor(66, 64).alpha(), 0);
    QImage noise(128, 128, QImage::Format_ARGB32);
    uint value = 1;
    for (int y = 0; y < noise.height(); ++y)
        for (int x = 0; x < noise.width(); ++x)
            noise.setPixel(x, y, 0xff000000 | (value = value * 1664525 + 1013904223) >> 8);
    QVERIFY(noise.save(path));
    QVERIFY(!imageicon::toPng(path).isEmpty());
}

void PillLooksTest::theEditorTakesAnImage()
{
    const QTemporaryDir dir;
    const QString path = dir.filePath(u"shop.png"_s);
    QImage image(256, 256, QImage::Format_ARGB32);
    image.fill(QColor(0x12, 0x80, 0x40));
    QVERIFY(image.save(path));
    PillLookEditor editor;
    QSignalSpy changed(&editor, &PillLookEditor::changed);
    editor.useFile(path);
    QCOMPARE(changed.size(), 1);
    const PillLook look = editor.look();
    QCOMPARE(look.icon, PillLook::imageId(look.image));
    // It is painted at once, in its own color.
    QCOMPARE(inkOf(drawn(look.icon, Qt::black, Qt::white)), QColor(0x12, 0x80, 0x40));
    // It stays through another look and back, and goes with another icon.
    editor.setLook({});
    editor.setLook(look);
    QCOMPARE(editor.look(), look);
    editor.findChild<QPushButton *>(u"ownIcon"_s)->click();
    QCOMPARE(editor.look(), PillLook());
}

void PillLooksTest::theEditorFindsAnIconInAFolder()
{
    const QTemporaryDir dir;
    QImage image(128, 128, QImage::Format_ARGB32);
    image.fill(Qt::darkCyan);
    QVERIFY(QDir(dir.path()).mkpath(u"assets"_s));
    QVERIFY(image.save(dir.filePath(u"assets/logo.png"_s)));
    QVERIFY(image.save(dir.filePath(u"photo.png"_s)));
    image.fill(Qt::darkRed);
    QVERIFY(image.save(dir.filePath(u"icon.png"_s)));
    PillLookEditor editor;
    editor.findIn(dir.path());
    auto *found = editor.findChild<FoundIconsDialog *>();
    QVERIFY(found);
    auto *list = found->findChild<QListWidget *>(u"icons"_s);
    QCOMPARE(list->count(), 2);
    QCOMPARE(list->item(0)->text(), u"icon.png"_s);
    QCOMPARE(list->item(1)->text(), QDir::toNativeSeparators(u"assets/logo.png"_s));
    list->setCurrentRow(1);
    found->accept();
    QCOMPARE(inkOf(drawn(editor.look().icon, Qt::black, Qt::white)), QColor(Qt::darkCyan));
}

QTEST_MAIN(PillLooksTest)
#include "tst_pilllooks.moc"
