// Copied from tests/layout/tst_header_pill.cpp of mirante-core
// (https://github.com/rrgmc/mirante-core), and adapted. Copyright (c) 2026 Rangel Reale, MIT
// license: licenses/mirante-core.txt Tests of HeaderPill and HeaderRow: the parts of a cell header
// and the order in which they give way in a narrow cell.
#include "ui/layout/HeaderPill.h"

#include <QFontMetricsF>
#include <QPixmap>
#include <QTest>

using namespace highraven;

class TestHeaderPill : public QObject
{
    Q_OBJECT

private slots:
    void blankPartsTakeNoSpace();
    void shrinkOrder();
    void typePillKeepsItsIcon();
    void typeHues();
    void widthCoversFractionalText();
};

namespace
{

QIcon someIcon()
{
    QPixmap pixmap(16, 16);
    pixmap.fill(Qt::darkGray);
    return QIcon(pixmap);
}

struct Header {
    HeaderRow row;
    HeaderPill *type = new HeaderPill;
    HeaderPill *name = new HeaderPill;
    HeaderPill *place = new HeaderPill;

    Header()
    {
        type->setFill(HeaderPill::Fill::Type, QStringLiteral("sessions"));
        type->setIcon(someIcon());
        type->setText(QStringLiteral("MR"));
        name->setText(QStringLiteral("Sessions of one project"));
        place->setFill(HeaderPill::Fill::Neutral);
        place->setText(QStringLiteral("3 running, 2 waiting"));
        row.setParts({type, name, place});
        row.setShrinkOrder({place, name, type});
    }

    void setWidth(int width)
    {
        row.resize(width, row.sizeHint().height());
        row.refresh();
    }
};

} // namespace

void TestHeaderPill::blankPartsTakeNoSpace()
{
    Header header;
    const int full = header.row.sizeHint().width();
    header.place->clear();
    header.row.refresh();
    QVERIFY(header.row.sizeHint().width() < full);
    header.setWidth(full);
    QVERIFY(header.place->isHidden());
    QVERIFY(!header.name->isHidden());
}

// The place gives way first, then the name, then the type's label.
void TestHeaderPill::shrinkOrder()
{
    Header header;
    const int full = header.row.sizeHint().width();
    header.setWidth(full);
    QCOMPARE(header.place->width(), header.place->sizeHint().width());
    QCOMPARE(header.name->width(), header.name->sizeHint().width());

    header.setWidth(full - 20);
    QCOMPARE(header.place->width(), header.place->sizeHint().width() - 20);
    QCOMPARE(header.name->width(), header.name->sizeHint().width());
    QCOMPARE(header.type->width(), header.type->sizeHint().width());

    const int placeMinimum = header.place->minimumSizeHint().width();
    header.setWidth(full - (header.place->sizeHint().width() - placeMinimum) - 10);
    QCOMPARE(header.place->width(), placeMinimum);
    QCOMPARE(header.name->width(), header.name->sizeHint().width() - 10);
    QCOMPARE(header.type->width(), header.type->sizeHint().width());
}

void TestHeaderPill::typePillKeepsItsIcon()
{
    Header header;
    QCOMPARE(header.row.minimumSizeHint().width(), header.type->minimumSizeHint().width());
    QVERIFY(header.type->minimumSizeHint().width() > 0);
    QVERIFY(header.type->minimumSizeHint().width() < header.type->sizeHint().width());

    header.setWidth(header.type->minimumSizeHint().width());
    QCOMPARE(header.type->width(), header.type->minimumSizeHint().width());
    QCOMPARE(header.type->geometry().left(), 0);
}

void TestHeaderPill::typeHues()
{
    QCOMPARE(HeaderPill::typeHue(QStringLiteral("sessions")), 215);
    QCOMPARE(HeaderPill::typeHue(QStringLiteral("hours")), 185);
    const int other = HeaderPill::typeHue(QStringLiteral("timetrack"));
    QVERIFY(other >= 0 && other < 360);
    QCOMPARE(HeaderPill::typeHue(QStringLiteral("timetrack")), other);

    // A pill's colour differs from the header, and plain text has none.
    HeaderPill pill;
    QVERIFY(!pill.fillColour(pill.palette()).isValid());
    pill.setFill(HeaderPill::Fill::Type, QStringLiteral("hours"));
    QVERIFY(pill.fillColour(pill.palette()) != pill.palette().color(QPalette::Window));
}

// The width is never less than the text's fractional width, so a pill at its
// size hint shows the whole text instead of eliding it.
void TestHeaderPill::widthCoversFractionalText()
{
    for (const QString &text : {QStringLiteral("Waiting for an answer"), QStringLiteral("General"),
                                QStringLiteral("Backend"), QStringLiteral("MRs")}) {
        HeaderPill pill;
        pill.setText(text);
        QVERIFY(pill.sizeHint().width() >= QFontMetricsF(pill.font()).horizontalAdvance(text));
        QFont bold = pill.font();
        bold.setBold(true);
        pill.setFont(bold);
        QVERIFY(pill.sizeHint().width() >= QFontMetricsF(bold).horizontalAdvance(text));
    }
}

QTEST_MAIN(TestHeaderPill)
#include "tst_headerpill.moc"
