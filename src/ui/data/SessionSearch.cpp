#include "ui/data/SessionSearch.h"

#include "protocol/NoticeText.h"
#include "ui/data/CollectorData.h"
#include "ui/data/Texts.h"

#include <QRegularExpression>

namespace highraven
{

using namespace Qt::StringLiterals;

SessionSearch::SessionSearch(const QString &text) : m_text(text.trimmed())
{
    static const QRegularExpression space(u"\\s+"_s);
    for (const QString &word : m_text.split(space, Qt::SkipEmptyParts)) {
        Term term;
        term.text = word.toCaseFolded();
        const bool marked = word.size() > 1 && (word.front() == u'#' || word.front() == u'!');
        bool isNumber = false;
        const int number = (marked ? word.mid(1) : word).toInt(&isNumber);
        if (isNumber && number > 0) {
            term.number = number;
            term.isPull = marked;
        }
        m_terms << term;
    }
}

bool SessionSearch::matches(const Session &session) const
{
    for (const Term &term : m_terms) {
        if (term.number > 0 && hasPull(session, term.number))
            continue;
        if (term.isPull || !hasText(session, term.text))
            return false;
    }
    return true;
}

bool SessionSearch::hasPull(const Session &session, int number)
{
    for (const PullLink &pull : session.pulls) {
        if (pull.number == number)
            return true;
    }
    for (const RepoStatus &repo : session.forge) {
        for (const PullStatus &pull : repo.pulls) {
            if (pull.number == number)
                return true;
        }
    }
    return false;
}

bool SessionSearch::hasText(const Session &session, const QString &text)
{
    const auto has = [&text](const QString &field) {
        return field.contains(text, Qt::CaseInsensitive);
    };
    if (has(session.title) || has(session.originalTitle) || has(session.project) ||
        has(session.machine) || has(session.account) || has(session.agent) ||
        has(session.category.name) || has(session.summary) || has(session.cwd) ||
        has(texts::status(session)))
        return true;
    if (session.attention && has(session.attention->note))
        return true;
    if (session.needs && has(session.needs->message))
        return true;
    if (session.failure && has(failureText(*session.failure, currentTime())))
        return true;
    for (const Repo &repo : session.repos) {
        if (has(repo.repo) || has(repo.branch))
            return true;
    }
    for (const PullLink &pull : session.pulls) {
        if (has(pull.url))
            return true;
    }
    for (const RepoStatus &repo : session.forge) {
        for (const PullStatus &pull : repo.pulls) {
            if (has(pull.url) || has(pull.title) || has(pull.headBranch))
                return true;
        }
    }
    return false;
}

} // namespace highraven
