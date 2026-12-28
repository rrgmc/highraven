// The cases of the session layouts that the phone apps share (tests/cases/README.md): which
// branches of a session have a line, and what the line of all pull requests says, read from what
// the desktop's row draws of them.
#include "support/SharedCases.h"
#include "ui/rows/SessionLines.h"
#include "ui/rows/SessionParts.h"

#include <QRegularExpression>
#include <QTest>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;

namespace
{

constexpr int kPlenty = 6000; // room for every part in full

struct Drawn {
    QJsonObject line;
    int more = 0;
    int problems = 0;
};

// The name comes first, then a badge for each pull request and tag, each with the bar of its
// checks, then the bar of the commit's own, and at the end how many more branches there are.
Drawn drawnOf(const std::vector<RowPart> &parts)
{
    static const QRegularExpression rest(u"^\\+(\\d+) more(?:, (\\d+) with a problem)?$"_s);
    Drawn drawn;
    QJsonArray pulls;
    QJsonArray tags;
    QJsonArray bars;
    QString badge; // the last one, until its bar
    for (const RowPart &part : parts) {
        if (part.kind == RowPart::Kind::Badge) {
            badge = part.text;
            if (badge.startsWith(u'#'))
                pulls.append(badge.sliced(1).toInt());
            else
                tags.append(badge);
        } else if (part.kind == RowPart::Kind::Segments) {
            bars.append(badge.isEmpty() ? u"commit"_s : badge);
            badge.clear();
        } else if (const auto more = rest.match(part.text); more.hasMatch()) {
            drawn.more = more.captured(1).toInt();
            drawn.problems = more.captured(2).toInt();
        }
    }
    const QStringList title = parts.empty() ? QStringList() : parts.front().text.split(u" · "_s);
    drawn.line.insert("name"_L1, title.value(0));
    if (title.size() > 1)
        drawn.line.insert("branch"_L1, title.at(1));
    if (!parts.empty() && parts.front().look == Look::SmallFaint)
        drawn.line.insert("faded"_L1, true);
    for (const auto &[key, values] :
         {std::pair{"pulls"_L1, pulls}, std::pair{"tags"_L1, tags}, std::pair{"bars"_L1, bars}}) {
        if (!values.isEmpty())
            drawn.line.insert(key, values);
    }
    return drawn;
}

QString nameOf(const QColor &color)
{
    return color == rowcolors::bad         ? u"failed"_s
           : color == rowcolors::attention ? u"running"_s
           : color == rowcolors::neutral   ? u"queued"_s
                                           : u"passed"_s;
}

// The bar comes first, with its percentage and the time left, then a badge or a text for each item.
QJsonObject summaryOf(const std::vector<RowPart> &parts)
{
    static const QRegularExpression percent(u"^(\\d+)%$"_s);
    QJsonObject summary{{"bar"_L1, QJsonValue::Null}};
    QJsonArray items;
    for (const RowPart &part : parts) {
        if (part.kind == RowPart::Kind::Segments) {
            QJsonObject bar;
            for (const auto &[color, count] : part.segments)
                bar.insert(nameOf(color), count);
            summary.insert("bar"_L1, bar);
        } else if (const auto share = percent.match(part.text); share.hasMatch()) {
            summary.insert("percent"_L1, share.captured(1).toInt());
        } else if (part.text.startsWith(u'~') || part.text.startsWith(u'<')) {
            summary.insert("left"_L1, part.text);
        } else {
            items.append(part.text);
        }
    }
    summary.insert("items"_L1, items);
    return summary;
}

} // namespace

class BranchCasesTest : public QObject
{
    Q_OBJECT

private slots:
    void choosesBranches_data()
    {
        addSharedCases(u"branches.json"_s, {u"now"_s, u"choices"_s, u"session"_s});
    }

    void choosesBranches()
    {
        const QJsonObject input = caseInput();
        const Time now = timeFromText(input.value("now"_L1).toString());
        QVERIFY(isSet(now));
        const Session session = Session::fromJson(input.value("session"_L1).toObject());
        const SessionLook look = SessionLook::fromJson(input.value("choices"_L1).toObject());
        SessionRow row;
        row.session = std::make_shared<const KnownSession>(KnownSession{session});

        QJsonArray lines;
        int more = 0;
        int problems = 0;
        const RowStyle style{QFont(), QPalette()};
        for (const SessionLine &line : sessionlines::linesOf(row, look, false, now)) {
            if (line.kind != SessionLine::Kind::Repository)
                continue;
            RowDrawing drawing;
            RowLine place(drawing, style, 0, kPlenty, 0, 20);
            SessionParts::addRepoLine(place, session, SessionParts::RepoLook(look), line.index, now,
                                      line.rest);
            const Drawn drawn = drawnOf(drawing.parts);
            lines.append(drawn.line);
            more += drawn.more;
            problems += drawn.problems;
        }
        COMPARE_WITH_CASE(
            (QJsonObject{{"lines"_L1, lines}, {"more"_L1, more}, {"problems"_L1, problems}}));
    }

    void sumsUpPullRequests_data()
    {
        addSharedCases(u"pulls_summary.json"_s, {u"now"_s, u"session"_s});
    }

    void sumsUpPullRequests()
    {
        const QJsonObject input = caseInput();
        const Time now = timeFromText(input.value("now"_L1).toString());
        QVERIFY(isSet(now));
        const Session session = Session::fromJson(input.value("session"_L1).toObject());
        if (!SessionParts::hasPullsSummary(session, now)) {
            COMPARE_WITH_CASE(QJsonValue::Null);
            return;
        }
        RowDrawing drawing;
        const RowStyle style{QFont(), QPalette()};
        RowLine line(drawing, style, 0, kPlenty, 0, 20);
        SessionParts::addPullsSummary(line, session, now);
        COMPARE_WITH_CASE(summaryOf(drawing.parts));
    }
};

QTEST_MAIN(BranchCasesTest)
#include "tst_branchcases.moc"
