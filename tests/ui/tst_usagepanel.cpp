// The panel with the usage of the accounts, over the real collector.
#include "LivePanels.h"
#include "ui/data/Texts.h"
#include "ui/data/UsageModel.h"
#include "ui/panels/UsagePanel.h"
#include "ui/rows/UsageDelegate.h"
#include "ui/sessions/UsageSettingsDialog.h"
#include "ui/style/MessageView.h"

#include <QAccessible>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QJsonArray>
#include <QLabel>
#include <QPushButton>
#include <QToolButton>

#include <algorithm>
#include <memory>
#include <vector>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;
using Trouble = UsageReading::Trouble;

class UsagePanelTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QApplication::setStyle(new AppStyle); }

    void init()
    {
        live = std::make_unique<LivePanels>();
        const auto session = [&](const QString &id, const QString &agent, const QString &account) {
            Script script(id);
            Event event = script.start(live->now() - 20min);
            event.agent = agent;
            event.account.clear();
            event.accountId = account;
            event.accountPlace = u"~/."_s + agent;
            return event;
        };
        live->board().apply({session(u"one"_s, u"claude"_s, u"a1"_s),
                             session(u"two"_s, u"claude"_s, u"a1"_s),
                             session(u"three"_s, u"codex"_s, u"b2"_s)});
        live->board().setAccountName(u"a1"_s, u"work"_s);
        QVERIFY(live->connect());
        QTRY_COMPARE(live->data().usageState(), CollectorData::UsageState::Loaded);
    }
    void cleanup()
    {
        panel.reset();
        live.reset();
    }

    void showsTheAccounts()
    {
        open();
        take({claude(), codex()});
        QTRY_COMPARE(titles(), (QStringList{u"work"_s, u"5 hours"_s, u"Week"_s,
                                            u"Week \u00B7 Fable"_s, u"~/.codex \u00B7 laptop"_s,
                                            u"30 days"_s}));
        const UsageModel &rows = model();
        QCOMPARE(rows.at(0)->sessions, 2);
        QCOMPARE(rows.at(4)->sessions, 1);
        const QStringList shown = textsOf(1);
        QVERIFY(shown.contains(u"24%"_s));
        QVERIFY2(shown.last().startsWith("starts again"_L1), qPrintable(shown.join(u'|')));
        // In words too.
        const auto *list = view();
        const QString spoken =
            list->model()->index(1, 0).data(Qt::AccessibleTextRole).toString();
        QVERIFY2(spoken.startsWith("5 hours: 24% used, starts again"_L1), qPrintable(spoken));

        // One more session, and one less.
        Script more(u"four"_s);
        Event event = more.start(live->now());
        event.account.clear();
        event.accountId = u"a1"_s;
        live->board().apply({event});
        QTRY_COMPARE(rows.at(0)->sessions, 3);
        live->board().setArchived(u"claude:four"_s, true);
        QTRY_COMPARE(rows.at(0)->sessions, 2);
    }

    // The colour says nothing alone.
    void aLimitThatIsNearlyFull()
    {
        UsageReading reading = claude();
        reading.limits = {{.minutes = 60, .used = 79},
                          {.minutes = 300, .used = 80},
                          {.minutes = 1440, .used = 95}};
        open();
        take({reading});
        QTRY_COMPARE(titles(), (QStringList{u"work"_s, u"Hour"_s, u"5 hours"_s, u"Day"_s}));
        const QList<QColor> colours{rowcolours::busy, rowcolours::attention, rowcolours::bad};
        for (int row = 1; row <= 3; ++row) {
            const RowPart meter = partOf(row, RowPart::Kind::Meter);
            QCOMPARE(meter.colour, colours.at(row - 1));
            QCOMPARE(meter.share, *reading.limits.at(row - 1).used / 100.0);
            QCOMPARE(textOf(row, u"%1%"_s.arg(*reading.limits.at(row - 1).used)).look,
                     row == 1 ? Look::Plain : Look::Strong);
        }
    }

    // Nothing that is not known looks like a number.
    void whatIsNotKnown()
    {
        UsageReading reading = claude();
        reading.takenAt = live->now() - 50min;
        reading.limits = {{.minutes = 300, .used = 24, .resetsAt = live->now() - 5min},
                          {.minutes = 10080}};
        open();
        take({reading});
        QTRY_COMPARE(titles().size(), 3);
        for (const int row : {1, 2}) {
            for (const RowPart &part : drawingOf(row).parts) {
                QVERIFY(part.kind != RowPart::Kind::Meter);
                QVERIFY2(!part.text.contains(u'%'), qPrintable(part.text));
            }
            QVERIFY(drawingOf(row).isFaded); // it is old as well
        }
        QVERIFY(textsOf(1).last().endsWith("not read since"_L1));
        QCOMPARE(textsOf(2).last(), u"unknown"_s);
        QVERIFY2(textsOf(0).join(u'|').contains("read 50 min ago"_L1),
                 qPrintable(textsOf(0).join(u'|')));
        // The day before is told by its date.
        UsageLimit limit = reading.limits.first();
        const QString old = texts::usageOf(limit, limit.resetsAt + 48h);
        QVERIFY2(old.startsWith("started again on "_L1), qPrintable(old));
    }

    // A limit starts again while the panel is open, and nobody has read it since.
    void timeGoesOn()
    {
        UsageReading reading = claude();
        reading.limits = {{.minutes = 300, .used = 24, .resetsAt = currentTime() + 2s}};
        open();
        take({reading});
        QTRY_COMPARE(titles().size(), 2);
        QCOMPARE(model().at(1)->shown, UsageLimit::Shown::Used);
        QTRY_VERIFY(currentTime() > reading.limits.first().resetsAt);
        emit live->data().clockTicked();
        QCOMPARE(model().at(1)->shown, UsageLimit::Shown::StartedAgain);
    }

    void troubles_data()
    {
        QTest::addColumn<UsageReading::Trouble>("trouble");
        QTest::addColumn<QString>("says");
        QTest::newRow("no plan") << Trouble::NoPlan << u"No plan with limits"_s;
        QTest::newRow("unreadable") << Trouble::Unreadable
                                    << u"Claude Code's answer cannot be read"_s;
        QTest::newRow("no answer") << Trouble::NoAnswer << u"No answer"_s;
        QTest::newRow("limits without one") << Trouble::None
                                            << u"Claude Code's answer cannot be read"_s;
    }
    void troubles()
    {
        QFETCH(UsageReading::Trouble, trouble);
        QFETCH(QString, says);
        UsageReading reading = claude();
        reading.limits.clear();
        reading.trouble = trouble;
        open();
        live->data().setUsage(CollectorData::UsageState::Loaded, {reading});
        QCOMPARE(titles(), (QStringList{u"work"_s, says}));
        QCOMPARE(textsOf(1), QStringList{says});
    }

    // The time goes first, then the bar gets short. Nothing runs into another or out of the panel.
    void narrow()
    {
        open();
        take({claude(), codex()});
        QTRY_COMPARE(titles().size(), 6);
        bool hadTime = true;
        for (const int width : {900, 600, 420, 320, 240, 180}) {
            for (int row = 0; row < model().rowCount(); ++row) {
                const RowDrawing drawing = drawingOf(row, width);
                int end = 0;
                for (const RowPart &part : drawing.parts)
                    QVERIFY(part.rect.left() >= 0 && part.rect.right() <= width);
                std::vector<RowPart> parts = drawing.parts;
                std::ranges::sort(parts, {}, [](const RowPart &part) { return part.rect.left(); });
                for (const RowPart &part : parts) {
                    QVERIFY2(part.rect.left() >= end, qPrintable(part.text));
                    end = part.rect.right();
                }
                QVERIFY(!parts.empty());
            }
            const auto heading = drawingOf(0, width).parts;
            QVERIFY(std::ranges::any_of(heading, [&](const RowPart &part) {
                return part.text.contains(texts::age(model().at(0)->takenAt, currentTime()));
            }));
            const auto parts = drawingOf(1, width).parts;
            QVERIFY(std::ranges::any_of(
                parts, [](const RowPart &part) { return part.text == "24%"_L1; }));
            // It is in the tooltip in any case.
            QVERIFY(parts.front().toolTip.contains("starts again"_L1));
            const bool hasTime = parts.size() == 4;
            QVERIFY(hadTime || !hasTime); // once gone it does not come back
            hadTime = hasTime;
        }
        QVERIFY(!hadTime);
    }

    void itsSettings()
    {
        open();
        take({claude(), codex()});
        QTRY_COMPARE(titles().size(), 6);
        panel->setSettings({{"model_limits"_L1, false}, {"later"_L1, 1}});
        QCOMPARE(titles(), (QStringList{u"work"_s, u"5 hours"_s, u"Week"_s,
                                        u"~/.codex \u00B7 laptop"_s, u"30 days"_s}));
        QCOMPARE(panel->settings()["later"_L1], QJsonValue(1));
        // By name the other one is first, though it is the emptier.
        live->board().setAccountName(u"b2"_s, u"home"_s);
        QTRY_VERIFY(titles().contains(u"home"_s));
        QCOMPARE(titles().first(), u"work"_s);
        panel->setSettings({{"order"_L1, "name"_L1}});
        QCOMPARE(titles().first(), u"home"_s);

        // An agent that has only limits of models keeps them.
        UsageReading models = codex();
        models.limits = {{.minutes = 300, .scope = u"Some models"_s, .used = 5}};
        live->data().setUsage(CollectorData::UsageState::Loaded, {models});
        panel->setSettings({{"model_limits"_L1, false}});
        QCOMPARE(titles().size(), 2);

        // In the window.
        const auto choose = [this](auto change) {
            inDialog(u"usageSettingsDialog"_s, [change](QWidget *dialog) {
                change(dialog);
                dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
            });
            panel->edit();
        };
        QSignalSpy told(panel.get(), &PanelWidget::settingsChanged);
        panel->setSettings({{"later"_L1, 1}});
        choose([](QWidget *dialog) {
            auto *order = dialog->findChild<QComboBox *>(u"order"_s);
            order->setCurrentIndex(1);
            dialog->findChild<QCheckBox *>(u"modelLimits"_s)->setChecked(false);
            dialog->findChild<QCheckBox *>(u"dashboardFilter"_s)->setChecked(false);
        });
        QCOMPARE(told.size(), 1);
        QCOMPARE(panel->settings(), (QJsonObject{{"later"_L1, 1},
                                                 {"order"_L1, "name"_L1},
                                                 {"model_limits"_L1, false},
                                                 {"dashboard_filter"_L1, false}}));
        choose([](QWidget *) {});
        QCOMPARE(panel->settings()["order"_L1], QJsonValue("name"_L1));
    }

    // Those around it narrow it by the account and the agent alone.
    void filters()
    {
        open();
        take({claude(), codex()});
        QTRY_COMPARE(titles().size(), 6);
        const auto only = [](const QString &field, const QString &value) {
            return QJsonObject{{field, QJsonObject{{"include"_L1, QJsonArray{value}}}}};
        };
        const auto *button = qobject_cast<QToolButton *>(panel->headerWidget());
        panel->setOuterFilters(only(u"project"_s, u"nothing"_s), only(u"state"_s, u"error"_s));
        QCOMPARE(titles().size(), 6);
        QCOMPARE(button->toolTip().contains("nothing"_L1), false);
        panel->setOuterFilters(only(u"agent"_s, u"codex"_s), {});
        QCOMPARE(titles().size(), 2);
        panel->setSettings({{"dashboard_filter"_L1, false}});
        QCOMPARE(titles().size(), 6);
        panel->setOuterFilters({}, only(u"account"_s, u"work"_s));
        QCOMPARE(titles().size(), 4);
        panel->setSettings({{"filter"_L1, only(u"agent"_s, u"codex"_s)}});
        QCOMPARE(titles().size(), 0);
        panel->setOuterFilters({}, {});
        QCOMPARE(titles().size(), 2);
        // Nothing left by a quick filter says so.
        panel->setSettings({});
        panel->setOuterFilters({}, only(u"account"_s, u"other"_s));
        QVERIFY(says().contains("quick filters"_L1));
    }

    void anEmptyOneSaysWhy()
    {
        open();
        QVERIFY2(says().startsWith("No usage was read yet"_L1), qPrintable(says()));
        live->data().setUsage(CollectorData::UsageState::TooOld);
        QVERIFY2(says().contains("is too old for this"_L1), qPrintable(says()));
        live->data().setUsage(CollectorData::UsageState::Failed);
        QVERIFY2(says().contains("cannot be loaded"_L1), qPrintable(says()));
        live->data().setUsage(CollectorData::UsageState::Loaded, {claude()});
        QCOMPARE(titles().size(), 4);
        QVERIFY(view()->isVisible());
    }

private:
    UsageReading claude() const
    {
        UsageReading reading;
        reading.agent = u"claude"_s;
        reading.accountId = u"a1"_s;
        reading.accountPlace = u"~/.claude"_s;
        reading.machine = u"laptop"_s;
        reading.takenAt = live->now();
        reading.limits = {
            {.minutes = 300, .used = 24, .resetsAt = live->now() + 2h},
            {.minutes = 10080, .used = 40, .resetsAt = live->now() + 72h},
            {.minutes = 10080, .scope = u"Fable"_s, .used = 3, .resetsAt = live->now() + 72h}};
        return reading;
    }
    UsageReading codex() const
    {
        UsageReading reading = claude();
        reading.agent = u"codex"_s;
        reading.accountId = u"b2"_s;
        reading.accountPlace = u"~/.codex"_s;
        reading.limits = {{.minutes = 43200, .used = 12, .resetsAt = live->now() + 480h}};
        return reading;
    }
    // As a watcher sends them.
    void take(const QList<UsageReading> &readings)
    {
        live->board().usage().take(readings, 1, u"laptop"_s);
    }
    void open()
    {
        panel = live->make(u"usage"_s);
        panel->resize(700, 300);
        panel->show();
    }
    RowListView *view() const { return panel->findChild<RowListView *>(u"usageList"_s); }
    const UsageModel &model() const { return *qobject_cast<UsageModel *>(view()->model()); }
    QStringList titles() const
    {
        QStringList titles;
        for (int row = 0; row < model().rowCount(); ++row)
            titles << model().index(row).data().toString();
        return titles;
    }
    RowDrawing drawingOf(int row, int width = 700) const
    {
        const auto *delegate = qobject_cast<RowDelegate *>(view()->itemDelegate());
        return delegate->arrange(model().index(row), width, width, delegate->styleOf(*view()));
    }
    // From left to right.
    QStringList textsOf(int row) const
    {
        std::vector<RowPart> parts = drawingOf(row).parts;
        std::ranges::sort(parts, {}, [](const RowPart &part) { return part.rect.left(); });
        QStringList all;
        for (const RowPart &part : parts) {
            if (!part.text.isEmpty())
                all << part.text;
        }
        return all;
    }
    RowPart partOf(int row, RowPart::Kind kind) const
    {
        for (const RowPart &part : drawingOf(row).parts) {
            if (part.kind == kind)
                return part;
        }
        return {};
    }
    RowPart textOf(int row, const QString &text) const
    {
        for (const RowPart &part : drawingOf(row).parts) {
            if (part.text == text)
                return part;
        }
        return {};
    }
    // What stands in place of the list.
    QString says() const
    {
        const auto *message = panel->findChild<MessageView *>(u"emptyPanel"_s);
        if (!message || !message->isVisible())
            return {};
        QStringList all;
        for (const QLabel *label : message->findChildren<QLabel *>())
            all << label->text();
        return all.join(u'\n').trimmed();
    }

    std::unique_ptr<LivePanels> live;
    std::unique_ptr<PanelWidget> panel;
};

QTEST_MAIN(UsagePanelTest)
#include "tst_usagepanel.moc"
