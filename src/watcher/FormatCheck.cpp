#include "watcher/FormatCheck.h"

namespace highraven
{

using namespace Qt::StringLiterals;

QString toText(Reading reading)
{
    switch (reading) {
    case Reading::Hooks:
        return u"hooks"_s;
    case Reading::ToolCalls:
        return u"tool_calls"_s;
    case Reading::TaskList:
        return u"task_list"_s;
    case Reading::Question:
        return u"question"_s;
    case Reading::PullRequests:
        return u"pull_requests"_s;
    case Reading::AppLink:
        return u"app_link"_s;
    case Reading::RemoteLink:
        return u"remote_link"_s;
    case Reading::Tokens:
        return u"tokens"_s;
    case Reading::Steps:
        return u"steps"_s;
    case Reading::Usage:
        return u"usage"_s;
    case Reading::Account:
        break;
    }
    return u"account"_s;
}

QString nameOf(Reading reading)
{
    switch (reading) {
    case Reading::Hooks:
        return u"its hooks"_s;
    case Reading::ToolCalls:
        return u"its tools"_s;
    case Reading::TaskList:
        return u"the task list"_s;
    case Reading::Question:
        return u"its questions"_s;
    case Reading::PullRequests:
        return u"its pull requests"_s;
    case Reading::AppLink:
        return u"the link to its app"_s;
    case Reading::RemoteLink:
        return u"the link for other devices"_s;
    case Reading::Tokens:
        return u"the use of tokens"_s;
    case Reading::Steps:
        return u"broken off turns"_s;
    case Reading::Usage:
        return u"the plan's limits"_s;
    case Reading::Account:
        break;
    }
    return u"its account"_s;
}

bool FormatCheck::expect(Reading reading, bool isWell, const QString &why)
{
    if (isWell)
        well(reading);
    else
        wrong(reading, why);
    return isWell;
}

} // namespace highraven
