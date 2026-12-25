#pragma once

#include "protocol/Usage.h"

#include <QList>
#include <QProcessEnvironment>
#include <QString>

namespace highraven
{

// Asking an agent's own program how much of an account's plan is used (docs/watcher.md, "Account
// usage").

struct UsageCall {
    QString configFolder; // empty for the usual one, which some agents must not be told
    QString program;      // from the config; empty looks for it
    QProcessEnvironment environment;
};

// What the answer means. Of the text itself nothing is kept.
struct UsageAnswer {
    QList<UsageLimit> limits; // none with a trouble
    UsageReading::Trouble trouble = UsageReading::Trouble::None;
    // What was not as it is known to be, or why there is no answer, and never what was there: it
    // goes to the log. With limits, something of them is left out.
    QString why = {};

    static UsageAnswer none(UsageReading::Trouble trouble, const QString &why = {})
    {
        return {{}, trouble, why};
    }
};

} // namespace highraven
