#include "support/Wait.h"
#include "ui/style/CommandButton.h"

#include <QImage>
#include <QMenu>
#include <QSignalSpy>
#include <QStyle>
#include <QStyleFactory>

#include <memory>

using namespace highraven;
using namespace highraven::testing;

// A command with a menu beside it, in every style of this system.
class CommandButtonTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase_data()
    {
        QTest::addColumn<QString>("base");
        for (const QString &key : QStyleFactory::keys())
            QTest::newRow(qPrintable(key)) << key;
    }

    void init()
    {
        QFETCH_GLOBAL(QString, base);
        m_style.reset(QStyleFactory::create(base));
        m_button = std::make_unique<CommandButton>(CommandButton::Kind::Primary);
        m_button->setStyle(m_style.get());
        m_button->setText("Open");
        m_menu = std::make_unique<QMenu>();
        m_menu->addAction("Open Here");
        m_button->setMenu(m_menu.get());
        m_button->setPopupMode(QToolButton::MenuButtonPopup);
        m_button->resize(m_button->sizeHint());
    }

    void cleanup()
    {
        m_button.reset();
        m_menu.reset();
        m_style.reset();
    }

    // With room on both sides of it, so that no edge cuts it.
    void theArrowIsWhole()
    {
        const QRect part = m_button->menuPart();
        QCOMPARE(part.right(), m_button->rect().right());
        QImage image(m_button->size(), QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::white);
        m_button->render(&image);

        const int top = part.center().y() - 3;
        const QColor fill = image.pixelColor(part.left() + 3, top);
        int first = -1;
        int last = -1;
        for (int x = part.left() + 3; x < part.right(); ++x) {
            for (int y = top; y <= top + 6; ++y) {
                if (image.pixelColor(x, y) == fill)
                    continue;
                first = first < 0 ? x : first;
                last = x;
            }
        }
        QVERIFY(first >= 0);
        QVERIFY2(last - first >= 6, qPrintable(QString::number(last - first)));
        QVERIFY(first - part.left() > 5);
        QVERIFY(part.right() - last > 5);
    }

    // All of its part opens the menu, and the rest is the command.
    void aClickOpensWhatItIsOn()
    {
        QSignalSpy clicked(m_button.get(), &QToolButton::clicked);
        QSignalSpy opened(m_menu.get(), &QMenu::aboutToShow);
        connect(m_menu.get(), &QMenu::aboutToShow, m_menu.get(), &QWidget::close,
                Qt::QueuedConnection);
        m_button->show();
        QVERIFY(waitForWindowExposed(m_button.get()));

        const QRect part = m_button->menuPart();
        for (const int x : {part.left() + 1, part.center().x(), part.right() - 1}) {
            opened.clear();
            QTest::mouseClick(m_button.get(), Qt::LeftButton, {}, {x, part.center().y()});
            QCOMPARE(opened.count(), 1);
            QCOMPARE(clicked.count(), 0);
        }
        opened.clear();
        QTest::mouseClick(m_button.get(), Qt::LeftButton, {}, {part.left() - 2, part.center().y()});
        QCOMPARE(opened.count(), 0);
        QCOMPARE(clicked.count(), 1);
    }

    void withoutAMenuItIsAllTheCommand()
    {
        m_button->setMenu(nullptr);
        QVERIFY(m_button->menuPart().isEmpty());
    }

private:
    std::unique_ptr<QStyle> m_style;
    std::unique_ptr<QMenu> m_menu;
    std::unique_ptr<CommandButton> m_button;
};

QTEST_MAIN(CommandButtonTest)
#include "tst_commandbutton.moc"
