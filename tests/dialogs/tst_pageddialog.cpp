// The window of the settings: a list of pages, and cards with "More options" below them.
#include "dialogs/PagedDialog.h"
#include "dialogs/SettingsPage.h"
#include "support/Wait.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QListWidget>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QToolButton>
#include <QWindow>

using namespace highraven;
using namespace Qt::StringLiterals;

class PagedDialogTest : public QObject
{
    Q_OBJECT

private slots:
    void listOfPages()
    {
        PagedDialog dialog;
        dialog.addHeading(u"Here"_s);
        dialog.addPage(u"first"_s, u"First"_s)->addCard()->addSwitch(u"a"_s, u"A"_s);
        dialog.addHeading(u"Everywhere"_s);
        auto *field = new QLineEdit;
        dialog.addPage(u"second"_s, u"Second"_s)->addCard()->addRow(u"B"_s, field);
        dialog.show();
        QCOMPARE(dialog.currentPage(), u"first"_s);
        // The arrow keys pass over a heading.
        auto *list = dialog.findChild<QListWidget *>(u"pageList"_s);
        QTest::keyClick(list, Qt::Key_Down);
        QCOMPARE(dialog.currentPage(), u"second"_s);
        QVERIFY(field->isVisible());
        QTest::keyClick(list, Qt::Key_Up);
        QCOMPARE(dialog.currentPage(), u"first"_s);
        dialog.showPage(u"second"_s);
        QCOMPARE(list->currentItem()->text(), u"Second"_s);
        dialog.showPage(u"none"_s);
        QCOMPARE(dialog.currentPage(), u"second"_s);
    }

    void saysWhatIsChangedOutOfSight()
    {
        SettingsPage page;
        page.addCard()->addSwitch(u"a"_s, u"A"_s);
        QVERIFY(!page.findChild<QToolButton *>(u"more"_s));
        QCheckBox *hidden = page.addMore(u"Rare"_s)->addSwitch(u"b"_s, u"B"_s);
        page.addChange([hidden] { return hidden->isChecked(); });
        page.countChanges();
        page.show();
        auto *more = page.findChild<QToolButton *>(u"more"_s);
        QVERIFY(!hidden->isVisible());
        QCOMPARE(more->text(), u"More options"_s);
        more->click();
        QVERIFY(hidden->isVisible());
        hidden->setChecked(true);
        more->click();
        QVERIFY(!hidden->isVisible());
        QCOMPARE(more->text(), u"More options (1 changed)"_s);
    }

    void goesToAField()
    {
        PagedDialog dialog;
        dialog.addPage(u"first"_s, u"First"_s)->addCard()->addSwitch(u"a"_s, u"A"_s);
        SettingsPage *page = dialog.addPage(u"second"_s, u"Second"_s);
        for (int i = 0; i < 40; ++i)
            page->addCard()->addSwitch(u"b"_s, u"B"_s);
        auto *field = new QLineEdit;
        page->addMore()->addRow(u"C"_s, field);
        dialog.show();
        dialog.showField(field);
        QCOMPARE(dialog.currentPage(), u"second"_s);
        QVERIFY(page->isMoreOpen());
        const auto *scroll = dialog.findChild<QScrollArea *>(u"second"_s);
        QVERIFY(scroll->viewport()->rect().contains(
            field->mapTo(scroll->viewport(), field->rect().center())));
        QCOMPARE(dialog.focusWidget(), field);
    }

    // The wheel scrolls the page, also over a field.
    void wheelOverAField()
    {
        PagedDialog dialog;
        SettingsPage *page = dialog.addPage(u"first"_s, u"First"_s);
        auto *number = new QSpinBox;
        number->setValue(5);
        page->addCard()->addRow(u"A"_s, number);
        for (int i = 0; i < 40; ++i)
            page->addCard()->addSwitch(u"b"_s, u"B"_s);
        dialog.show();
        const QScrollBar *bar = dialog.findChild<QScrollArea *>(u"first"_s)->verticalScrollBar();
        QTRY_VERIFY(bar->maximum() > 0); // laid out
        const QPoint at = number->mapTo(&dialog, number->rect().center());
        // As the system sends it: only then does it go on to the parents.
        QTest::wheelEvent(dialog.windowHandle(), at, {0, -120});
        QTRY_VERIFY(bar->value() > 0);
        QCOMPARE(number->value(), 5);
    }

    // A row that hides takes its line with it, and a card without a row its heading.
    void hiddenRows()
    {
        SettingsPage page;
        SettingsCard *card = page.addCard(u"Card"_s);
        QCheckBox *first = card->addSwitch(u"a"_s, u"A"_s);
        QComboBox *second = card->addChoice(u"b"_s, u"B"_s);
        page.show();
        const int both = card->sizeHint().height();
        QVERIFY(card->isVisible());
        card->setRowVisible(first, false);
        QVERIFY(!first->isVisible() && second->isVisible());
        QTRY_VERIFY(card->sizeHint().height() < both);
        card->setRowVisible(second, false);
        QVERIFY(!card->isVisible());
        first->show();
        QVERIFY(card->isVisible() && first->isVisible() && !second->isVisible());
    }
};

QTEST_MAIN(PagedDialogTest)
#include "tst_pageddialog.moc"
