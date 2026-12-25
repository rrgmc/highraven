// Several hundred sessions in ten panels must stay quick. The times themselves are printed, to be
// read in a quiet run of this test alone; timing assertions run only with HIGHRAVEN_CHECK_TIMINGS=1.
#include "LivePanels.h"
#include "samples/SampleSessions.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QPixmap>
#include <QScrollBar>
#include <QSignalSpy>

using namespace highraven;
using namespace highraven::testing;

namespace
{

constexpr int kSessions = 600;
constexpr int kPanels = 10;

bool checkTimings()
{
    return qEnvironmentVariableIntValue("HIGHRAVEN_CHECK_TIMINGS") != 0;
}

bool isWithin(qint64 ms, qint64 limit)
{
#ifdef HIGHRAVEN_SANITIZED
    limit *= 100;
#elif defined(QT_DEBUG)
    limit *= 10;
#endif
    return ms < limit;
}

} // namespace

class ManySessionsTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QApplication::setStyle(new AppStyle);
        SessionLayoutSet layouts;
        const QString quiet = layouts.add("Quiet", {.summary = false});
        live.data().layouts().change(layouts);
        const QList<QJsonObject> settings{
            {},
            {{"group", QJsonArray{"category", "state"}}},
            {{"group", QJsonArray()}, {"order", "last_activity"}},
            {{"group", QJsonArray{"state"}}, {"layout", quiet}},
            {{"group", QJsonArray{"project"}}, {"layout", "compact"}},
            {{"group", QJsonArray{"machine", "account", "project"}}},
        };
        for (int i = 0; i < kPanels; ++i) {
            panels.push_back(live.make("sessions", settings.at(i % settings.size())));
            panels.back()->resize(i % 2 == 0 ? 700 : 380, 900);
            panels.back()->show();
            QVERIFY(waitForWindowExposed(panels.back().get()));
        }
        sessions = samples::many(kSessions, currentTime());
    }

    void all()
    {
        const qint64 fill = time([this] {
            for (const Session &session : std::as_const(sessions))
                live.data().put(session);
            settle();
        });
        for (const auto &panel : panels)
            QVERIFY(list(*panel)->model()->rowCount() >= kSessions);
        qInfo("%d sessions into %d panels: %lld ms", kSessions, kPanels, (long long)fill);
        if (checkTimings())
            QVERIFY(isWithin(fill, 10000));

        // What a working agent does: one session changes, several times a second.
        constexpr int changes = 50;
        const qint64 one = time([this] {
            for (int i = 0; i < changes; ++i) {
                Session &session = sessions[i * 7 % kSessions];
                session.lastEventAt = currentTime();
                session.summary = QStringLiteral("Change %1").arg(i);
                session.state = i % 3 == 0 ? SessionState::NeedsInput : SessionState::Working;
                live.data().put(session);
                settle();
            }
        });
        qInfo("one change in all panels, painted: %.1f ms", double(one) / changes);
        if (checkTimings())
            QVERIFY(isWithin(one / changes, 500));

        // The same with nothing to paint: what the models and the views do.
        for (const auto &panel : panels)
            panel->setUpdatesEnabled(false);
        const qint64 unpainted = time([this] {
            for (int i = 0; i < changes; ++i) {
                Session &session = sessions[i * 7 % kSessions];
                session.lastEventAt = currentTime();
                session.summary = QStringLiteral("Another %1").arg(i);
                live.data().put(session);
                settle();
            }
        });
        for (const auto &panel : panels)
            panel->setUpdatesEnabled(true);
        qInfo("the same, not painted: %.1f ms", double(unpainted) / changes);

        RowListView *view = list(*panels.front());
        constexpr int steps = 50;
        const qint64 scroll = time([&] {
            for (int i = 0; i < steps; ++i) {
                view->verticalScrollBar()->setValue(view->verticalScrollBar()->maximum() * i /
                                                    steps);
                view->viewport()->grab();
            }
        });
        qInfo("one painting of a panel: %.1f ms", double(scroll) / steps);
        if (checkTimings())
            QVERIFY(isWithin(scroll / steps, 200));

        const QModelIndex top = view->indexAt(QPoint(5, 5));
        const QModelIndex low = view->indexAt(QPoint(5, view->viewport()->height() - 5));
        const auto dotOf = [view](const QModelIndex &index) {
            return QRect(view->visualRect(index).center(), QSize(4, 4));
        };
        const qint64 fades = time([&] {
            for (int i = 0; i < steps; ++i)
                view->viewport()->repaint(QRegion(dotOf(top)) + dotOf(low));
        });
        qInfo("one step of the fading dots of two sessions: %.1f ms", double(fades) / steps);

        const qint64 resize = time([&] {
            for (int i = 0; i < steps; ++i) {
                panels.front()->resize(500 + i * 5, 900);
                settle(true);
            }
        });
        qInfo("one step of resizing a panel: %.1f ms", double(resize) / steps);
        if (checkTimings())
            QVERIFY(isWithin(resize / steps, 200));
    }

private:
    static RowListView *list(const QWidget &panel)
    {
        return panel.findChild<RowListView *>("sessionList");
    }
    template <typename Does>
    static qint64 time(Does does)
    {
        QElapsedTimer timer;
        timer.start();
        does();
        return timer.elapsed();
    }
    // Until the change has reached the panels and they are painted: the data tells of it from the
    // event loop.
    void settle(bool isResize = false)
    {
        if (!isResize) {
            const QSignalSpy told(&live.data(), &CollectorData::sessionsChanged);
            (void)waitUntil([&] { return !told.isEmpty(); }, std::chrono::seconds(5));
        }
        QCoreApplication::processEvents();
    }

    LivePanels live; // its collector is never asked
    std::vector<std::unique_ptr<PanelWidget>> panels;
    QList<Session> sessions;
};

QTEST_MAIN(ManySessionsTest)
#include "tst_manysessions.moc"
