#include "reporter/FormatWatch.h"

#include "reporter/Agent.h"
#include "reporter/Log.h"

#include <QJsonObject>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

void FormatWatch::note(const QString &agent, const FormatCheck &check, const QDateTime &now)
{
    const auto &results = check.results();
    for (auto result = results.cbegin(); result != results.cend(); ++result) {
        const Reading what = result.key();
        const auto known =
            std::find_if(m_problems.begin(), m_problems.end(), [&](const Problem &problem) {
                return problem.agent == agent && problem.what == what;
            });
        if (result->isEmpty()) {
            if (known != m_problems.end())
                m_problems.erase(known);
            continue;
        }
        if (known != m_problems.end()) {
            known->why = *result;
            continue;
        }
        m_problems.append({agent, what, *result, now});
        const QString key = agent + u'\n' + toText(what) + u'\n' + *result;
        if (m_logged.contains(key))
            continue;
        m_logged.insert(key);
        qCWarning(reporterLog).noquote()
            << "cannot read" << nameOf(what) << "of" << agent + u':' << *result
            << "- it may write that in another way now; what depends on it is left out";
    }
}

QJsonArray FormatWatch::toJson() const
{
    QJsonArray json;
    for (const Problem &problem : m_problems) {
        const Agent *agent = agentNamed(problem.agent);
        json.append(QJsonObject{{"agent"_L1, agent ? agent->title() : problem.agent},
                                {"what"_L1, nameOf(problem.what)},
                                {"why"_L1, problem.why},
                                {"since"_L1, problem.since.toUTC().toString(Qt::ISODate)}});
    }
    return json;
}

} // namespace highraven
