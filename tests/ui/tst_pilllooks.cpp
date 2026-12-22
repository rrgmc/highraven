#include "ui/rows/FieldPills.h"
#include "ui/rows/PartsWidget.h"
#include "ui/sessions/IconPicker.h"
#include "ui/sessions/PillLookDialog.h"
#include "ui/style/IconLibrary.h"

#include <QDialogButtonBox>
#include <QImage>
#include <QLineEdit>
#include <QListView>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QSet>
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

// The most opaque colour of the picture; clear when nothing is painted.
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
    void everyIconDraws();
    void everyIconStaysInItsBox();
    void searchFinds_data();
    void searchFinds();
    void searchPutsTheTitleFirst();
    void aLogoKeepsItsColour();
    void aPillShowsItsLook();
    void anIconAloneMakesTheColumnNarrow();
    void aNarrowPillStaysWholeWhenOthersAreCut();
    void thePickerGivesTheChosenIcon();
    void theDialogGivesTheLook();
    void theDialogWantsAShortText();
};

void PillLooksTest::everyIconDraws()
{
    QVERIFY(iconlibrary::all().size() > 5000);
    QSet<QString> ids;
    for (const iconlibrary::Icon &icon : iconlibrary::all()) {
        QVERIFY2(!ids.contains(icon.id), qPrintable(icon.id));
        ids.insert(icon.id);
        QVERIFY2(!icon.title.isEmpty(), qPrintable(icon.id));
        QVERIFY2(inkOf(drawn(icon.id, Qt::black, Qt::white)).alpha() > 0, qPrintable(icon.id));
    }
}

// The shapes of an icon are joined into one path, where a wrong move sends the next one off.
void PillLooksTest::everyIconStaysInItsBox()
{
    constexpr int box = 24;
    constexpr int around = 24;
    const QRect allowed = QRect(around, around, box, box).adjusted(-1, -1, 1, 1);
    for (const iconlibrary::Icon &icon : iconlibrary::all()) {
        QImage image(box + 2 * around, box + 2 * around, QImage::Format_ARGB32);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        iconlibrary::paint(painter, QRectF(around, around, box, box), icon.id, Qt::black,
                           Qt::white);
        painter.end();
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

void PillLooksTest::aLogoKeepsItsColour()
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

void PillLooksTest::theDialogGivesTheLook()
{
    const PillLook before{u"lucide:laptop"_s, PillLook::Shows::Icon, u"Lap"_s};
    PillLookDialog dialog(kLaptop, before);
    QCOMPARE(dialog.look(), before);
    const auto *preview = dialog.findChild<PartsWidget *>(u"preview"_s);
    QCOMPARE(preview->shown().parts.at(0).text, QString());

    dialog.findChild<QRadioButton *>(u"showsName"_s)->click();
    dialog.findChild<QPushButton *>(u"ownIcon"_s)->click();
    QVERIFY(dialog.look().isPlain());
    QVERIFY(preview->shown().parts.at(0).chosenIcon.isEmpty());
}

void PillLooksTest::theDialogWantsAShortText()
{
    PillLookDialog dialog(kLaptop, {});
    auto *ok = dialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
    QVERIFY(ok->isEnabled());
    dialog.findChild<QRadioButton *>(u"showsText"_s)->click();
    QVERIFY(!ok->isEnabled());
    QTest::keyClicks(dialog.findChild<QLineEdit *>(u"text"_s), u"Lap"_s);
    QVERIFY(ok->isEnabled());
    QCOMPARE(dialog.look(), (PillLook{{}, PillLook::Shows::Text, u"Lap"_s}));
}

QTEST_MAIN(PillLooksTest)
#include "tst_pilllooks.moc"
