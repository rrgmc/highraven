#pragma once

#include "protocol/Event.h"

#include <QList>

// Invented events for the tests of the collector.
namespace highraven::testing
{

// A Friday, at noon in UTC.
inline const Time kNoon = timeFromText(u"2026-12-18T12:00:00Z");

// Makes the events of one session, each with an ID of its own.
class Script
{
public:
    explicit Script(const QString &sessionId,
                    const QString &project = QStringLiteral("example/shop"))
        : m_sessionId(sessionId), m_project(project)
    {
    }

    QString key() const { return QStringLiteral("claude:") + m_sessionId; }

    Event event(EventType type, Time time)
    {
        Event event;
        event.id = QStringLiteral("%1-%2").arg(m_sessionId).arg(++m_count);
        event.type = type;
        event.agent = QStringLiteral("claude");
        event.nativeEvent = QStringLiteral("Native:") + toText(type);
        event.machine = QStringLiteral("laptop");
        event.sessionId = m_sessionId;
        event.time = time;
        event.project = m_project;
        return event;
    }

    Event start(Time time, const QString &source = QStringLiteral("startup"))
    {
        Event made = event(EventType::SessionStart, time);
        made.source = source;
        return made;
    }
    Event turn(Time time) { return event(EventType::TurnStart, time); }
    // One that only asks for a summary or for the progress.
    Event reportTurn(Time time)
    {
        Event made = turn(time);
        made.forReport = true;
        return made;
    }
    Event tool(Time time, const QString &subagent = {})
    {
        Event made = event(EventType::ToolEnd, time);
        made.subagentId = subagent;
        return made;
    }
    // A tool that is about to run, of an agent whose approvals can only be guessed.
    Event call(Time time, const QString &subagent = {})
    {
        Event made = event(EventType::ToolStart, time);
        made.subagentId = subagent;
        made.tool = QStringLiteral("run");
        made.capabilities.emplace().approval = Capabilities::Wait::Inferred;
        return made;
    }
    Event ask(Time time, const QString &message, const QString &subagent = {})
    {
        Event made = event(EventType::InputRequired, time);
        made.subagentId = subagent;
        made.needs = Needs{QStringLiteral("approval"), message, {}, subagent};
        return made;
    }
    Event turnEnd(Time time, const QString &waitPr = {})
    {
        Event made = event(EventType::TurnEnd, time);
        made.waitPr = waitPr;
        return made;
    }
    // Something that is neither a subagent nor CI goes on.
    Event turnEndAtWork(Time time)
    {
        Event made = event(EventType::TurnEnd, time);
        made.background = true;
        return made;
    }
    Event question(Time time, const QString &message)
    {
        Event made = event(EventType::TurnEnd, time);
        made.needs = Needs{QStringLiteral("question"), message, {}, {}};
        return made;
    }
    // One that can wait while something goes on.
    Event questionMeanwhile(Time time, const QString &message)
    {
        Event made = question(time, message);
        made.needs->canWait = true;
        return made;
    }
    Event subagent(EventType type, Time time, const QString &id)
    {
        Event made = event(type, time);
        made.subagentId = id;
        made.subagentType = QStringLiteral("Explore");
        return made;
    }
    Event summary(Time time, const QString &text)
    {
        Event made = event(EventType::Summary, time);
        made.summary = text;
        made.summarySource = SummarySource::Auto;
        return made;
    }
    Event progress(Time time, int percent)
    {
        Event made = event(EventType::ProgressReport, time);
        made.progress.emplace().percent = percent;
        return made;
    }
    Event end(Time time) { return event(EventType::SessionEnd, time); }

private:
    QString m_sessionId;
    QString m_project;
    int m_count = 0;
};

} // namespace highraven::testing
