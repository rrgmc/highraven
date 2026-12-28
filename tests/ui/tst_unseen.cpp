// A session with news that I have not seen: its badge in each layout, the words for it, and
// that its details count as a look at it after a second (docs/collector.md, "Seen and unseen").
#include "InMemorySessionPanelFixture.h"
#include "support/VirtualTime.h"
#include "ui/data/Texts.h"
#include "ui/panels/SessionDetailsPanel.h"
#include "ui/rows/PartsWidget.h"
#include "ui/rows/RowDelegate.h"
#include "ui/sessions/SelectionSeen.h"
#include "ui/sessions/SessionDetails.h"
#include "ui/sessions/SessionSide.h"

#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QSignalSpy>

#include <algorithm>
#include <chrono>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;

class UnseenTest : public InMemorySessionPanelFixture
{
    Q_OBJECT

public:
    static void initMain() { VirtualTime::installForGui(); }

private slots:
    void init()
    {
        setUp({});
        // As SettledNotices does in the app.
        connect(&live->data(), &CollectorData::sessionOpened, this, [this](const QString &session) {
            m_opened << session;
            live->data().client().send("POST", "/notices/handled", {{"session", session}}, this,
                                       {});
        });
    }
    void cleanup()
    {
        panel.reset(); // before the window that it is in
        m_window.reset();
        live.reset();
        m_opened.clear();
    }

    void theTitle_data()
    {
        QTest::addColumn<QString>("layout");
        QTest::addColumn<int>("width");
        const SessionLayoutSet builtIn;
        for (const SessionLayout &layout : builtIn.layouts()) {
            for (const int width : {1400, 420})
                QTest::addRow("%s, %d", qPrintable(layout.id), width) << layout.id << width;
        }
    }
    void theTitle()
    {
        QFETCH(QString, layout);
        QFETCH(int, width);
        start({{"group", QJsonArray()}, {"layout", layout}});
        Session session = live->data().find(three->key())->session;
        session.unseenSince = kNoTime;
        const RowDrawing seen = drawn(session, width);
        QCOMPARE(titleIn(seen, "Third").look, Look::Bold);
        QVERIFY(newsIn(seen).text.isEmpty());

        session.unseenSince = live->now() - 3min;
        const RowDrawing unseen = drawn(session, width);
        const RowPart badge = newsIn(unseen);
        QCOMPARE(badge.text, QStringLiteral("New"));
        QCOMPARE(badge.color, rowcolors::news);
        QCOMPARE(badge.toolTip, texts::unseen(session.unseenSince, live->data().asOf()));
        // Right after the title, which stays as it is, in a row that is as high.
        const RowPart title = titleIn(unseen, "Third");
        QCOMPARE(title.look, Look::Bold);
        QCOMPARE(title.toolTip, QStringLiteral("Third"));
        QCOMPARE(title.rect, titleIn(seen, "Third").rect);
        QCOMPARE(badge.rect.left(), title.rect.left() + title.rect.width() + RowLine::kGap);
        QCOMPARE(unseen.height, seen.height);
        QCOMPARE(unseen.edge, seen.edge);
        QCOMPARE(unseen.fill, seen.fill);
        QCOMPARE(unseen.isFaded, seen.isFaded);

        // A long title is cut before the badge.
        session.title = QStringLiteral("A title that is far too long for its line ").repeated(9);
        const RowDrawing longUnseen = drawn(session, width);
        const RowPart longBadge = newsIn(longUnseen);
        const QRect longTitle = titleIn(longUnseen, session.title).rect;
        QCOMPARE(longBadge.rect.width(), badge.rect.width());
        QCOMPARE(longBadge.rect.left(), longTitle.left() + longTitle.width() + RowLine::kGap);
        QCOMPARE(longUnseen.height, seen.height);
    }

    // The badge goes by the collector's field alone, and every title is bold.
    void whateverElseItIs()
    {
        start({{"group", QJsonArray()}});
        const auto hasBadge = [this](const Session &session) {
            const RowDrawing drawing = drawn(session, 1000);
            return titleIn(drawing, "Third").look == Look::Bold && !newsIn(drawing).text.isEmpty();
        };
        const Session before = live->data().find(three->key())->session;
        for (const bool isUnseen : {false, true}) {
            Session session = before;
            session.unseenSince = isUnseen ? live->now() - 3min : kNoTime;
            QCOMPARE(hasBadge(session), isUnseen);
            session.stale = true;
            QCOMPARE(hasBadge(session), isUnseen);
            session.state = SessionState::Ended;
            QCOMPARE(hasBadge(session), isUnseen);
            session.attention = SessionAttention{.level = "muted", .dimmed = true};
            QCOMPARE(hasBadge(session), isUnseen);
        }
        // Also where there is hardly room for anything.
        for (int width = 160; width < 420; width += 20) {
            Session session = before;
            session.title = QStringLiteral("A title that is too long for its line");
            session.unseenSince = live->now() - 3min;
            QCOMPARE(newsIn(drawn(session, width)).text, QStringLiteral("New"));
        }
    }

    // The highlight of the last active one is a color, which the badge leaves alone.
    void besideTheLastActiveOne()
    {
        start({{"group", QJsonArray()}});
        useRows(live->data(), {.highlight = RowsLook::Highlight::Stays});
        Session session = live->data().find(three->key())->session;
        session.lastEventAt = live->now();
        session.unseenSince = kNoTime;
        const RowDrawing seen = drawn(session, 1000);
        QVERIFY(seen.fill.isValid());
        QVERIFY(newsIn(seen).text.isEmpty());
        session.unseenSince = live->now();
        const RowDrawing unseen = drawn(session, 1000);
        QCOMPARE(unseen.fill, seen.fill);
        QCOMPARE(newsIn(unseen).text, QStringLiteral("New"));
    }

    void aBoldTextIsWider()
    {
        // With the font of the system. The one of the offscreen platform can have one weight only.
        start();
        QVERIFY(style().font(Look::Bold).weight() > style().font(Look::Strong).weight());
        QVERIFY(style().font(Look::Strong).weight() > style().font(Look::Plain).weight());
        const QString text = "Fix the login button";
        QCOMPARE(style().width(text, Look::Bold),
                 QFontMetrics(style().font(Look::Bold)).horizontalAdvance(text) + 1);
        QVERIFY(style().width(text, Look::Bold) >= style().width(text, Look::Plain));
    }

    // Another device looks at it, while its line shows here.
    void seenElsewhere()
    {
        start({{"group", QJsonArray()}});
        QVERIFY(live->data().find(one->key())->session.isUnseen()); // it asks something
        QVERIFY(!newsIn(arranged("First", 1000)).text.isEmpty());
        const QModelIndex index = indexOf(list(), "First");
        const QString words = "New since you last looked";
        QVERIFY(saidOf("First").contains(words));
        QSignalSpy changed(list()->model(), &QAbstractItemModel::dataChanged);
        live->board().handleNoticesOf(one->key());
        QVERIFY(!changed.isEmpty());
        QCOMPARE(changed.first().first().toModelIndex(), index);
        QVERIFY(newsIn(arranged("First", 1000)).text.isEmpty());
        QVERIFY(!saidOf("First").contains(words));
        QCOMPARE(live->data().find(one->key())->session.state, SessionState::NeedsInput);
        QCOMPARE(panel->counts(), QStringLiteral("3 · 1 needs input"));
    }

    void whatIsSaid()
    {
        start({{"group", QJsonArray()}});
        Session session = live->data().find(three->key())->session;
        session.unseenSince = kNoTime;
        live->data().put(session);
        const QString before = saidOf("Third");
        QVERIFY(before.startsWith("Third, "));
        session.unseenSince = live->now();
        live->data().put(session);
        QCOMPARE(saidOf("Third"), before + ", New since you last looked");
    }

    void theDetails()
    {
        start();
        Session session = live->data().find(three->key())->session;
        session.unseenSince = live->now() - 3min;
        const QString words = texts::unseen(session.unseenSince, live->data().asOf());
        SessionDetails *details = live->windows.open(three->key());
        QCOMPARE(m_opened, QStringList{three->key()});
        const auto *tags = details->findChild<PartsWidget *>("sessionTags");
        const auto inHeader = [&] {
            return std::ranges::any_of(tags->shown().parts, [&words](const RowPart &part) {
                return part.text == words && part.toolTip == words;
            });
        };
        const auto inFacts = [&] {
            const auto labels = details->findChildren<QLabel *>();
            return std::ranges::any_of(
                labels, [&words](const QLabel *label) { return label->text() == words; });
        };
        QVERIFY(!inHeader() && !inFacts());
        // Something new while they are open: that does not say that I look.
        live->data().put(session);
        QVERIFY(inHeader() && inFacts());
        m_time.advance(1min);
        QCOMPARE(m_opened.size(), 1);
        live->windows.open(three->key()); // brings it to the front
        QCOMPARE(m_opened.size(), 2);
    }

    // Each way to the window tells the collector.
    void theWindow()
    {
        start();
        QTest::mouseDClick(list()->viewport(), Qt::LeftButton, Qt::NoModifier,
                           middleOf(list(), "First"));
        QCOMPARE(m_opened, QStringList{one->key()});
        QTest::keyClick(list(), Qt::Key_Return);
        QCOMPARE(m_opened.size(), qsizetype(list()->currentIndex().isValid() ? 2 : 1));
        const auto opened = m_opened.size();
        QMenu menu;
        qobject_cast<SessionListPanel *>(panel.get())->fillMenu(&menu, indexOf(list(), "First"));
        actionOf(menu, "Details...")->trigger();
        QCOMPARE(m_opened.size(), opened + 1);
        live->windows.show(two->key()); // a notification
        QCOMPARE(m_opened.last(), two->key());
        QVERIFY(!live->data().find(one->key())->session.isUnseen());
    }

    void aSecondInThePanel()
    {
        startWithDetails();
        click("First");
        QCOMPARE(details()->session(), one->key());
        m_time.advance(SelectionSeen::kAfter - 1ms);
        QVERIFY(m_opened.isEmpty());
        QVERIFY(live->data().find(one->key())->session.isUnseen());
        m_time.advance(1ms);
        QCOMPARE(m_opened, QStringList{one->key()});
        QVERIFY(!live->data().find(one->key())->session.isUnseen());
        QVERIFY(newsIn(arranged("First", 1000)).text.isEmpty());

        // Once only, whatever comes while it stays there.
        live->setTime(live->now() + 1min);
        live->board().apply({one->turn(live->now() - 30s), one->question(live->now(), "And now?")});
        QVERIFY(live->data().find(one->key())->session.isUnseen());
        m_time.advance(1min);
        QCOMPARE(m_opened.size(), 1);
        // Until it is clicked again.
        click("First");
        m_time.advance(SelectionSeen::kAfter);
        QCOMPARE(m_opened.size(), 2);
        QVERIFY(!live->data().find(one->key())->session.isUnseen());
    }

    // The sessions that the keys pass by were not looked at.
    void theArrowKeys()
    {
        startWithDetails();
        click(titleAt(0));
        QStringList shown;
        for (int row = 1; row < list()->model()->rowCount(); ++row) {
            m_time.advance(SelectionSeen::kAfter - 1ms);
            QTest::keyClick(list(), Qt::Key_Down);
            shown << details()->session();
        }
        QCOMPARE(shown.size(), 2);
        QVERIFY(m_opened.isEmpty());
        // Back to one of them: its second starts again.
        m_time.advance(SelectionSeen::kAfter - 1ms);
        QTest::keyClick(list(), Qt::Key_Up);
        m_time.advance(SelectionSeen::kAfter - 1ms);
        QVERIFY(m_opened.isEmpty());
        m_time.advance(1ms);
        QCOMPARE(m_opened, QStringList{shown.at(0)});
    }

    // What was selected before the panel was there shows in it, and nobody has looked.
    void selectedBeforeThePanel()
    {
        startWithDetails(false);
        click("First");
        addDetails();
        QCOMPARE(details()->session(), one->key());
        m_time.advance(1min);
        QVERIFY(m_opened.isEmpty());
        click("First");
        m_time.advance(SelectionSeen::kAfter);
        QCOMPARE(m_opened, QStringList{one->key()});
    }

    void whileNobodySeesThePanel()
    {
        startWithDetails();
        // It is hidden within the second.
        click("First");
        m_time.advance(SelectionSeen::kAfter / 2);
        details()->hide();
        m_time.advance(1min);
        details()->show();
        QCOMPARE(details()->session(), one->key());
        m_time.advance(1min);
        QVERIFY(m_opened.isEmpty());
        // Selected while it is hidden.
        details()->hide();
        click("Second");
        details()->show();
        QCOMPARE(details()->session(), two->key());
        m_time.advance(1min);
        QVERIFY(m_opened.isEmpty());
        // The whole window goes.
        click("First");
        m_window->hide();
        m_time.advance(1min);
        m_window->show();
        m_time.advance(1min);
        QVERIFY(m_opened.isEmpty());
    }

    // The selection changes with the rows, and not by me.
    void theRowsChange()
    {
        startWithDetails();
        click("First");
        QTest::mouseClick(list()->viewport(), Qt::LeftButton, Qt::ControlModifier,
                          middleOf(list(), "Second"));
        m_time.advance(1min); // the first one stays there
        m_opened.clear();
        live->data().setArchived(QStringList{one->key()}, true);
        QCOMPARE(rowOf(list(), "First"), -1);
        QCOMPARE(details()->session(), two->key());
        m_time.advance(1min);
        QVERIFY(m_opened.isEmpty());

        // It leaves the list within its second.
        click("Third");
        m_time.advance(SelectionSeen::kAfter / 2);
        live->data().setArchived(QStringList{three->key()}, true);
        QCOMPARE(details()->session(), QString());
        m_time.advance(1min);
        QVERIFY(m_opened.isEmpty());
    }

    // The list's own details go by the same rules.
    void besideTheList_data()
    {
        QTest::addColumn<int>("width");
        QTest::newRow("beside it") << 1000;
        QTest::newRow("over it") << 500;
    }
    void besideTheList()
    {
        QFETCH(int, width);
        const bool isOver = width < 720;
        start({{"group", QJsonArray()}, {"details_beside", true}});
        panel->resize(width, 500);
        click("First");
        if (isOver)
            m_time.advance(std::chrono::milliseconds(QApplication::doubleClickInterval()));
        QCOMPARE(side()->session(), one->key());
        m_time.advance(SelectionSeen::kAfter - 1ms);
        QVERIFY(m_opened.isEmpty());
        m_time.advance(1ms);
        QCOMPARE(m_opened, QStringList{one->key()});
        m_time.advance(1min);
        QCOMPARE(m_opened.size(), 1);
        if (isOver)
            return;

        // The keys pass one by, and stop at the next.
        m_opened.clear();
        click(titleAt(0));
        for (int i = 0; i < 2; ++i) {
            m_time.advance(SelectionSeen::kAfter / 2);
            QTest::keyClick(list(), Qt::Key_Down);
        }
        m_time.advance(SelectionSeen::kAfter);
        QCOMPARE(m_opened, QStringList{side()->session()});
        // Closed within the second.
        click(titleAt(0));
        QTest::keyClick(list(), Qt::Key_Escape);
        QVERIFY(!side()->isOpen());
        m_time.advance(1min);
        QCOMPARE(m_opened.size(), 1);
        // Without details, a selection is no look.
        QTest::keyClick(list(), Qt::Key_Down);
        m_time.advance(1min);
        QCOMPARE(m_opened.size(), 1);
    }

private:
    // The list and the panel with the details in one window, as on a dashboard.
    void startWithDetails(bool hasDetails = true)
    {
        QVERIFY(live->connect());
        m_window = std::make_unique<QWidget>();
        m_window->resize(1500, 600);
        auto *row = new QHBoxLayout(m_window.get());
        panel = live->make("sessions", {{"group", QJsonArray()}});
        row->addWidget(panel.get(), 1);
        m_window->show();
        QVERIFY(waitForWindowExposed(m_window.get()));
        QCOMPARE(list()->model()->rowCount(), 3);
        if (hasDetails)
            addDetails();
    }
    void addDetails()
    {
        PanelWidget *made = live->make("details").release();
        m_window->layout()->addWidget(made);
        made->show();
        made->setDashboardPanels({{"list", "Sessions", panel.get()}, {"details", "", made}});
    }
    SessionDetailsPanel *details() const
    {
        return m_window->findChild<SessionDetailsPanel *>(Qt::FindDirectChildrenOnly);
    }
    SessionSide *side() const { return panel->findChild<SessionSide *>("sessionSide"); }
    QString titleAt(int row) const { return list()->model()->index(row, 0).data().toString(); }
    QString saidOf(const QString &title) const
    {
        return indexOf(list(), title).data(Qt::AccessibleTextRole).toString();
    }
    const RowDelegate &delegate() const
    {
        return *qobject_cast<RowDelegate *>(list()->itemDelegate());
    }
    const RowStyle &style() const { return delegate().styleOf(*list()); }
    RowDrawing arranged(const QString &title, int width) const
    {
        return delegate().arrange(indexOf(list(), title), width, width, style());
    }
    RowDrawing drawn(const Session &session, int width) const
    {
        live->data().put(session);
        return arranged(session.title, width);
    }
    static RowPart titleIn(const RowDrawing &drawing, const QString &title)
    {
        const auto found = std::ranges::find(drawing.parts, title, &RowPart::text);
        return found == drawing.parts.end() ? RowPart() : *found;
    }
    // The badge "New", the only solid one.
    static RowPart newsIn(const RowDrawing &drawing)
    {
        const auto found = std::ranges::find(drawing.parts, true, &RowPart::isSolid);
        return found == drawing.parts.end() ? RowPart() : *found;
    }

    VirtualTime &m_time = VirtualTime::get();
    std::unique_ptr<QWidget> m_window;
    QStringList m_opened;
};

QTEST_MAIN(UnseenTest)
#include "tst_unseen.moc"
