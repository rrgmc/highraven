#pragma once

#include "InMemoryPanels.h"
#include "support/Wait.h"
#include "ui/panels/SessionListPanel.h"

namespace highraven::testing
{

// A test of the session list over an in-memory synchronous Board + CollectorData with three
// sessions (no loopback HTTPS/TLS server, no QNetworkAccessManager thread, no SSE timers).
class InMemorySessionPanelFixture : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QApplication::setStyle(new mirante::AppStyle); }

    void init() { setUp({}); }

    void cleanup()
    {
        panel.reset();
        live.reset();
    }

protected:
    void setUp(const InMemoryPanels::Config &config)
    {
        panel.reset();
        live.reset();
        live = std::make_unique<InMemoryPanels>(config);
        const Time now = live->now();
        one = std::make_unique<Script>("one");
        two = std::make_unique<Script>("two");
        three = std::make_unique<Script>("three", "example/site");
        QList<Event> events;
        const auto titled = [&](Event event, const QString &title) {
            event.title = title;
            event.titleSource = TitleSource::Custom;
            events << event;
        };
        titled(one->start(now - std::chrono::hours(1)), "First");
        titled(two->start(now - std::chrono::minutes(50)), "Second");
        titled(three->start(now - std::chrono::minutes(40)), "Third");
        events << one->turn(now - std::chrono::minutes(30))
               << two->turn(now - std::chrono::minutes(9))
               << one->question(now - std::chrono::minutes(5), "Which of the two?");
        Event link = two->event(EventType::PullRequestLink, now - std::chrono::minutes(8));
        link.prUrls = QStringList{"https://github.com/example/shop/pull/7"};
        events << link;
        live->board().apply(events);
    }

    // The only session of "example/try", hidden and with nothing for 20 days.
    void addOldProject()
    {
        Script old("old", "example/try");
        live->board().apply({old.start(live->now() - std::chrono::days(20))});
        live->board().setArchived(old.key(), true);
    }

    void start(const QJsonObject &settings = {})
    {
        QVERIFY(live->connect());
        panel = live->make("sessions", settings);
        show();
    }
    void show()
    {
        panel->resize(700, 400);
        panel->show();
        QVERIFY(waitForWindowExposed(panel.get()));
    }
    RowListView *list() const { return panel->findChild<RowListView *>("sessionList"); }
    SessionListPanel *sessions() const { return qobject_cast<SessionListPanel *>(panel.get()); }
    QStringList titles() const
    {
        QStringList texts;
        for (int row = 0; row < list()->model()->rowCount(); ++row)
            texts << list()->model()->index(row, 0).data().toString();
        return texts;
    }
    Session session(const Script &script) const
    {
        const SessionPointer known = live->data().find(script.key());
        return known ? known->session : Session();
    }
    void click(const QString &text) const
    {
        QTest::mouseClick(list()->viewport(), Qt::LeftButton, Qt::NoModifier,
                          middleOf(list(), text));
    }

    std::unique_ptr<InMemoryPanels> live;
    std::unique_ptr<Script> one;
    std::unique_ptr<Script> two;
    std::unique_ptr<Script> three;
    std::unique_ptr<mirante::PanelWidget> panel;
};

} // namespace highraven::testing
