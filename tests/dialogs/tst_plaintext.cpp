// Text from other computers in the places where Qt looks for HTML.
#include "dialogs/PlainText.h"
#include "support/ShownText.h"

#include <QLabel>
#include <QMessageBox>
#include <QTest>

#include <algorithm>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;

class PlainTextTest : public QObject
{
    Q_OBJECT

private slots:
    void showsTheSameCharacters_data();
    void showsTheSameCharacters();
    void leavesOrdinaryTextAlone_data();
    void leavesOrdinaryTextAlone();
    void informativeText();
};

void PlainTextTest::showsTheSameCharacters_data()
{
    QTest::addColumn<QString>("text");
    QTest::newRow("image") << u"<img src=\"//server.invalid/x\">"_s;
    QTest::newRow("image in a sentence") << u"Home <img src='//server.invalid/x'> and more"_s;
    QTest::newRow("several lines") << u"<b>Collector</b>: Home\nConnected\n\n192.0.2.7\n"_s;
    QTest::newRow("line break first") << u"\n\n<b>x</b>"_s;
    QTest::newRow("spaces") << u"  <i>a</i>   b    c  "_s;
    QTest::newRow("less and more") << u"a < b > c"_s; // Qt sees a <b> in it
    QTest::newRow("tab") << u"<i>a</i>\tb"_s;
    QTest::newRow("entity") << u"&lt;b&gt; &amp; &quot;"_s;
    QTest::newRow("entity in markup") << u"<b>a &amp; b</b>"_s;
    QTest::newRow("whole page") << u"<!DOCTYPE html><html><body><p>x</p></body></html>"_s;
    QTest::newRow("own markup") << dialogs::plainToolTip(u"<b>x</b>"_s);
}

void PlainTextTest::showsTheSameCharacters()
{
    QFETCH(const QString, text);
    QVERIFY(Qt::mightBeRichText(text)); // or it would say nothing
    const QString safe = dialogs::plainToolTip(text);
    QVERIFY(Qt::mightBeRichText(safe)); // or the reader would see the markup
    QCOMPARE(shownBy(safe), text);
}

void PlainTextTest::leavesOrdinaryTextAlone_data()
{
    QTest::addColumn<QString>("text");
    QTest::newRow("empty") << QString();
    QTest::newRow("name") << u"Home"_s;
    QTest::newRow("less than") << u"a < b"_s;
    QTest::newRow("ampersand") << u"this & that &amp;"_s;
    QTest::newRow("lines and spaces") << u"one\n  two   three\n"_s;
    // Qt looks at the first line only.
    QTest::newRow("markup in the second line") << u"one\n<b>two</b>"_s;
}

void PlainTextTest::leavesOrdinaryTextAlone()
{
    QFETCH(const QString, text);
    QCOMPARE(dialogs::plainToolTip(text), text);
    QCOMPARE(shownBy(text), text);
}

// The informative text has a label of its own, and the questions rely on this to cover it too.
void PlainTextTest::informativeText()
{
    const QString text = u"It stays at <img src=\"//server.invalid/x\">."_s;
    for (const bool isFormatFirst : {true, false}) {
        QMessageBox box(QMessageBox::Question, u"Title"_s, u"Question"_s, QMessageBox::Ok);
        if (isFormatFirst)
            box.setTextFormat(Qt::PlainText);
        box.setInformativeText(text);
        if (!isFormatFirst)
            box.setTextFormat(Qt::PlainText);
        const auto labels = box.findChildren<QLabel *>();
        const auto label = std::ranges::find(labels, text, &QLabel::text);
        QVERIFY(label != labels.end());
        QCOMPARE((*label)->textFormat(), Qt::PlainText);
    }
}

QTEST_MAIN(PlainTextTest)
#include "tst_plaintext.moc"
