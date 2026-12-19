#include "secure/ShownName.h"

#include <QList>

#include <algorithm>

namespace highraven
{

namespace
{

constexpr qsizetype kLongest = 64;

bool isShown(char32_t c)
{
    if (c == U' ')
        return true;
    switch (QChar::category(c)) {
    case QChar::Other_Control:
    case QChar::Other_Format:
    case QChar::Other_Surrogate:
    case QChar::Other_PrivateUse:
    case QChar::Other_NotAssigned:
    case QChar::Separator_Space: // only the plain one
    case QChar::Separator_Line:
    case QChar::Separator_Paragraph:
        return false;
    default:
        return true;
    }
}

} // namespace

bool isShownName(const QString &name)
{
    return !name.isEmpty() && name == toShownName(name);
}

QString toShownName(const QString &text)
{
    QString name;
    // White space of any kind becomes one plain space.
    const QList<uint> characters = text.simplified().toUcs4();
    for (const uint c : characters) {
        if (!isShown(c))
            continue;
        const QString next = QString::fromUcs4(reinterpret_cast<const char32_t *>(&c), 1);
        if (name.size() + next.size() > kLongest)
            break;
        name += next;
    }
    name = name.simplified(); // what was left out may have stood between two spaces
    return name.isEmpty() ? QStringLiteral("unnamed") : name;
}

} // namespace highraven
