#include "reporter/Questions.h"

#include "reporter/Text.h"
#include "reporter/ToolCall.h"

#include <QJsonArray>

#include <algorithm>

namespace highraven
{

QString askedQuestion(const ToolCall &call)
{
    QString question;
    if (call.tool == u"mcp__ccd_turn__wrap_up")
        question = call.input[u"ask"].toString();
    else if (call.tool == u"AskUserQuestion")
        question = call.input[u"questions"].toArray().at(0)[u"question"].toString();
    return cleanLine(withoutLocalPaths(question));
}

QString replyQuestion(const QString &reply)
{
    static const QString after = QStringLiteral("*_`\"'”’) "); // emphasis and closing quotes
    static const QString before = QStringLiteral("-*>#_` \t"); // and what begins a line of Markdown
    const QString text = reply.trimmed();
    QStringView line = QStringView(text).sliced(text.lastIndexOf(u'\n') + 1).trimmed();
    if (line.startsWith(QLatin1StringView("```")))
        return {};
    while (!line.isEmpty() && after.contains(line.back()))
        line.chop(1);
    if (!line.endsWith(u'?'))
        return {};
    // The line may begin with what the turn did.
    const qsizetype end = std::max(line.lastIndexOf(QLatin1StringView(". ")),
                                   line.lastIndexOf(QLatin1StringView("! ")));
    if (end >= 0)
        line = line.sliced(end + 2);
    while (!line.isEmpty() && before.contains(line.front()))
        line = line.sliced(1);
    return cleanLine(withoutLocalPaths(line.toString()));
}

} // namespace highraven
