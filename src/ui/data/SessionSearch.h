#pragma once

#include "protocol/Session.h"

#include <QList>
#include <QString>

namespace highraven
{

// The text typed in the window's search field, which narrows every session list to the sessions
// that have it (docs/design.md, "Searching"). Each word must be found, in any case: in the title,
// the project, the machine, the account, the agent, the category, the status, the summary, my
// note, the question, the folder, a repository or a branch, or a pull request's address, title or
// branch.
// "#123" and "!123" find a pull or merge request by its number alone; "123" finds it too.
class SessionSearch
{
public:
    SessionSearch() = default;
    explicit SessionSearch(const QString &text);

    QString text() const { return m_text; }
    bool isEmpty() const { return m_terms.isEmpty(); }
    // True for every session while it is empty.
    bool matches(const Session &session) const;

private:
    struct Term {
        QString text;        // case folded
        int number = 0;      // of a pull request, when it is one
        bool isPull = false; // "#123": the number only
    };
    static bool hasPull(const Session &session, int number);
    static bool hasText(const Session &session, const QString &text);

    QString m_text;
    QList<Term> m_terms;
};

} // namespace highraven
