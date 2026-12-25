#include "ui/data/GroupColors.h"

#include <QRegularExpression>

#include <limits>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// Projects come and go, and their colors would pile up.
constexpr qsizetype kMaxGiven = 500;

QString keyOf(GroupLevel level, const QString &value)
{
    return toText(level) + u'=' + value;
}

QMap<QString, QString> colorsAt(const QJsonObject &json, QLatin1StringView key)
{
    static const QRegularExpression color(u"^#[0-9a-fA-F]{6}$"_s);
    QMap<QString, QString> colors;
    const QJsonObject stored = json.value(key).toObject();
    for (auto it = stored.begin(); it != stored.end(); ++it) {
        if (const QString text = it.value().toString(); color.match(text).hasMatch())
            colors.insert(it.key(), text);
    }
    return colors;
}

QJsonObject toObject(const QMap<QString, QString> &colors)
{
    QJsonObject json;
    for (auto it = colors.begin(); it != colors.end(); ++it)
        json.insert(it.key(), it.value());
    return json;
}

} // namespace

QString GroupColors::chosen(GroupLevel level, const QString &value) const
{
    return m_chosen.value(keyOf(level, value));
}

QString GroupColors::given(GroupLevel level, const QString &value) const
{
    return m_given.value(keyOf(level, value));
}

void GroupColors::choose(GroupLevel level, const QString &value, const QString &color)
{
    if (color.isEmpty())
        m_chosen.remove(keyOf(level, value));
    else
        m_chosen.insert(keyOf(level, value), color);
}

bool GroupColors::give(GroupLevel level, const QString &value)
{
    const QString key = keyOf(level, value);
    if (m_given.contains(key))
        return false;
    if (m_given.size() >= kMaxGiven)
        m_given.clear(); // those that show get one again at once
    const QString prefix = keyOf(level, {});
    QString best;
    int fewest = std::numeric_limits<int>::max();
    for (const auto &[text, name] : kGroupPalette) {
        const QLatin1StringView color(text);
        int count = 0;
        for (auto it = m_given.lowerBound(prefix); it != m_given.end(); ++it) {
            if (!it.key().startsWith(prefix))
                break;
            count += it.value() == color ? 1 : 0;
        }
        if (count < fewest) {
            fewest = count;
            best = color;
        }
    }
    m_given.insert(key, best);
    return true;
}

GroupColors GroupColors::fromJson(const QJsonObject &json)
{
    GroupColors colors;
    colors.m_chosen = colorsAt(json, "chosen"_L1);
    colors.m_given = colorsAt(json, "given"_L1);
    return colors;
}

QJsonObject GroupColors::toJson() const
{
    return {{"chosen"_L1, toObject(m_chosen)}, {"given"_L1, toObject(m_given)}};
}

} // namespace highraven
