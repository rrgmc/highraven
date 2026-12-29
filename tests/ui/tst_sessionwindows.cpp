// Activity, Hours, the details windows and the button of the collector, over a board in memory.
#include "../collector/FakeForges.h"
#include "InMemoryPanels.h"
#include "UrlSink.h"
#include "platform/gui/Desktop.h"
#include "samples/SampleSessions.h"
#include "ui/AppToolBar.h"
#include "ui/Banner.h"
#include "ui/CollectorButton.h"
#include "ui/MainWindow.h"
#include "ui/NotificationsButton.h"
#include "ui/data/ActivityModel.h"
#include "ui/data/HoursModel.h"
#include "ui/data/Texts.h"
#include "ui/layout/CellFrame.h"
#include "ui/layout/LockState.h"
#include "ui/panels/SessionListPanel.h"
#include "ui/rows/NoticePicture.h"
#include "ui/rows/PartsWidget.h"
#include "ui/rows/RowDelegate.h"
#include "ui/rows/TimelineDelegate.h"
#include "ui/sessions/SessionDetails.h"
#include "ui/style/MessageView.h"

#include <QCalendarWidget>
#include <QHash>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QToolButton>

#include <algorithm>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;

namespace
{

// Answers the question that comes next, whether to show another collector, which exec() waits for.
void answerNext(bool yes)
{
    onDialogShown(QStringLiteral("confirmOther"), [yes](QWidget *widget) {
        auto *box = qobject_cast<QMessageBox *>(widget);
        QVERIFY(box);
        for (QAbstractButton *button : box->buttons()) {
            if ((box->buttonRole(button) == QMessageBox::AcceptRole) == yes) {
                button->click();
                return;
            }
        }
    });
}

} // namespace

class SessionWindowsTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QApplication::setStyle(new AppStyle); }

    void init()
    {
        live = std::make_unique<InMemoryPanels>();
        live->board().apply(samples::events(live->now()));
        for (const QString &account : samples::kAccounts)
            live->board().setAccountName(account, account);
        live->board().tick();
    }

    void cleanup()
    {
        panel.reset();
        live.reset();
    }

    void activityInPages_data()
    {
        QTest::addColumn<bool>("isNewDay");
        QTest::newRow("at any time") << false;
        QTest::newRow("just after midnight") << true;
    }

    // It loads the next page as the view comes to the end.
    void activityInPages()
    {
        QFETCH(bool, isNewDay);
        if (isNewDay) {
            live = std::make_unique<InMemoryPanels>();
            live->setTime(Time(
                std::chrono::milliseconds(QDate::currentDate().startOfDay().toMSecsSinceEpoch())));
        }
        live->board().apply(samples::manyEvents(100, live->now()));
        start("activity");
        RowListView *list = this->list("activityList");
        QTRY_VERIFY(list->model()->rowCount() > 1);
        const int first = list->model()->rowCount();
        QVERIFY(first <= ActivityLoader::kPageSize + 3); // and the headings of the days
        QTRY_VERIFY_WITH_TIMEOUT(scrollToEnd(list), 15000);
        QVERIFY(list->model()->rowCount() > first);

        // Something new comes at the top, and the view stays where it is.
        const int rows = list->model()->rowCount();
        const QString last = keyOf(list, rows - 1);
        Script fresh("fresh");
        live->setTime(live->now() + 1s); // later than the notices
        live->board().apply({fresh.start(live->now())});
        // The first of a day comes with the day's heading.
        const auto *model = qobject_cast<ActivityModel *>(list->model());
        QTRY_VERIFY(model->at(1) && model->at(1)->entry.sessionId == fresh.key());
        const int end = model->rowCount() - 1;
        QVERIFY(end == rows || end == rows + 1);
        if (isNewDay)
            QCOMPARE(end, rows + 1);
        QCOMPARE(keyOf(list, end), last);
        QVERIFY(list->visualRect(model->index(end, 0)).intersects(list->viewport()->rect()));
    }

    void activityOpensItsSession()
    {
        start("activity");
        RowListView *list = this->list("activityList");
        QTRY_VERIFY(list->model()->rowCount() > 1);
        const auto *model = qobject_cast<ActivityModel *>(list->model());
        const QPoint at = list->visualRect(model->index(1, 0)).center();
        QTest::mouseDClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, at);
        auto *details = qobject_cast<SessionDetails *>(windowNamed("sessionDetails"));
        QVERIFY(details);
        QCOMPARE(details->session(), model->at(model->index(1, 0))->entry.sessionId);
        details->close();
        // The heading of the day opens nothing.
        QTest::mouseDClick(list->viewport(), Qt::LeftButton, Qt::NoModifier,
                           list->visualRect(model->index(0, 0)).center());
        QVERIFY(!windowNamed("sessionDetails"));
    }

    void middleClickOpensTheApp_data()
    {
        QTest::addColumn<QString>("type");
        QTest::addColumn<QString>("name");
        QTest::newRow("activity") << "activity" << "activityList";
        QTest::newRow("notifications") << "notifications" << "notificationList";
        QTest::newRow("hours") << "hours" << "hoursList";
    }

    void middleClickOpensTheApp()
    {
        QFETCH(QString, type);
        QFETCH(QString, name);
        Script shop("told");
        Event question = shop.ask(live->now() - 2min, "Merge?");
        question.open = OpenLinks{
            "https://claude.ai/code/session_01AB", "claude://claude.ai/code/session_01AB", {}};
        // With some work before it, or the hours leave it out.
        live->board().apply(
            {shop.start(live->now() - 5min), shop.turn(live->now() - 4min), question});
        live->board().tick();
        start(type);
        RowListView *list = this->list(qPrintable(name));
        const auto sessionAt = [list](int row) {
            if (const auto *hours = qobject_cast<HoursModel *>(list->model()))
                return hours->at(hours->index(row, 0))->sessionId;
            const ActivityRow *its = qobject_cast<ActivityModel *>(list->model())->at(row);
            return its->isDay() ? QString() : its->entry.sessionId;
        };
        const auto find = [&] {
            for (int row = 0; row < list->model()->rowCount(); ++row) {
                if (sessionAt(row) == shop.key())
                    return row;
            }
            return -1;
        };
        QTRY_VERIFY(find() > 0);
        UrlSink sink;
        const auto middle = [list](int row, Qt::KeyboardModifiers modifiers) {
            const QModelIndex index = list->model()->index(row, 0);
            list->scrollTo(index);
            QTest::mouseClick(list->viewport(), Qt::MiddleButton, modifiers,
                              list->visualRect(index).center());
        };
        middle(0, Qt::ShiftModifier); // a heading
        QVERIFY(sink.opened.isEmpty());
        middle(find(), Qt::NoModifier);
        QCOMPARE(sink.opened, desktop::hasProgramFor("claude") ? QUrl(question.open->app) : QUrl());
        middle(find(), Qt::ShiftModifier);
        QCOMPARE(sink.opened, QUrl(question.open->web));
        QVERIFY(!windowNamed("sessionDetails"));
    }

    // The last notices, the newest first, with what was asked.
    void notifications()
    {
        Script shop("told");
        live->board().apply(
            {shop.start(live->now() - 3min), shop.ask(live->now() - 2min, "Merge?")});
        live->board().tick();
        start("notifications");
        RowListView *list = this->list("notificationList");
        const auto *model = qobject_cast<ActivityModel *>(list->model());
        QTRY_VERIFY(model->rowCount() > 1);
        int row = -1;
        for (int i = 0; i < model->rowCount(); ++i) {
            const ActivityRow *its = model->at(i);
            if (its->isDay())
                continue;
            QCOMPARE(its->entry.kind, ActivityKind::Notice);
            if (its->entry.sessionId == shop.key())
                row = i;
        }
        QVERIFY(row > 0);
        const QModelIndex index = model->index(row, 0);
        QCOMPARE(model->at(row)->entry.question, QStringLiteral("Merge?"));
        QVERIFY(index.data().toString().endsWith("Needs input: Merge?"));

        const auto *delegate = qobject_cast<RowDelegate *>(list->itemDelegate());
        // The picture that the notification had, which goes with the look of the project.
        const auto picture = [&] {
            const RowDrawing drawing = delegate->arrange(index, 400, 400, delegate->styleOf(*list));
            for (const RowPart &part : drawing.parts) {
                if (part.kind == RowPart::Kind::Picture)
                    return part.picture.pixmap(NoticePicture::kSide).toImage();
            }
            return QImage();
        };
        const auto drawn = [&] {
            Notice notice;
            notice.kind = "needs_input";
            notice.project = model->at(row)->entry.project;
            return QPixmap::fromImage(NoticePicture::draw(notice, live->data().looks())).toImage();
        };
        const QImage plain = picture();
        QVERIFY(!plain.isNull());
        QCOMPARE(plain, drawn());
        live->board().setLook({"project",
                               model->at(row)->entry.project,
                               {"lucide:store", PillLook::Shows::Name, {}}});
        QTRY_VERIFY(!live->data().looks().isEmpty());
        QVERIFY(picture() != plain);
        QCOMPARE(picture(), drawn());

        // Where a badge leaves the title too little, the picture says it.
        for (const int width : {300, 400, 1600}) {
            QStringList texts;
            QStringList toolTips;
            const RowDrawing drawing =
                delegate->arrange(index, width, width, delegate->styleOf(*list));
            for (const RowPart &part : drawing.parts) {
                texts << part.text;
                toolTips << part.toolTip;
            }
            QVERIFY2(toolTips.contains("Needs input"), qPrintable(toolTips.join(u'|')));
            QVERIFY2(texts.contains("Needs input") || width < 400, qPrintable(texts.join(u'|')));
            QVERIFY2(texts.contains("Merge?"), qPrintable(texts.join(u'|')));
        }

        QTest::mouseDClick(list->viewport(), Qt::LeftButton, Qt::NoModifier,
                           list->visualRect(index).center());
        auto *details = qobject_cast<SessionDetails *>(windowNamed("sessionDetails"));
        QVERIFY(details);
        QCOMPARE(details->session(), shop.key());

        // Its timeline has what was asked too.
        const auto *timeline = details->findChild<RowListView *>("timeline");
        const auto *line = qobject_cast<RowDelegate *>(timeline->itemDelegate());
        QTRY_VERIFY(timeline->model()->rowCount() > 2);
        QStringList texts;
        for (int i = 0; i < timeline->model()->rowCount(); ++i) {
            const RowDrawing drawing =
                line->arrange(timeline->model()->index(i, 0), 900, 900, line->styleOf(*timeline));
            for (const RowPart &part : drawing.parts)
                texts << part.text;
        }
        QVERIFY2(texts.contains("Asked: Merge?"), qPrintable(texts.join(u'|')));
        details->close();
    }

    void noNotifications()
    {
        live = std::make_unique<InMemoryPanels>();
        Script shop("quiet");
        live->board().apply({shop.start(live->now() - 1min)});
        start("notifications");
        QTRY_VERIFY(panel->findChild<QWidget *>("emptyPanel"));
        const auto says = [this](const QString &text) {
            for (const QLabel *label : panel->findChildren<QLabel *>()) {
                if (label->text() == text)
                    return true;
            }
            return false;
        };
        QTRY_VERIFY(says("No notifications yet"));
    }

    void columns_data()
    {
        QTest::addColumn<QString>("type");
        QTest::addColumn<QString>("name");
        QTest::addColumn<QStringList>("fields");
        QTest::newRow("activity") << "activity" << "activityList"
                                  << QStringList{"Project", "Machine", "Account"};
        QTest::newRow("notifications") << "notifications" << "notificationList"
                                       << QStringList{"Project", "Machine", "Account"};
        // The digest says nothing of the account.
        QTest::newRow("hours") << "hours" << "hoursList" << QStringList{"Project", "Machine"};
    }

    // A line has no pills, and is as high at every width. Its columns are at the same place in
    // each, and the project's is the last to go.
    void columns()
    {
        QFETCH(QString, type);
        QFETCH(QString, name);
        QFETCH(QStringList, fields);
        start(type);
        const RowListView *view = list(qPrintable(name));
        QTRY_VERIFY(view->model()->rowCount() > 1);
        const auto *delegate = qobject_cast<RowDelegate *>(view->itemDelegate());
        const RowStyle &style = delegate->styleOf(*view);
        for (const bool isAll : {false, true}) {
            if (isAll)
                panel->setSettings({{"columns", QJsonArray{"machine", "account"}}});
            const QStringList asked = isAll ? fields : fields.first(1);
            for (const int width : {120, 200, 300, 400, 479, 480, 559, 560, 700, 1600}) {
                int lines = 0;
                QHash<QString, int> places;
                for (int row = 0; row < view->model()->rowCount(); ++row) {
                    const QModelIndex index = view->model()->index(row, 0);
                    const RowDrawing drawing = delegate->arrange(index, width, width, style);
                    QCOMPARE(drawing.height, delegate->heightOf(index, width, style));
                    QCOMPARE(drawing.height, delegate->heightOf(index, 1600, style));
                    QStringList shown;
                    bool hasTitle = false;
                    for (const RowPart &part : drawing.parts) {
                        QVERIFY(part.rect.left() >= 0 && part.rect.right() < width);
                        QVERIFY(part.rect.bottom() < drawing.height);
                        QVERIFY(part.kind != RowPart::Kind::Pill);
                        const bool isTitle =
                            part.toolTip.contains(u'\n') &&
                            (part.look == Look::Strong || part.look == Look::Plain);
                        hasTitle = hasTitle || isTitle;
                        const QString field = part.toolTip.section(u':', 0, 0);
                        if (isTitle || part.look != Look::SmallDim || !fields.contains(field))
                            continue;
                        shown.prepend(field); // they are placed from the right
                        QCOMPARE(places.value(field, part.rect.left()), part.rect.left());
                        places.insert(field, part.rect.left());
                    }
                    if (drawing.isHeading) {
                        QVERIFY(shown.isEmpty());
                        continue;
                    }
                    ++lines;
                    QVERIFY2(hasTitle || width < 200, qPrintable(QString::number(width)));
                    for (const QString &field : shown)
                        QVERIFY(asked.contains(field));
                    if (width == 1600)
                        QCOMPARE(shown, asked);
                    if (width <= 200)
                        QVERIFY(shown.isEmpty());
                }
                QVERIFY(lines > 0);
            }
        }
    }

    void hoursOfOtherDays()
    {
        start("hours");
        const auto *model = qobject_cast<HoursModel *>(list("hoursList")->model());
        QTRY_VERIFY(model->isLoaded());
        const auto button = [this](const char *name) {
            return panel->findChild<QToolButton *>(name);
        };
        QCOMPARE(button("chooseDay")->text(), QStringLiteral("Today"));
        QVERIFY(!button("nextDay")->isEnabled());
        QVERIFY(button("today")->isHidden());
        QVERIFY(panel->findChild<QLabel *>("dayWorked")->text().endsWith(" worked"));

        const QDate today = model->today();
        button("previousDay")->click();
        QTRY_COMPARE(model->day(), today.addDays(-1));
        QCOMPARE(button("chooseDay")->text(), QStringLiteral("Yesterday"));
        QVERIFY(!model->isToday());
        QVERIFY(button("nextDay")->isEnabled());

        // The calendar offers what the collector still knows.
        button("chooseDay")->click();
        auto *calendar = qobject_cast<QCalendarWidget *>(windowNamed("dayCalendar"));
        QVERIFY(calendar);
        QCOMPARE(calendar->selectedDate(), today.addDays(-1));
        QCOMPARE(calendar->maximumDate(), today);
        QCOMPARE(calendar->minimumDate(), model->firstDay());
        emit calendar->clicked(model->firstDay());
        QTRY_COMPARE(model->day(), model->firstDay());
        QVERIFY(!button("previousDay")->isEnabled());

        button("today")->click();
        QTRY_VERIFY(model->isToday() && model->day() == today);
        QVERIFY(button("today")->isHidden());
    }

    void detailsHaveTheProgress()
    {
        QVERIFY(live->connect());
        SessionDetails *details = live->windows.open("claude:release");
        QVERIFY(waitForWindowExposed(details));
        const auto part = [&](const char *name) { return details->findChild<QWidget *>(name); };
        const auto text = [&](const char *name) {
            return qobject_cast<QLabel *>(part(name))->text();
        };
        QTRY_VERIFY(part("progress")->isVisible());
        QCOMPARE(text("progress"),
                 QStringLiteral("Goal: Release 4.2 is out\nNow: The checks of the release branch\n"
                                "Next: Tag it, then write the notes"));
        QVERIFY(part("progressBar")->isVisible());
        QCOMPARE(part("progressBar")->accessibleDescription(), QStringLiteral("65%"));
        QVERIFY(part("progressSteps")->accessibleDescription().contains("green: in progress"));
        QVERIFY2(text("progressNote").contains("The next report is due in ~"),
                 qPrintable(text("progressNote")));
        const auto headings = details->findChildren<QLabel *>();
        QVERIFY(std::ranges::any_of(headings, [](const QLabel *label) {
            return label->text() == "Progress: 13 of 20 done";
        }));
        QCOMPARE(text("progressPercent"), QStringLiteral("65%"));
        QVERIFY2(text("progressLeft").startsWith("~") && text("progressLeft").endsWith(" min left"),
                 qPrintable(text("progressLeft")));

        // Without a percentage there is no bar.
        Script script("release");
        Event report = script.event(EventType::ProgressReport, live->now());
        report.id = "another-report";
        report.progress = Progress{};
        report.progress->now = "Writes the notes";
        live->board().apply({report});
        QTRY_COMPARE(text("progress"), QStringLiteral("Now: Writes the notes"));
        QVERIFY(!part("progressBar")->isVisible());
        QVERIFY(!part("progressPercent")->isVisible() && !part("progressLeft")->isVisible());
        QVERIFY(!part("progressSteps")->isVisible());

        // One without an interval is dropped an hour after it, once something else was asked.
        Session session = live->data().find("claude:release")->session;
        session.progressAt = live->now() - 61min;
        live->data().put(session);
        QVERIFY(part("progress")->isVisible());
        session.myPromptAt = live->now();
        live->data().put(session);
        QTRY_VERIFY(!part("progress")->isVisible());

        // One that was all done is dropped at once.
        session.progressAt = live->now() - 1min;
        live->data().put(session);
        QTRY_VERIFY(part("progress")->isVisible());
        session.progress->percent = 100;
        live->data().put(session);
        QTRY_VERIFY(!part("progress")->isVisible());
    }

    // A report can count something else than the steps of the list, which may be out of date.
    void detailsHaveOneCountInTheirHeadings()
    {
        QVERIFY(live->connect());
        SessionDetails *details = live->windows.open("claude:release");
        QVERIFY(waitForWindowExposed(details));
        const auto hasHeading = [&](const QString &text) {
            const auto labels = details->findChildren<QLabel *>();
            return std::ranges::any_of(labels, [&](const QLabel *label) {
                return label->isVisible() && label->text() == text;
            });
        };
        const auto note = [&] { return details->findChild<QLabel *>("progressNote")->text(); };
        const Time now = live->now();
        Session session = live->data().find("claude:release")->session;
        session.state = SessionState::Idle;
        session.forge.clear();
        session.tasks = {{"Look", Task::Status::Completed, {}},
                         {"Build", Task::Status::Pending, {}}};
        session.tasksAt = now - 1h;
        session.compactedAt = {};
        session.progress = Progress{};
        session.progress->percent = 50;
        session.progress->done = 1;
        session.progress->total = 2;
        session.progressAt = now;
        live->data().put(session);
        QTRY_VERIFY(hasHeading("Progress: 1 of 2 done"));
        QVERIFY(hasHeading("Tasks: 1 of 2 done"));
        QVERIFY2(!note().contains("It counted"), qPrintable(note()));

        session.compactedAt = now - 30min;
        session.progress->percent = 100;
        session.progress->done = 5;
        session.progress->total = 5;
        live->data().put(session);
        QTRY_VERIFY(hasHeading("Progress") && hasHeading("100%"));
        QVERIFY(hasHeading("Tasks: 1 of 2 done, out of date?"));
        QVERIFY2(note().contains("It counted 5 of 5 done."), qPrintable(note()));

        // At work the bar has the steps of the list, but the heading not its count.
        session.state = SessionState::Working;
        session.tasks[1].status = Task::Status::InProgress;
        session.progress->percent = 60;
        live->data().put(session);
        QTRY_VERIFY(hasHeading("Progress") && hasHeading("60%"));

        // The two bars are apart, and a step that is done has not the color of the whole bar.
        session.compactedAt = {};
        session.progress->isGuess = true;
        live->data().put(session);
        const auto *bars = details->findChild<PartsWidget *>("progressBar");
        const auto bar = [&] { return bars->shown().parts.front(); };
        QTRY_COMPARE(bar().segments.front().first, rowcolors::good);
        QCOMPARE(bar().segments.back().first.rgb(), rowcolors::busy.rgb());
        QCOMPARE(bar().color, rowcolors::busy);
        const int whole = bar().rect.height() - bar().stepsGap - bar().stepsHeight;
        QVERIFY(bar().stepsGap >= 4 && bar().stepsHeight >= 8 && whole >= bar().stepsHeight);

        // Without a list there is no other count.
        session.tasks.clear();
        live->data().put(session);
        QTRY_VERIFY(hasHeading("Progress: 5 of 5 done"));
    }

    // Without a report they have the bar that the lists show for the tasks.
    void tasksHaveTheBarOfTheLists()
    {
        using Status = Task::Status;
        QVERIFY(live->connect());
        Session session = live->data().find("claude:release")->session;
        session.state = SessionState::Working;
        session.tasks = {{"Look", Status::Completed, {}},
                         {"Build", Status::InProgress, {}},
                         {"Try", Status::Pending, {}}};
        session.tasksAt = live->now();
        live->data().put(session);
        SessionDetails *details = live->windows.open("claude:release");
        QVERIFY(waitForWindowExposed(details));
        const auto *tasks = details->findChild<PartsWidget *>("tasksBar");
        const auto *progress = details->findChild<QWidget *>("progress");
        const auto bar = [&] { return tasks->shown().parts.front(); };
        // The report has a bar of its own.
        QTRY_VERIFY(progress->isVisible());
        QVERIFY(!tasks->isVisible());

        session.progress.reset();
        live->data().put(session);
        QTRY_VERIFY(tasks->isVisible());
        QVERIFY(!progress->isVisible());
        QCOMPARE(tasks->accessibleDescription(), QStringLiteral("1 of 3 done"));
        QCOMPARE(bar().segments.size(), size_t(3));
        QCOMPARE(bar().segments.front().first, rowcolors::busy);

        // One that stopped has a gray bar, as in the column of a list.
        session.state = SessionState::Idle;
        live->data().put(session);
        QTRY_COMPARE(bar().segments.front().first, rowcolors::neutral);
        QVERIFY(tasks->isVisible() && !bar().isBusy);

        // A long list has a whole bar.
        session.state = SessionState::Working;
        for (int i = 0; i < 17; ++i)
            session.tasks.append({"More", Status::Pending, {}});
        live->data().put(session);
        QTRY_COMPARE(bar().kind, RowPart::Kind::Meter);
        QCOMPARE(bar().share, 0.05);

        // All done: the lists show nothing either.
        session.state = SessionState::Idle;
        session.tasks = {{"Look", Status::Completed, {}}};
        live->data().put(session);
        QTRY_VERIFY(!tasks->isVisible());
    }

    // From my last prompt, which is a look too. Opening the details is the next one.
    void timelineSaysWhereILastLooked()
    {
        QVERIFY(live->connect());
        Script script("shop");
        Event summary = script.event(EventType::Summary, live->now() - 5min);
        summary.summary = "The cart works\n• Tests next";
        summary.summarySource = SummarySource::Manual;
        summary.everySeconds = 600;
        summary.until = live->now() + 1h;
        live->board().apply({script.turn(live->now() - 30min), script.turnEnd(live->now() - 20min),
                             script.turn(live->now() - 10min), summary});
        QTRY_VERIFY(live->data().find(script.key()));
        QTRY_COMPARE(live->data().find(script.key())->session.summary, summary.summary);
        SessionDetails *details = live->windows.open(script.key());
        QVERIFY(waitForWindowExposed(details));
        const auto kinds = [&details] {
            const auto *view = details->findChild<RowListView *>("timeline");
            QList<TimelineRow::Kind> all;
            for (const TimelineRow &row : qobject_cast<TimelineModel *>(view->model())->rows())
                all.append(row.kind);
            return all;
        };
        using Kind = TimelineRow::Kind;
        const QList<Kind> withLine{Kind::Day, Kind::Turn, Kind::Idle, Kind::Look, Kind::Turn};
        QTRY_COMPARE(kinds(), withLine);
        QCOMPARE(details->findChild<QLabel *>("summary")->text(), summary.summary);
        const QString note = details->findChild<QLabel *>("summaryNote")->text();
        QVERIFY2(note.contains("The next summary is due in ~") &&
                     note.contains("The summaries end"),
                 qPrintable(note));

        // It stays while they are open, though I have seen it by now.
        live->board().handleNoticesOf(script.key());
        QTRY_VERIFY(live->data().find(script.key())->session.seenUntil >= summary.time);
        QCOMPARE(kinds(), withLine);
        const QPointer<SessionDetails> closed(details);
        details->close();
        QTRY_VERIFY(!closed);
        details = live->windows.open(script.key());
        QVERIFY(waitForWindowExposed(details));
        const QList<Kind> without{Kind::Day, Kind::Turn, Kind::Idle, Kind::Turn};
        QTRY_COMPARE(kinds(), without);
    }

    // Which subagents run, under the one that started them, and when the cache goes cold.
    void subagents()
    {
        QVERIFY(live->connect());
        SessionDetails *details = live->windows.open("claude:feeds");
        QVERIFY(waitForWindowExposed(details));
        const auto part = [&](const char *name) { return details->findChild<QWidget *>(name); };
        const auto text = [&](const char *name) {
            return qobject_cast<QLabel *>(part(name))->text();
        };
        QTRY_VERIFY(part("subagents")->isVisible());
        QCOMPARE(part("subagents")->accessibleDescription(),
                 QStringLiteral("Read how the feed is written: running; "
                                "Find the posts without a date: ended; "
                                "Compare the feed with the list of posts: running"));
        QVERIFY(!part("subagentsNote")->isVisible());
        QVERIFY2(text("cacheNote").startsWith("The cache stays warm until "),
                 qPrintable(text("cacheNote")));

        Script script("feeds");
        Event cold = script.event(EventType::Details, live->now());
        cold.id = "a-cold-cache";
        cold.cache = ContextCache{.until = live->now() - 1min, .tokens = 40000};
        Event asks = script.ask(live->now(), "May I read it?", "b");
        asks.id = "a-subagent-asks";
        live->board().apply({cold, asks});
        QTRY_VERIFY(part("subagents")->accessibleDescription().endsWith("posts: waits for you"));
        QVERIFY2(text("cacheNote").endsWith("The next prompt writes about 40k tokens to it again."),
                 qPrintable(text("cacheNote")));

        // Nothing of either once it works on, and has no subagent any more.
        Event turn = script.event(EventType::TurnStart, live->now());
        turn.id = "another-turn";
        Event end = script.end(live->now());
        end.id = "the-end";
        live->board().apply({turn, end});
        QTRY_VERIFY(!part("subagents")->isVisible());
        QVERIFY(!part("cacheNote")->isVisible());
    }

    void details()
    {
        QVERIFY(live->connect());
        SessionDetails *details = live->windows.open("claude:checkout");
        QCOMPARE(live->windows.open("claude:checkout"), details);
        QVERIFY(waitForWindowExposed(details));
        QCOMPARE(details->windowTitle(), QStringLiteral("Fix the login button on narrow phones"));
        const auto text = [&](const char *name) {
            const auto *label = details->findChild<QLabel *>(name);
            return label->isVisible() ? label->text() : QString();
        };
        QVERIFY(text("question").startsWith("The old layout is still used"));
        QVERIFY(text("summary").startsWith("Moved the button"));
        const auto *tasks = details->findChild<QWidget *>("tasks");
        QVERIFY(tasks->isVisible());
        QVERIFY(tasks->accessibleDescription().contains("The same on the registration page: in"));
        QVERIFY(!factsOf(*details).contains("the task list"));
        QVERIFY2(text("tasksNote").startsWith("Updated "), qPrintable(text("tasksNote")));
        QVERIFY(text("context").contains("of 200k tokens"));
        QVERIFY(text("contextShare").endsWith('%'));
        QVERIFY(text("tokensNote").isEmpty());
        QVERIFY(factsOf(*details).contains("claude-opus-5-5, high effort"));
        QVERIFY(!details->findChild<QWidget *>("subagents")->isVisible());
        QVERIFY(text("cacheNote").isEmpty());
        for (const char *name : {"timeWorking", "timeWaiting", "timeIdle"})
            QVERIFY2(!text(name).isEmpty(), name);
        auto *timeline = details->findChild<RowListView *>("timeline");
        QTRY_VERIFY(timeline->model()->rowCount() > 2);

        // Remote Control is off, and it says so instead of a button that does nothing.
        auto *open = details->findChild<QToolButton *>("openButton");
        QVERIFY(open->isHidden());
        QVERIFY(factsOf(*details).contains("/remote-control"));

        // It follows the session.
        Script answered("checkout");
        Event turn = answered.event(EventType::TurnStart, live->now());
        turn.id = "another-turn";
        turn.open = OpenLinks{"https://claude.ai/code/session_01AB", {}, {}};
        live->board().apply({turn});
        QTRY_VERIFY(!details->findChild<QLabel *>("question")->isVisible());
        QVERIFY(open->isVisible());
        QVERIFY(open->text().startsWith("Open in Claude"));
        QVERIFY(!factsOf(*details).contains("/remote-control"));

        // After a compaction its list may be out of date, until the agent changes it.
        Event compacted = answered.event(EventType::ContextCompact, live->now());
        compacted.id = "a-compaction";
        live->board().apply({compacted});
        QTRY_VERIFY2(text("tasksNote")
                         .startsWith("Out of date? It was not updated after the "
                                     "context was compacted at "),
                     qPrintable(text("tasksNote")));
        QVERIFY(text("tasksNote").contains("Updated "));
        Event goesOn = answered.event(EventType::ToolEnd, live->now() + std::chrono::seconds(1));
        goesOn.id = "goes-on";
        goesOn.tasks = QList<Task>{{"Run the tests", Task::Status::InProgress, goesOn.time}};
        live->board().apply({goesOn});
        QTRY_COMPARE(text("tasksNote"), QStringLiteral("Updated just now."));
        QVERIFY(tasks->accessibleDescription().contains("Run the tests: in progress"));

        Event changed = answered.event(EventType::ToolEnd, live->now() + std::chrono::seconds(2));
        changed.id = "another-format";
        changed.tasks.emplace();
        changed.unreadable = QStringList{"task_list"};
        live->board().apply({changed});
        QTRY_VERIFY(!tasks->isVisible());
        QVERIFY(factsOf(*details).contains("the task list. Claude Code may write it"));
        UrlSink sink;
        open->click();
        QCOMPARE(sink.opened, QUrl(turn.open->web));
        // Without another way to open it, there is no menu beside the button.
        QVERIFY(!open->menu());
        live->data().setShowsPages(true);
        emit live->data().looksChanged(); // so that it is shown again
        QVERIFY(open->menu());
        auto *here = details->findChild<QAction *>("openHere");
        QVERIFY(here && here->isVisible());
        QVERIFY(!details->findChild<QAction *>("openPage")->isVisible());
        QSignalSpy pageWanted(&live->data(), &CollectorData::pageWanted);
        here->trigger();
        QCOMPARE(pageWanted.size(), 1);

        // The terminal of a session that has one, and what went wrong with it.
        auto *terminal = details->findChild<QToolButton *>("terminalButton");
        auto *terminalNote = details->findChild<QLabel *>("terminalNote");
        QVERIFY(terminal->isHidden());
        live->choice.self = "laptop";
        Event inTerminal =
            answered.event(EventType::ToolEnd, live->now() + std::chrono::seconds(3));
        inTerminal.id = "in-a-terminal";
        inTerminal.open = OpenLinks{.web = {}, .app = {}, .local = {}, .terminal = true};
        live->board().apply({inTerminal});
        QTRY_VERIFY(terminal->isVisible());
        QVERIFY(open->isHidden());
        QSignalSpy wanted(&live->data(), &CollectorData::terminalWanted);
        terminal->click();
        QCOMPARE(wanted.size(), 1);
        QCOMPARE(wanted.first().first().toString(), QStringLiteral("claude:checkout"));
        QVERIFY(terminalNote->isHidden());
        emit live->data().terminalAnswered("claude:another", "not this one");
        QVERIFY(terminalNote->isHidden());
        emit live->data().terminalAnswered("claude:checkout", "no such window");
        QVERIFY(terminalNote->isVisible());
        QCOMPARE(terminalNote->text(), QStringLiteral("no such window"));

        // Only while it needs me.
        auto *aside = details->findChild<QToolButton *>("asideButton");
        QVERIFY(aside->isHidden());
        Event asks = answered.question(live->now() + std::chrono::seconds(4), "Which color?");
        asks.id = "asks-again";
        live->board().apply({asks});
        QTRY_VERIFY(aside->isVisible());
        QCOMPARE(aside->text(), QStringLiteral("Set Aside"));
        aside->click();
        QTRY_COMPARE(aside->text(), QStringLiteral("Take Back"));
        QVERIFY(details->findChild<QLabel *>("question")->isVisible());
        aside->click();
        QTRY_COMPARE(aside->text(), QStringLiteral("Set Aside"));

        auto *archive = details->findChild<QToolButton *>("archiveButton");
        QCOMPARE(archive->text(), QStringLiteral("Hide"));
        archive->click();
        // It is gone from the copy, and the window still knows it.
        QTRY_COMPARE(archive->text(), QStringLiteral("Unhide"));
        QVERIFY(!live->data().find("claude:checkout"));
        archive->click();
        QTRY_COMPARE(archive->text(), QStringLiteral("Hide"));

        const QPointer<SessionDetails> guard(details);
        QTest::keyClick(details, Qt::Key_Escape);
        QTRY_VERIFY(!guard);
    }

    // Whatever is in a row stays inside of it, at every width, and each turn has its dot.
    void timelineRows()
    {
        QVERIFY(live->connect());
        SessionDetails *details = live->windows.open("claude:checkout");
        const auto *view = details->findChild<RowListView *>("timeline");
        auto *model = qobject_cast<TimelineModel *>(view->model());
        QTRY_VERIFY(model->loader().isComplete() && model->rowCount() > 2);
        for (int row = model->rowCount() - 1; row >= 0; --row)
            model->setOpen(model->index(row), true);
        // All after the oldest turn is new.
        const auto oldest = std::ranges::find_if(
            model->rows().crbegin(), model->rows().crend(),
            [](const TimelineRow &row) { return row.kind == TimelineRow::Kind::Turn; });
        QVERIFY(oldest != model->rows().crend());
        model->setLook(oldest->turn.last.time);
        const auto *delegate = qobject_cast<RowDelegate *>(view->itemDelegate());
        const RowStyle &style = delegate->styleOf(*view);
        for (const int width : {30, 60, 120, 200, 400, 900}) {
            QSet<TimelineRow::Kind> kinds;
            for (int row = 0; row < model->rowCount(); ++row) {
                const QModelIndex index = model->index(row);
                const TimelineRow *shown = model->at(index);
                const RowDrawing drawing = delegate->arrange(index, width, width, style);
                QCOMPARE(drawing.height, delegate->heightOf(index, width, style));
                int dots = 0;
                for (const RowPart &part : drawing.parts) {
                    QVERIFY2(part.rect.left() >= 0 && part.rect.right() < width,
                             qPrintable(part.text));
                    QVERIFY(part.rect.top() >= 0 && part.rect.bottom() < drawing.height);
                    dots += part.kind == RowPart::Kind::Dot || part.kind == RowPart::Kind::Busy;
                }
                kinds.insert(shown->kind);
                if (width == 900 && (shown->kind == TimelineRow::Kind::Turn ||
                                     shown->kind == TimelineRow::Kind::Entry))
                    QCOMPARE(dots, 1);
            }
            QVERIFY(kinds.contains(TimelineRow::Kind::Day));
            QVERIFY(kinds.contains(TimelineRow::Kind::Turn));
            QVERIFY(kinds.contains(TimelineRow::Kind::Entry));
            QVERIFY(kinds.contains(TimelineRow::Kind::Look));
        }
        details->close();
    }

    // The strip of a day shows each spell in its color and in order, and cuts a long rest out.
    void timelineStrip()
    {
        Script shop("strip");
        const Time now = live->now();
        live->board().apply({shop.turn(now - 60min), shop.ask(now - 50min, "Which?"),
                             shop.tool(now - 49min), shop.turnEnd(now - 48min),
                             shop.turn(now - 10min)});
        QVERIFY(live->connect());
        SessionDetails *details = live->windows.open(shop.key());
        const auto *view = details->findChild<RowListView *>("timeline");
        const auto *model = qobject_cast<TimelineModel *>(view->model());
        QTRY_VERIFY(model->loader().isComplete() && model->rowCount() > 2);
        if (model->at(0)->spells.size() < 5)
            QSKIP("Midnight was in the last hour");
        const auto *delegate = qobject_cast<RowDelegate *>(view->itemDelegate());
        const RowDrawing drawing =
            delegate->arrange(model->index(0), 700, 700, delegate->styleOf(*view));
        std::vector<RowPart> spells;
        for (const RowPart &part : drawing.parts) {
            if (part.kind == RowPart::Kind::Segments)
                spells.push_back(part);
        }
        QCOMPARE(spells.size(), size_t(4));
        const QColor working = TimelineDelegate::colorOf(Spent::Working);
        const QColor waiting = TimelineDelegate::colorOf(Spent::Waiting);
        const QList<QColor> colors{working, waiting, working, working};
        for (size_t i = 0; i < spells.size(); ++i) {
            QCOMPARE(spells[i].segments.front().first, colors.at(qsizetype(i)));
            QVERIFY(i == 0 || spells[i].rect.left() > spells[i - 1].rect.right());
        }
        QVERIFY(spells[0].rect.width() > 5 * spells[1].rect.width());
        QVERIFY(spells[1].toolTip.startsWith("Waiting for you for 60 s, from "));
        const auto rest =
            std::ranges::find(drawing.parts, QStringLiteral("38 min"), &RowPart::text);
        QVERIFY(rest != drawing.parts.end());
        QVERIFY(rest->rect.left() > spells[2].rect.right());
        QVERIFY(rest->rect.right() < spells[3].rect.left());
        details->close();
    }

    // A click opens a turn into its entries, and the keys do too.
    void timelineOpens()
    {
        QVERIFY(live->connect());
        SessionDetails *details = live->windows.open("claude:checkout");
        QVERIFY(waitForWindowExposed(details));
        auto *view = details->findChild<RowListView *>("timeline");
        const auto *model = qobject_cast<TimelineModel *>(view->model());
        const auto turn = [model] {
            for (int row = 0; row < model->rowCount(); ++row) {
                if (model->at(row)->canOpen())
                    return model->index(row);
            }
            return QModelIndex();
        };
        QTRY_VERIFY(turn().isValid());
        const int before = model->rowCount();
        view->scrollTo(turn());
        const QRect place = view->visualRect(turn());
        QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier,
                          place.topLeft() + QPoint(20, 10));
        QVERIFY(model->at(turn())->isOpen);
        QCOMPARE(model->rowCount(), before + int(model->at(turn())->turn.entries.size()));
        QTest::keyClick(view, Qt::Key_Left);
        QVERIFY(!model->at(turn())->isOpen);
        QCOMPARE(model->rowCount(), before);
        QTest::keyClick(view, Qt::Key_Right);
        QVERIFY(model->at(turn())->isOpen);
        QTest::keyClick(view, Qt::Key_Return);
        QVERIFY(!model->at(turn())->isOpen);
        details->close();
    }

    // Narrow, the timeline is under the rest and has no scroll bar of its own. It loads a page only
    // when the end is near, and what is in sight stays there when something new comes.
    void timelineScrollsWithTheRest()
    {
        Script busy("busy");
        QList<Event> events{busy.start(live->now() - 48h)};
        for (int i = 0; i < 300; ++i) {
            Event turn = busy.event(i % 2 ? EventType::TurnEnd : EventType::TurnStart,
                                    live->now() - 47h + std::chrono::minutes(i * 9));
            turn.id = QStringLiteral("turn-%1").arg(i);
            events << turn;
        }
        live->board().apply(events);
        QVERIFY(live->connect());
        SessionDetails *details = live->windows.open(busy.key());
        QVERIFY(waitForWindowExposed(details));
        auto *info = details->findChild<QScrollArea *>("sessionInfo");
        auto *view = details->findChild<RowListView *>("timeline");
        const auto *model = qobject_cast<TimelineModel *>(view->model());
        QScrollBar *bar = info->verticalScrollBar();
        QTRY_VERIFY(model->rowCount() > 2);
        QVERIFY(!info->isAncestorOf(view));
        QVERIFY(view->verticalScrollBar()->maximum() > 0);

        details->resize(480, 700);
        QTRY_VERIFY(info->isAncestorOf(view));
        const auto isWhole = [&] {
            return view->verticalScrollBar()->maximum() == 0 &&
                   view->visualRect(model->index(model->rowCount() - 1)).bottom() < view->height();
        };
        QTRY_VERIFY(isWhole() && bar->maximum() > view->height() / 2);
        QVERIFY(!model->loader().isComplete());
        const int first = model->rowCount();
        QVERIFY(staysFalse([&] { return model->rowCount() > first; }, 500ms));

        // The wheel over the timeline moves all of it.
        const auto rowTop = [&](const QString &key) {
            return view->viewport()
                ->mapTo(info->viewport(),
                        view->visualRect(model->index(model->rowOf(key))).topLeft())
                .y();
        };
        bar->setValue(view->mapTo(info->widget(), QPoint(0, 300)).y());
        const int before = bar->value();
        const QPoint middle = view->viewport()->mapFrom(info->viewport(), QPoint(100, 100));
        QVERIFY(view->viewport()->rect().contains(middle));
        QTest::wheelEvent(details->windowHandle(), view->viewport()->mapTo(details, middle),
                          QPoint(0, -120));
        QVERIFY2(bar->value() > before,
                 qPrintable(QStringLiteral("%1 of %2").arg(bar->value()).arg(bar->maximum())));

        const QString key = keyOf(view, view->indexAt(QPoint(5, middle.y() + 100)).row());
        const int top = rowTop(key);
        const int height = view->height();
        Event fresh = busy.event(EventType::TurnStart, live->now());
        fresh.id = "fresh";
        live->board().apply({fresh});
        QTRY_VERIFY(view->height() != height);
        QCOMPARE(rowTop(key), top);

        // A row that the keys go to comes in sight.
        view->setCurrentIndex(model->index(1));
        QVERIFY(rowTop(keyOf(view, 1)) >= 0);
        QVERIFY(rowTop(keyOf(view, 1)) < info->viewport()->height());

        const int loaded = model->rowCount();
        bar->setValue(bar->maximum());
        QTRY_VERIFY(model->rowCount() > loaded);
        QTRY_VERIFY(isWhole());

        // And back beside the rest.
        details->resize(980, 700);
        QTRY_VERIFY(!info->isAncestorOf(view));
        QTRY_VERIFY(view->verticalScrollBar()->maximum() > 0);
        QVERIFY(view->isVisible());
        QVERIFY(view->height() < 700);
        details->close();
    }

    // The older pull requests come with a button.
    void olderPullRequests()
    {
        QVERIFY(live->connect());
        SessionDetails *details = live->windows.open("claude:checkout");
        QVERIFY(waitForWindowExposed(details));
        auto *button = details->findChild<QToolButton *>("olderPulls");
        QVERIFY(button->isHidden());
        Session session = live->data().find("claude:checkout")->session;
        RepoStatus status;
        status.dir = ".";
        status.repo = "github.com/example/shop";
        for (int number = 9; number > 0; --number) {
            PullStatus pull;
            pull.number = number;
            pull.url = QStringLiteral("https://github.com/example/shop/pull/%1").arg(number);
            pull.state = "merged";
            status.pulls.append(pull);
        }
        session.pulls.clear(); // those of the sample
        session.forge = {status};
        live->data().put(session);
        QTRY_VERIFY(!button->isHidden());
        QCOMPARE(button->text(), QStringLiteral("Show 4 Older Pull Requests"));
        const auto *repos = details->findChild<PartsWidget *>("repositories");
        const auto shows = [repos](const QString &text) {
            const RowDrawing drawing = repos->shown();
            return std::ranges::count(drawing.parts, text, &RowPart::text) > 0;
        };
        QVERIFY(shows("#5"));
        QVERIFY(!shows("#4"));
        button->click();
        QVERIFY(shows("#1"));
        QCOMPARE(button->text(), QStringLiteral("Show Fewer Pull Requests"));
        button->click();
        QVERIFY(!shows("#4"));
        details->close();
    }

    // M20: the details show the second status as the row does, with the same tooltips.
    void detailsOfASecondStatus()
    {
        PullStatus pull;
        pull.number = 41;
        pull.url = "https://github.com/example/shop/pull/41";
        pull.state = "open";
        pull.mergeable = "conflicting";
        Script s("conflicted");
        FakeForges forges;
        forges.statuses.insert(s.key(), {{".", "github.com/example/shop", {}, {pull}, {}, {}}});
        live->board().setForges(&forges);
        live->board().apply({s.turn(live->now() - 5min)});
        QVERIFY(live->connect());
        SessionDetails *details = live->windows.open(s.key());
        QVERIFY(waitForWindowExposed(details));
        const auto *tags = details->findChild<PartsWidget *>("sessionTags");
        const auto badges = [&] {
            std::vector<RowPart> found;
            for (const RowPart &part : tags->shown().parts) {
                if (part.kind == RowPart::Kind::Badge)
                    found.push_back(part);
            }
            return found;
        };
        QTRY_VERIFY(badges().size() >= 2);
        QCOMPARE(badges().at(0).text, QStringLiteral("Working"));
        QCOMPARE(badges().at(1).text, QStringLiteral("PR blocked"));
        QVERIFY(badges().at(1).isOutline);
        QVERIFY(badges().at(1).toolTip.startsWith(
            "#41 has a conflict. The session is still at work and may fix it."));

        // It stopped long enough ago, and left it.
        live->board().apply({s.turnEnd(live->now() - 3min)});
        QTRY_COMPARE(badges().at(0).text, QStringLiteral("PR blocked"));
        QVERIFY(!badges().at(0).isOutline);
        QVERIFY2(badges().at(0).toolTip.contains("#41 has a conflict. The session stopped "),
                 qPrintable(badges().at(0).toolTip));
        QVERIFY(badges().at(0).toolTip.contains(" ago and left it."));
        QVERIFY(std::ranges::none_of(badges(), [](const RowPart &part) { return part.isOutline; }));
        details->close();
        live->board().setForges(nullptr);
    }

    // A guess says what it is made from, and what is never reported is named.
    void detailsOfAGuess()
    {
        QVERIFY(live->connect());
        SessionDetails *details = live->windows.open("antigravity:tides");
        const auto text = [&](const char *name) {
            const auto *label = details->findChild<QLabel *>(name);
            return label->isHidden() ? QString() : label->text();
        };
        const QString at = texts::moment(live->now() - 7min, live->now());
        QCOMPARE(text("question"),
                 QStringLiteral("It may wait for a yes to use run_command.\n"
                                "This is a guess: PreToolUse run_command at %1, and nothing after "
                                "it for 20 s.")
                     .arg(at));
        QVERIFY(text("tokensNote").contains("No context window from Antigravity"));
        QVERIFY(factsOf(*details).contains("the end of a session, the context window"));
        details->close();

        // One that is announced needs no explanation.
        details = live->windows.open("codex:import");
        QCOMPARE(text("question"), QStringLiteral("It wants to use Bash."));
        details->close();
        // And an agent that said nothing of itself looks as it always did.
        details = live->windows.open("claude:release");
        QVERIFY(!factsOf(*details).contains("Not reported"));
        details->close();
    }

    void detailsOfAnUnknownSession()
    {
        // Asked for before there is an answer, as by a click on a notification that starts the UI.
        SessionDetails *details = live->windows.open("claude:nobody/ever?");
        QVERIFY(details->isVisible());
        QVERIFY(!details->known());
        QVERIFY(live->connect());
        QTRY_VERIFY(messageOf(*details).contains("Home does not know this session"));

        // Until it does.
        Script late("nobody/ever?");
        Event event = late.start(live->now());
        event.title = "Here it is";
        event.titleSource = TitleSource::Custom;
        live->board().apply({event});
        QTRY_COMPARE(details->windowTitle(), QStringLiteral("Here it is"));

        // And not any more with another collector.
        TestBoard other;
        live->addBoard(QStringLiteral("other"), other);
        live->choice.known.append({"two", "Office", QStringLiteral("other"), true, {}});
        live->choice.choose("two");
        QVERIFY(messageOf(*details).contains("Office does not know this session"));
        QVERIFY(!details->known());
        details->close();
    }

    void detailsWithoutTheCollector()
    {
        live->choice.known[0].address = "127.0.0.1:1";
        live->data().start();
        SessionDetails *details = live->windows.open("claude:checkout");
        QVERIFY(messageOf(*details).contains("Home does not answer"));
        live->choice.known[0].address = live->place();
        live->data().client().reconnect();
        QVERIFY(details->known());

        live->choice.known[0].address = "127.0.0.1:1";
        live->data().client().reconnect();
        auto *note = details->findChild<QLabel *>("panelNote");
        QVERIFY(note->isVisible());
        QVERIFY(details->known()); // with what it had
        QVERIFY(!details->findChild<QToolButton *>("archiveButton")->isEnabled());
        details->close();
    }

    void collectorButton()
    {
        CollectorButton button(live->data());
        button.show();
        QVERIFY(live->connect());
        QCOMPARE(button.text(), QStringLiteral("Home"));
        QVERIFY(button.toolTip().contains("Connected"));
        QVERIFY(button.toolTip().contains("The main collector"));

        TestBoard other;
        live->addBoard(QStringLiteral("other"), other);
        live->choice.known.append({"two", "The office", QStringLiteral("other"), true, {}});
        QMenu *menu = button.menu();
        emit menu->aboutToShow();
        QVERIFY(actionOf(*menu, "Home (main)")->isChecked());
        QVERIFY(!menu->findChild<QAction *>("reconnect"));
        QVERIFY(menu->findChild<QAction *>("nameAccounts"));
        QVERIFY(live->data().hasLooks());
        emit menu->aboutToShow();
        QVERIFY(menu->findChild<QAction *>("customizePills"));
        // The main one answers, so it asks.
        answerNext(false);
        actionOf(*menu, "The office")->trigger();
        QCOMPARE(button.text(), QStringLiteral("Home"));
        answerNext(true);
        actionOf(*menu, "The office")->trigger();
        QCOMPARE(button.text(), QStringLiteral("The office"));
        QVERIFY(live->data().isLive());
        QVERIFY(live->data().sessions().isEmpty());
        QVERIFY(button.toolTip().contains("Only here"));
        emit menu->aboutToShow();
        QVERIFY(actionOf(*menu, "The office")->isChecked());

        live->choice.known[1].address = "127.0.0.1:1";
        live->data().client().reconnect();
        QVERIFY(button.toolTip().contains("Does not answer"));
        emit menu->aboutToShow();
        live->choice.known[1].address = QStringLiteral("other");
        QAction *retry = menu->findChild<QAction *>("reconnect");
        QVERIFY(retry);
        retry->trigger();
        QVERIFY(live->data().isLive());

        // Going back asks nothing.
        emit menu->aboutToShow();
        actionOf(*menu, "Home (main)")->trigger();
        QCOMPARE(button.text(), QStringLiteral("Home"));
        QVERIFY(live->choice.automatic);
        // Nor does another one while the main one is away.
        live->choice.known[0].isAnswering = false;
        emit menu->aboutToShow();
        actionOf(*menu, "The office")->trigger();
        QCOMPARE(button.text(), QStringLiteral("The office"));
        QVERIFY(live->choice.automatic);
        QVERIFY(button.toolTip().contains("Used until \"Home\" is back"));
    }

    // The bell: the last notifications under it, and one click opens the session.
    void notificationsButton()
    {
        Script shop("told");
        live->board().apply(
            {shop.start(live->now() - 3min), shop.ask(live->now() - 2min, "Merge?")});
        live->board().tick();
        const QTemporaryDir folder;
        MainWindow window(AppPaths(folder.path()), live->registry, &live->data());
        live->data().start();
        window.start();
        QVERIFY(waitForWindowExposed(&window));
        QTRY_VERIFY(live->data().isLive());
        auto *button = window.findChild<NotificationsButton *>();
        QVERIFY(button && button->isVisible());
        QVERIFY(!windowNamed("notificationsPopup"));

        button->click();
        QWidget *popup = windowNamed("notificationsPopup");
        QVERIFY(popup && button->isDown());
        // The platform of the tests moves each window by the 2 pixels of a frame, also a pop-up.
        const QRect screen = popup->screen()->availableGeometry().adjusted(0, 0, 2, 2);
        QVERIFY(screen.contains(popup->geometry()));
        for (const QToolButton *other : popup->findChildren<QToolButton *>())
            QVERIFY2(!other->isVisible(), qPrintable(other->objectName())); // no filter
        auto *list = popup->findChild<RowListView *>("notificationList");
        const auto *model = qobject_cast<ActivityModel *>(list->model());
        QCOMPARE(model->shows(), ActivityModel::Shows::Notices);
        int row = -1;
        const auto find = [&] {
            for (int i = 0; i < model->rowCount(); ++i) {
                if (!model->at(i)->isDay() && model->at(i)->entry.sessionId == shop.key())
                    row = i;
            }
            return row > 0;
        };
        QTRY_VERIFY(find());
        const auto click = [&](int at) {
            const QModelIndex index = model->index(at, 0);
            list->scrollTo(index);
            QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier,
                              list->visualRect(index).center());
        };
        click(0); // the heading of the day
        QVERIFY(popup->isVisible());
        click(row);
        QVERIFY(!popup->isVisible() && !button->isDown());
        auto *details = qobject_cast<SessionDetails *>(windowNamed("sessionDetails"));
        QVERIFY(details);
        QCOMPARE(details->session(), shop.key());
        details->close();

        // It opens again at its start, with nothing selected, and Escape closes it.
        button->click();
        QCOMPARE(windowNamed("notificationsPopup"), popup);
        QVERIFY(list->selectionModel()->selectedIndexes().isEmpty());
        QCOMPARE(list->verticalScrollBar()->value(), 0);
        QTest::keyClick(list, Qt::Key_Escape);
        QVERIFY(!popup->isVisible());

        // The click on the bell that closes it does not open it again. Another one goes through.
        const auto press = [popup](const QPoint &at) {
            QTest::mousePress(popup, Qt::LeftButton, Qt::NoModifier, popup->mapFromGlobal(at));
        };
        button->click();
        press(button->mapToGlobal(button->rect().center()));
        QVERIFY(!popup->isVisible() && popup->testAttribute(Qt::WA_NoMouseReplay));
        button->click();
        press(window.mapToGlobal(QPoint(5, window.height() - 5)));
        QVERIFY(!popup->isVisible() && !popup->testAttribute(Qt::WA_NoMouseReplay));

        // It goes with its window.
        button->click();
        window.hide();
        QVERIFY(!popup->isVisible());
    }

    void pausesAndResumes()
    {
        const QTemporaryDir folder;
        MainWindow window(AppPaths(folder.path()), live->registry, &live->data());
        window.start();
        auto *button = window.findChild<CollectorButton *>();
        auto *pause = window.findChild<QAction *>("pauseUpdates");
        QVERIFY(pause);
        QCOMPARE(pause->text(), QStringLiteral("Pause Updates"));
        // Before there is anything to show, the panels have the way back.
        pause->trigger();
        live->data().start();
        QTRY_VERIFY(window.findChild<QPushButton *>("resume"));
        QCOMPARE(button->text(), QStringLiteral("Home (paused)"));
        window.findChild<QPushButton *>("resume")->click();
        QTRY_VERIFY(live->data().isLive());
        QCOMPARE(button->text(), QStringLiteral("Home"));
        auto *list = window.findChild<RowListView *>("sessionList");
        QTRY_VERIFY(list->model()->rowCount() > 10);
        const int rows = list->model()->rowCount();

        QMenu *menu = button->menu();
        emit menu->aboutToShow();
        menu->findChild<QAction *>("pause")->trigger();
        QVERIFY(live->data().isPaused());
        QCOMPARE(pause->text(), QStringLiteral("Resume Updates"));
        QVERIFY(button->toolTip().contains("Paused"));
        auto *note = window.findChild<SessionListPanel *>()->findChild<QLabel *>("panelNote");
        QVERIFY(note->isVisible());
        QVERIFY2(note->text().startsWith("Paused. This is from "), qPrintable(note->text()));
        QCOMPARE(list->model()->rowCount(), rows);

        emit menu->aboutToShow();
        QVERIFY(!menu->findChild<QAction *>("reconnect"));
        QVERIFY(!actionOf(*menu, "Home")->isEnabled());
        QCOMPARE(menu->findChild<QAction *>("pause")->text(), QStringLiteral("Resume Updates"));
        menu->findChild<QAction *>("pause")->trigger();
        QTRY_VERIFY(live->data().isLive());
        QVERIFY(!note->isVisible());
        QCOMPARE(pause->text(), QStringLiteral("Pause Updates"));
        window.close();
    }

    // The button in the toolbar: the usage of every account under it, as high as its lines are.
    void usageButton()
    {
        const auto reading = [&](const QString &account, int limits) {
            UsageReading reading;
            reading.agent = "claude";
            reading.accountId = account;
            reading.accountPlace = "~/." + account;
            reading.machine = "laptop";
            reading.takenAt = live->now();
            for (int i = 1; i <= limits; ++i)
                reading.limits << UsageLimit{
                    .minutes = i * 60, .used = 24, .resetsAt = live->now() + 2h};
            return reading;
        };
        const QTemporaryDir folder;
        MainWindow window(AppPaths(folder.path()), live->registry, &live->data());
        live->data().start();
        window.start();
        QVERIFY(waitForWindowExposed(&window));
        QTRY_COMPARE(live->data().usageState(), CollectorData::PartState::Loaded);
        auto *bar = window.findChild<AppToolBar *>("appToolBar");
        auto *action = window.findChild<QAction *>("toolbarUsage");
        QVERIFY(action);
        auto *button = qobject_cast<QToolButton *>(bar->widgetForAction(action));
        QVERIFY(button && button->isVisible());
        QVERIFY(!windowNamed("usagePopup"));

        // Without a reading it says why.
        button->click();
        QWidget *popup = windowNamed("usagePopup");
        QVERIFY(popup && button->isDown());
        QVERIFY(popup->findChild<MessageView *>()->isVisible());
        for (const QToolButton *other : popup->findChildren<QToolButton *>())
            QVERIFY2(!other->isVisible(), qPrintable(other->objectName())); // no filter

        // It grows with what comes while it is open, and every line is in sight.
        const auto *list = popup->findChild<RowListView *>("usageList");
        live->board().usage().take({reading("one", 2)}, 1, "laptop");
        QTRY_COMPARE(list->model()->rowCount(), 3);
        QTRY_COMPARE(list->verticalScrollBar()->maximum(), 0);
        const int lower = popup->height();
        live->board().usage().take({reading("two", 4)}, 1, "laptop");
        QTRY_COMPARE(list->model()->rowCount(), 8);
        QTRY_VERIFY(popup->height() > lower);
        QTRY_COMPARE(list->verticalScrollBar()->maximum(), 0);
        QVERIFY(popup->isVisible() && list->hasFocus());

        // Many scroll.
        live->board().usage().take({reading("three", 20)}, 1, "laptop");
        QTRY_COMPARE(list->model()->rowCount(), 29);
        QTRY_VERIFY(list->verticalScrollBar()->maximum() > 0);
        const QRect screen = popup->screen()->availableGeometry().adjusted(0, 0, 2, 2);
        QVERIFY(screen.contains(popup->geometry()));

        QTest::keyClick(popup->findChild<RowListView *>("usageList"), Qt::Key_Escape);
        QVERIFY(!popup->isVisible() && !button->isDown());
        button->click();
        QCOMPARE(windowNamed("usagePopup"), popup);
        // It goes with the toolbar.
        window.findChild<QAction *>("showToolbar")->trigger();
        QVERIFY(!popup->isVisible());
        // The menu still opens it then, at the top of the window, and the toolbar stays hidden.
        action->trigger();
        QVERIFY(popup->isVisible() && !bar->isVisible());
        const QWidget *central = window.centralWidget();
        QCOMPARE(popup->y(), central->mapToGlobal(QPoint(0, 0)).y());
        popup->close();
        window.close();
    }

    // What the toolbar opens comes first, then its switches. The View menu has all of it.
    void toolbarSections()
    {
        const QTemporaryDir folder;
        MainWindow window(AppPaths(folder.path()), live->registry, &live->data());
        window.start();
        const auto *bar = window.findChild<AppToolBar *>("appToolBar");
        QStringList names;
        for (const QAction *action : bar->actions()) {
            if (action->isSeparator())
                names << QStringLiteral("|");
            else if (!action->objectName().isEmpty())
                names << action->objectName();
        }
        QStringList expected{"toolbarPause",
                             "toolbarAccounts",
                             "toolbarUsage",
                             "toolbarSessionLayouts",
                             "toolbarCustomizePills",
                             "settings",
                             "|",
                             "toolbarFoldBranches",
                             "toolbarFoldSummaries",
                             "toolbarHideTitleBars",
                             "stayOnTop",
                             "|"};
        if (!desktop::canStayOnTop())
            expected.removeOne("stayOnTop");
        QCOMPARE(names, expected);

        const QMenu *view = nullptr;
        for (const QAction *menu : window.menuBar()->actions()) {
            if (menu->text() == QLatin1String("&View"))
                view = menu->menu();
        }
        QVERIFY(view);
        for (const char *name : {"toolbarAccounts", "toolbarUsage", "toolbarCustomizePills",
                                 "toolbarFoldBranches", "toolbarFoldSummaries",
                                 "toolbarHideTitleBars"}) {
            auto *action = window.findChild<QAction *>(name);
            QVERIFY2(view->actions().contains(action), name);
            QVERIFY(!action->isIconVisibleInMenu());
        }
        auto *accounts = window.findChild<QAction *>("toolbarAccounts");
        QCOMPARE(accounts->text(), QStringLiteral("Accounts..."));
        QCOMPARE(accounts->iconText(), QStringLiteral("Accounts")); // on the button
        window.close();
    }

    // The toolbar's search narrows every session list, in every window, and comes back with its
    // key when the row is hidden.
    void toolbarSearch()
    {
        Script quetzal("quetzal");
        Event start = quetzal.start(live->now() - 3min);
        start.title = "Feed the quetzal";
        start.titleSource = TitleSource::Custom;
        live->board().apply({start});
        const QTemporaryDir folder;
        MainWindow window(AppPaths(folder.path()), live->registry, &live->data());
        live->data().start();
        window.start();
        QVERIFY(waitForWindowExposed(&window));
        auto *bar = window.findChild<AppToolBar *>("appToolBar");
        QVERIFY(bar && bar->isVisible());
        QVERIFY(window.findChild<QAction *>("toolbarPause"));
        auto *fold = window.findChild<QAction *>("toolbarFoldBranches");
        QVERIFY(fold && !fold->isChecked());
        fold->trigger();
        QVERIFY(live->data().foldsBranches() && fold->isChecked());
        fold->trigger();
        QVERIFY(!live->data().foldsBranches() && !fold->isChecked());
        auto *foldSummaries = window.findChild<QAction *>("toolbarFoldSummaries");
        QVERIFY(foldSummaries && !foldSummaries->isChecked());
        foldSummaries->trigger();
        QVERIFY(live->data().foldsSummaries() && foldSummaries->isChecked());
        QVERIFY(!live->data().foldsBranches());
        foldSummaries->trigger();
        QVERIFY(!live->data().foldsSummaries() && !foldSummaries->isChecked());

        // The title bars of all panels, while their own settings stay.
        auto *hide = window.findChild<QAction *>("toolbarHideTitleBars");
        QVERIFY(hide && !hide->isChecked());
        const auto barsInPlace = [&window] {
            int count = 0;
            for (const CellFrame *frame : window.findChildren<CellFrame *>())
                count += frame->isHeaderHidden() ? 0 : 1;
            return count;
        };
        const int all = barsInPlace();
        QVERIFY(all > 0);
        auto *show = window.findChild<QToolButton *>("hiddenTitleBarsButton");
        QVERIFY(show && !show->isEnabled() && show->isChecked());
        window.locks().setUnlocked(window.current(), true);
        QVERIFY(show->isVisible() && !show->isEnabled()); // none is hidden
        hide->trigger();
        QVERIFY(live->data().hidesTitleBars() && hide->isChecked());
        QCOMPARE(barsInPlace(), 0);

        // While the layout is edited they are back, unless that is turned off.
        const auto barsInSight = [&window] {
            int count = 0;
            for (const QWidget *header : window.findChildren<QWidget *>("cellHeader"))
                count += header->isVisible() ? 1 : 0;
            return count;
        };
        const int inSight = barsInSight();
        QVERIFY(inSight > 0);
        QVERIFY(show->isEnabled());
        show->click();
        QVERIFY(!live->data().showsHiddenTitleBars() && !show->isChecked());
        QCOMPARE(barsInSight(), 0);
        show->click();
        QVERIFY(live->data().showsHiddenTitleBars() && show->isChecked());
        QCOMPARE(barsInSight(), inSight);
        window.locks().setUnlocked(window.current(), false);
        QVERIFY(!show->isEnabled());
        QCOMPARE(barsInSight(), 0);
        hide->trigger();
        QVERIFY(!live->data().hidesTitleBars() && !hide->isChecked());
        QCOMPARE(barsInPlace(), all);
        auto *sessions = window.findChild<SessionListPanel *>();
        auto *list = window.findChild<RowListView *>("sessionList");
        QTRY_VERIFY(list->model()->rowCount() > 10);

        QLineEdit *field = bar->searchField();
        QTest::keyClicks(field, "QUETZAL");
        QTRY_COMPARE(live->data().search().text(), QStringLiteral("QUETZAL"));
        QTRY_COMPARE(sessions->counts(), QStringLiteral("1"));
        QTest::keyClicks(field, " nowhere");
        QTRY_COMPARE(sessions->counts(), QString());
        auto *empty = sessions->findChild<MessageView *>();
        QVERIFY(empty && empty->isVisible());

        // A detached dashboard has the same search.
        const QString dashboard = window.current();
        window.detach(dashboard);
        auto *detached = windowNamed("detachedWindow");
        QVERIFY(detached);
        auto *other = detached->findChild<AppToolBar *>("appToolBar");
        QCOMPARE(other->searchField()->text(), QStringLiteral("QUETZAL nowhere"));

        // In both windows the toolbar is over the row of the dashboards.
        for (const AppToolBar *top : {bar, other}) {
            auto *row = top->window()->findChild<QToolBar *>("toolRow");
            QVERIFY(row && row->isVisible());
            QTRY_VERIFY(top->geometry().bottom() < row->geometry().top());
            auto *onTop = top->window()->findChild<QAction *>("stayOnTop");
            QCOMPARE(onTop != nullptr, desktop::canStayOnTop());
            QVERIFY(!onTop || top->actions().contains(onTop));
        }

        other->searchField()->setText("quetzal");
        emit other->searchField()->returnPressed();
        QCOMPARE(field->text(), QStringLiteral("quetzal"));
        QTRY_COMPARE(sessions->counts(), QStringLiteral("1"));

        // View > Toolbar hides it in every window. The key for finding shows it again.
        auto *shown = window.findChild<QAction *>("showToolbar");
        shown->trigger();
        QVERIFY(!shown->isChecked() && !bar->isVisible() && !other->isVisible());
        window.findChild<QAction *>("searchSessions")->trigger();
        QVERIFY(shown->isChecked() && bar->isVisible() && other->isVisible());
        QTRY_VERIFY(field->hasFocus());

        // Escape empties it.
        QTest::keyClick(field, Qt::Key_Escape);
        QVERIFY(field->text().isEmpty());
        QVERIFY(live->data().search().isEmpty());
        QTRY_VERIFY(list->model()->rowCount() > 10);
        window.putBack(dashboard);
        // The button for the pills works once their looks are loaded.
        auto *pills = window.findChild<QAction *>("toolbarCustomizePills");
        QTRY_VERIFY(pills->isEnabled());
        bool isOpened = false;
        inDialog("pillsDialog", [&isOpened](QWidget *dialog) {
            isOpened = true;
            dialog->close();
        });
        pills->trigger();
        QVERIFY(isOpened);
        // The button for the session layouts.
        QString chosen;
        inDialog("sessionLayoutsDialog", [&chosen](QWidget *dialog) {
            chosen = dialog->findChild<QListWidget *>("layoutList")->currentItem()->text();
            dialog->close();
        });
        window.findChild<QAction *>("toolbarSessionLayouts")->trigger();
        QVERIFY(waitUntil([&] { return !chosen.isEmpty(); }));
        QCOMPARE(chosen, live->data().layouts().set().standard().name + " (default)");
        window.close();
    }

    void asksBeforeAnotherCollector()
    {
        const QTemporaryDir folder;
        MainWindow window(AppPaths(folder.path()), live->registry, &live->data());
        window.start();
        QVERIFY(live->connect());
        auto *banner = window.findChild<Banner *>("offerBanner");
        QVERIFY(banner);
        QVERIFY(!banner->isVisible());
        TestBoard other;
        live->addBoard(QStringLiteral("other"), other);
        InMemoryChoice &choice = live->choice;
        choice.known.append({"two", "The office", QStringLiteral("other"), true, {}});
        choice.known[0].isAnswering = false;
        const auto offer = [&](qsizetype index) {
            choice.offer = index;
            emit choice.changed();
        };
        offer(1);
        QVERIFY(banner->isVisible());
        QVERIFY2(banner->text().contains("\"Home\", does not answer. Use \"The office\""),
                 qPrintable(banner->text()));
        QCOMPARE(live->data().collectorName(), QStringLiteral("Home"));
        // Dismissed, it asks again only after the main one has been back.
        banner->findChild<QToolButton *>()->click();
        offer(1);
        QVERIFY(!banner->isVisible());
        offer(-1);
        offer(1);
        QVERIFY(banner->isVisible());
        banner->findChild<QPushButton *>("useOffered")->click();
        QVERIFY(!banner->isVisible());
        QCOMPARE(live->data().collectorName(), QStringLiteral("The office"));
        window.close();
    }

    void saysWhichTokenDoesNotWork()
    {
        FakeForges forges;
        live->board().setForges(&forges);
        const QTemporaryDir folder;
        MainWindow window(AppPaths(folder.path()), live->registry, &live->data());
        window.start();
        auto *banner = window.findChild<Banner *>("forgeBanner");
        QVERIFY(banner);
        QVERIFY(live->connect());
        QVERIFY(!banner->isVisible());

        const auto tell = [&](const QList<ForgeTrouble> &troubles) {
            forges.trouble = troubles;
            live->board().tellForgeTroubles();
            return live->data().forgeTroubles() == troubles;
        };
        const Time now = currentTime();
        const ForgeTrouble github{"github.com", "github", {"example"}, "rejected", now + 1h};
        const ForgeTrouble gitlab{"gitlab.example", "gitlab", {}, "rate_limited", now + 1h};
        QVERIFY(tell({github}));
        QVERIFY(banner->isVisible());
        QCOMPARE(banner->text(), texts::forgeTrouble(github, now));
        const auto *replace = banner->findChild<QPushButton *>("forgeTokens");
        QVERIFY(replace->isVisible());
        QVERIFY(window.findChild<CollectorButton *>()->toolTip().contains(banner->text()));

        // Dismissed, it stays away while the collector only tries again. Another one is news.
        banner->findChild<QToolButton *>()->click();
        QVERIFY(!banner->isVisible());
        ForgeTrouble later = github;
        later.until += 1h;
        QVERIFY(tell({later}));
        QVERIFY(!banner->isVisible());
        QVERIFY(tell({later, gitlab}));
        QVERIFY(banner->isVisible());
        QCOMPARE(banner->text(), texts::forgeTrouble(gitlab, now));
        QVERIFY(tell({}));
        QVERIFY(!banner->isVisible());
        QVERIFY(tell({github})); // it worked meanwhile
        QVERIFY(banner->isVisible());

        // Without the collector nobody knows.
        live->choice.known[0].address = "127.0.0.1:1";
        live->data().client().reconnect();
        QTRY_VERIFY(!banner->isVisible());
        window.close();
        live->board().setForges(nullptr);
    }

    // The whole window, as the program makes it.
    void mainWindow()
    {
        const QTemporaryDir folder;
        MainWindow window(AppPaths(folder.path()), live->registry, &live->data());
        live->windows.setAppActions(window.appActions());
        live->data().start();
        window.start();
        QVERIFY(waitForWindowExposed(&window));
        auto *sessions = window.findChild<RowListView *>("sessionList");
        auto *activity = window.findChild<RowListView *>("activityList");
        QVERIFY(sessions && activity);
        QVERIFY(showTab(&window, "Activity"));
        QTRY_VERIFY(sessions->model()->rowCount() > 10 && activity->model()->rowCount() > 10);
        QVERIFY(window.findChild<CollectorButton *>()->isVisible());

        // What a command could not do is said. Nothing that the user sees changed.
        live->data().setArchived("claude:nobody", true);
        QTRY_VERIFY(window.findChild<QWidget *>("banner")->isVisible());

#ifndef Q_OS_MACOS
        for (const QAction *action : window.menuBar()->actions())
            QVERIFY(action->text() != "&Window");
#else
        auto *menu = window.findChild<QMenu *>("windowMenu");
        QVERIFY(menu);
        QCOMPARE(menu->actions().constFirst()->shortcut(), QKeySequence(Qt::CTRL | Qt::Key_M));
#endif
        window.close();
    }

private:
    void start(const QString &type)
    {
        QVERIFY(live->connect());
        panel = live->make(type);
        panel->resize(600, 400);
        panel->show();
        QVERIFY(waitForWindowExposed(panel.get()));
    }
    RowListView *list(const char *name) const { return panel->findChild<RowListView *>(name); }
    static QString keyOf(const RowListView *view, int row)
    {
        return qobject_cast<RowModel *>(view->model())->keyAt(row);
    }
    // True once there is nothing more to load.
    static bool scrollToEnd(RowListView *view)
    {
        view->scrollToBottom();
        const auto *model = qobject_cast<ActivityModel *>(view->model());
        return model->isComplete() &&
               view->verticalScrollBar()->value() == view->verticalScrollBar()->maximum();
    }
    static QString factsOf(const SessionDetails &details)
    {
        QStringList texts;
        for (const QLabel *label : details.findChildren<QLabel *>())
            texts << label->text();
        return texts.join('\n');
    }
    static QString messageOf(const SessionDetails &details)
    {
        const auto *message = details.findChild<QWidget *>("noSession");
        if (!message || !message->isVisible())
            return {};
        QStringList texts;
        for (const QLabel *label : message->findChildren<QLabel *>())
            texts << label->text();
        return texts.join(QLatin1Char('\n'));
    }

    std::unique_ptr<InMemoryPanels> live;
    std::unique_ptr<PanelWidget> panel;
};

QTEST_MAIN(SessionWindowsTest)
#include "tst_sessionwindows.moc"
