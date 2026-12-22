#include "qrcode/QrCode.h"

#include <QTest>

#include <algorithm>
#include <cstdlib>

using namespace highraven;
using namespace Qt::StringLiterals;

// The squares, and how a terminal shows them. That the library makes codes that can be read was
// checked with decoders of others (docs/platforms.md, "QR codes").
class QrCodeTest : public QObject
{
    Q_OBJECT

private slots:
    void hasItsThreeCorners();
    void growsWithTheText();
    void drawsForATerminal();
};

void QrCodeTest::hasItsThreeCorners()
{
    const auto code = QrCode::of("hello");
    QVERIFY(code);
    QCOMPARE(code->size(), 21); // the smallest there is
    QCOMPARE(code->fullSize(), 29);
    const auto isCorner = [&code](int left, int top) {
        for (int y = 0; y < 7; ++y) {
            for (int x = 0; x < 7; ++x) {
                const int ring = std::max(std::abs(x - 3), std::abs(y - 3));
                if (code->isDark(left + x, top + y) != (ring != 2))
                    return false;
            }
        }
        return true;
    };
    QVERIFY(isCorner(0, 0));
    QVERIFY(isCorner(14, 0));
    QVERIFY(isCorner(0, 14));
    QVERIFY(!isCorner(14, 14));
    QVERIFY(!code->isDark(-1, 0) && !code->isDark(0, -1));
    QVERIFY(!code->isDark(21, 0) && !code->isDark(0, 21));
}

void QrCodeTest::growsWithTheText()
{
    QCOMPARE(QrCode::of(QByteArray(192, 'x'))->size(), 49);
    QCOMPARE(QrCode::of(QByteArray(193, 'x'))->size(), 53);
    QCOMPARE(QrCode::of(QByteArray(2953, 'x'))->size(), 177);
    QVERIFY(!QrCode::of(QByteArray(2954, 'x')));
}

void QrCodeTest::drawsForATerminal()
{
    const auto code = QrCode::of("hello");
    const QStringList lines = code->terminalLines();
    QCOMPARE(lines.size(), 15);
    const QString begin = u"\x1b[38;5;16;48;5;231m"_s; // black on white, whatever the theme
    const QString end = u"\x1b[0m"_s;
    for (int row = 0; row < lines.size(); ++row) {
        const QString &line = lines.at(row);
        QVERIFY(line.startsWith(begin) && line.endsWith(end));
        const QString squares = line.sliced(begin.size()).chopped(end.size());
        QCOMPARE(squares.size(), code->fullSize());
        for (int column = 0; column < squares.size(); ++column) {
            const char16_t c = squares.at(column).unicode();
            const int x = column - QrCode::kMargin;
            const int y = 2 * row - QrCode::kMargin;
            QCOMPARE(c == u'\u2588' || c == u'\u2580', code->isDark(x, y));
            QCOMPARE(c == u'\u2588' || c == u'\u2584', code->isDark(x, y + 1));
        }
    }
}

QTEST_GUILESS_MAIN(QrCodeTest)
#include "tst_qrcode.moc"
