// What a line shows of news that I have not seen, in the cases that the phone apps share
// (tests/cases/README.md), read from what the desktop's row draws.
#include "support/SharedCases.h"
#include "support/TimeZoneOf.h"
#include "ui/data/SessionContext.h"
#include "ui/data/SessionListModel.h"
#include "ui/rows/SessionDelegate.h"

#include <QTest>

#include <algorithm>
#include <memory>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;

namespace
{

class FixedTime : public SessionContext
{
public:
    explicit FixedTime(Time now) : m_now(now) {}

    Time asOf() const override { return m_now; }
    bool isLive() const override { return true; }
    const PillLooks &looks() const override { return m_looks; }
    const AttentionChoices &attention() const override { return m_attention; }
    const GroupColors &groupColors() const override { return m_colors; }
    const Notice *noticeOf(const QString & /*session*/) const override { return nullptr; }

private:
    const Time m_now;
    const PillLooks m_looks;
    const AttentionChoices m_attention;
    const GroupColors m_colors;
};

class OneSession : public SessionRowModel
{
public:
    explicit OneSession(const Session &session)
    {
        SessionRow row;
        row.key = session.id;
        row.session = std::make_shared<const KnownSession>(KnownSession{session});
        setRows({row});
    }
};

} // namespace

class UnseenCasesTest : public QObject
{
    Q_OBJECT

private slots:
    void saysWhatIsNew_data()
    {
        addSharedCases(u"unseen.json"_s, {u"session"_s, u"now"_s, u"utc_offset"_s});
    }

    void saysWhatIsNew()
    {
        const QJsonObject input = caseInput();
        const TimeZoneOf here(input.value("utc_offset"_L1).toString());
        const Time now = timeFromText(input.value("now"_L1).toString());
        QVERIFY(isSet(now));
        const Session session = Session::fromJson(input.value("session"_L1).toObject());
        QVERIFY(!session.title.isEmpty());

        const FixedTime context(now);
        const OneSession model(session);
        const SessionDelegate delegate(model, context);
        const RowDrawing drawing =
            delegate.arrange(model.index(0), 1000, 1000, RowStyle{QFont(), QPalette()});
        const auto title = std::ranges::find(drawing.parts, session.title, &RowPart::text);
        QVERIFY(title != drawing.parts.end());
        QCOMPARE(title->look, Look::Bold);
        QCOMPARE(title->toolTip, session.title);
        const auto badge = std::ranges::find_if(drawing.parts, [](const RowPart &part) {
            return part.isSolid && part.color == rowcolors::news;
        });
        const RowPart news = badge == drawing.parts.end() ? RowPart() : *badge;
        const auto textOrNull = [](const QString &text) {
            return text.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(text);
        };
        // Of all that is said, only what the news adds.
        Session seen = session;
        seen.unseenSince = kNoTime;
        const OneSession plain(seen);
        const auto saidOf = [](const SessionRowModel &of) {
            return of.index(0).data(Qt::AccessibleTextRole).toString().split(u", "_s);
        };
        QStringList said = saidOf(model);
        for (const QString &usual : saidOf(plain))
            QVERIFY(said.removeOne(usual));
        COMPARE_WITH_CASE((QJsonObject{
            {"badge"_L1, textOrNull(news.text)},
            {"tooltip"_L1, textOrNull(news.toolTip)},
            {"said"_L1, textOrNull(said.join(u", "_s))}}));
    }
};

QTEST_MAIN(UnseenCasesTest)
#include "tst_unseencases.moc"
