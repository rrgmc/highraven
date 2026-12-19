#pragma once

#include "reporter/FormatCheck.h"

#include <QDateTime>
#include <QJsonArray>
#include <QList>
#include <QSet>
#include <QString>

namespace highraven
{

// What Reporter cannot read any more, of all sessions, so that someone learns of it: for `status`,
// the icon's menu and the log. What is read well again is no longer in it.
class FormatWatch
{
public:
    struct Problem {
        QString agent; // "claude"
        Reading what;
        QString why;
        QDateTime since;
    };

    void note(const QString &agent, const FormatCheck &check, const QDateTime &now);
    const QList<Problem> &problems() const { return m_problems; }
    // [{"agent": "Claude Code", "what": "the task list", "why": ..., "since": ...}]
    QJsonArray toJson() const;

private:
    QList<Problem> m_problems;
    // Once for each is enough, also when two versions of an agent take turns.
    QSet<QString> m_logged;
};

} // namespace highraven
