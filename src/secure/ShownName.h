#pragma once

#include <QString>

namespace highraven
{

// The names of machines and collectors that another program sends, and that a person then reads
// beside a number or in a list. So they hold nothing that could mislead there: no control or
// formatting characters, which can also turn the direction of a text, no line breaks, no space at
// either end, and at most 64 characters.

// Whether a name may be shown as it is. One that may not is refused, not repaired.
bool isShownName(const QString &name);

// Makes one's own name fit, whatever the user typed or the machine is called.
QString toShownName(const QString &text);

} // namespace highraven
