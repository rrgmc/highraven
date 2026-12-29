// One choice of a few, side by side.
#include "dialogs/ChoiceBar.h"
#include "support/Wait.h"

#include <QRadioButton>
#include <QSignalSpy>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;

class ChoiceBarTest : public QObject
{
    Q_OBJECT

private slots:
    void hasOneChoice();
    void goesByTheKeyboard();
    void fitsWhereThereIsLittleRoom();

private:
    static void fill(ChoiceBar &bar)
    {
        bar.addChoice(u"One under the other"_s, 0);
        bar.addChoice(u"Side by side"_s, 4);
        bar.addChoice(u"Each in a tab"_s, 7);
    }
};

void ChoiceBarTest::hasOneChoice()
{
    ChoiceBar bar;
    fill(bar);
    QCOMPARE(bar.current(), 0);
    const QSignalSpy changed(&bar, &ChoiceBar::currentChanged);
    bar.setCurrent(7);
    QCOMPARE(bar.current(), 7);
    bar.setCurrent(5); // there is none
    QCOMPARE(bar.current(), 7);
    const auto parts = bar.findChildren<QRadioButton *>();
    QCOMPARE(parts.size(), 3);
    // Anywhere on it counts, and a second click takes nothing back.
    bar.resize(bar.sizeHint());
    bar.show();
    for (int i = 0; i < 2; ++i)
        QTest::mouseClick(parts.at(1), Qt::LeftButton, Qt::NoModifier,
                          parts.at(1)->rect().bottomRight() - QPoint(1, 1));
    QCOMPARE(bar.current(), 4);
    QCOMPARE(changed.count(), 2);
    QCOMPARE(changed.last().first().toInt(), 4);
}

void ChoiceBarTest::goesByTheKeyboard()
{
    ChoiceBar bar;
    fill(bar);
    bar.show();
    QVERIFY(waitForWindowActive(&bar));
    const auto parts = bar.findChildren<QRadioButton *>();
    bar.setFocus();
    QVERIFY(parts.at(0)->hasFocus()); // the chosen one
    QTest::keyClick(parts.at(0), Qt::Key_Right);
    QCOMPARE(bar.current(), 4);
    QVERIFY(parts.at(1)->hasFocus());
}

// All parts stay in sight, next to each other.
void ChoiceBarTest::fitsWhereThereIsLittleRoom()
{
    ChoiceBar bar;
    fill(bar);
    bar.show();
    const auto parts = bar.findChildren<QRadioButton *>();
    for (const int width : {bar.sizeHint().width() + 200, bar.sizeHint().width() * 2 / 3}) {
        bar.resize(width, bar.sizeHint().height());
        QCOMPARE(bar.width(), width);
        QCoreApplication::sendPostedEvents(&bar, QEvent::LayoutRequest);
        QVERIFY(parts.at(0)->x() < 4);
        for (int i = 1; i < 3; ++i)
            QVERIFY(parts.at(i)->x() > parts.at(i - 1)->geometry().right());
        QVERIFY(parts.at(2)->geometry().right() < width);
        QVERIFY(parts.at(2)->width() <= parts.at(2)->sizeHint().width());
    }
}

QTEST_MAIN(ChoiceBarTest)
#include "tst_choicebar.moc"
