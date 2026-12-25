// The bell in the line of a session that sent a notification: from the collector's notice to the
// row, and until it was dismissed or its question answered.
#include "InMemorySessionPanelFixture.h"
#include "support/VirtualTime.h"
#include "ui/data/NoticeMarks.h"
#include "ui/rows/RowDelegate.h"

#include <QJsonArray>
#include <QSignalSpy>

#include <algorithm>
#include <optional>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;

class NoticeBellTest : public InMemorySessionPanelFixture
{
    Q_OBJECT

public:
    static void initMain() { VirtualTime::installForGui(); }

private slots:
    void untilTheAnswer()
    {
        start({{"group", QJsonArray()}});
        QVERIFY(!bellOf("First"));
        live->board().tick(); // it has asked for five minutes
        QVERIFY(bellOf("First"));
        QVERIFY(!bellOf("Second"));
        const RowPart bell = *bellOf("First");
        QCOMPARE(bell.colour, rowcolours::notified);
        QVERIFY(bell.toolTip.startsWith("Sent a notification: "));
        QVERIFY(bell.toolTip.endsWith("\nNeeds input: Which of the two?"));

        // It stays when all is loaded again.
        QSignalSpy reloaded(&live->data(), &CollectorData::reloaded);
        live->data().client().reconnect();
        QVERIFY(!reloaded.isEmpty());
        QVERIFY(bellOf("First"));

        live->board().apply({one->turn(live->now())});
        QVERIFY(!bellOf("First"));
    }

    // Closed on any device, which tells the collector so.
    void untilItIsDismissed()
    {
        live->board().tick(); // before this program listens
        start({{"group", QJsonArray()}});
        QVERIFY(bellOf("First"));
        const qint64 id = live->data().noticeOf(one->key())->id;
        live->data().client().send("POST", "/notices/handled", {{"notices", QJsonArray{id}}}, this,
                                   [](const auto &) {});
        QVERIFY(!bellOf("First"));
        QCOMPARE(session(*one).state, SessionState::NeedsInput); // which changes nothing else
        // Not when all is loaded again either.
        QSignalSpy reloaded(&live->data(), &CollectorData::reloaded);
        live->data().client().reconnect();
        QVERIFY(!reloaded.isEmpty());
        QVERIFY(staysFalse([this] { return bellOf("First").has_value(); }, 200ms));
    }

    // The row asks to be drawn again when its time is over.
    void forAShortTime()
    {
        start({{"group", QJsonArray()}});
        QCOMPARE(drawingOf("First").lasts, 0ms);
        live->board().tick();
        QVERIFY(bellOf("First"));
        const auto lasts = drawingOf("First").lasts;
        QVERIFY(lasts > 0ms);
        QVERIFY(lasts <= NoticeMarks::kShown + 1min); // the collector's clock can be ahead
        QCOMPARE(drawingOf("Third").lasts, 0ms);
    }

private:
    RowDrawing drawingOf(const QString &title) const
    {
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        return delegate->arrange(indexOf(list(), title), 1400, 1400, delegate->styleOf(*list()));
    }
    std::optional<RowPart> bellOf(const QString &title) const
    {
        const RowDrawing drawing = drawingOf(title);
        const auto bell =
            std::ranges::find(drawing.parts, icons::Icon::Notifications, &RowPart::icon);
        return bell == drawing.parts.end() ? std::nullopt : std::optional(*bell);
    }
};

QTEST_MAIN(NoticeBellTest)
#include "tst_noticebell.moc"
