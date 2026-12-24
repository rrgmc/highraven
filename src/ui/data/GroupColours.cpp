#include "ui/data/GroupColours.h"

#include <QRegularExpression>

#include <limits>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// Projects come and go, and their colours would pile up.
constexpr qsizetype kMaxGiven = 500;

QString keyOf(GroupLevel level, const QString &value)
{
    return toText(level) + u'=' + value;
}

QMap<QString, QString> coloursAt(const QJsonObject &json, QLatin1StringView key)
{
    static const QRegularExpression colour(u"^#[0-9a-fA-F]{6}$"_s);
    QMap<QString, QString> colours;
    const QJsonObject stored = json.value(key).toObject();
    for (auto it = stored.begin(); it != stored.end(); ++it) {
        if (const QString text = it.value().toString(); colour.match(text).hasMatch())
            colours.insert(it.key(), text);
    }
    return colours;
}

QJsonObject toObject(const QMap<QString, QString> &colours)
{
    QJsonObject json;
    for (auto it = colours.begin(); it != colours.end(); ++it)
        json.insert(it.key(), it.value());
    return json;
}

} // namespace

QString GroupColours::chosen(GroupLevel level, const QString &value) const
{
    return m_chosen.value(keyOf(level, value));
}

QString GroupColours::given(GroupLevel level, const QString &value) const
{
    return m_given.value(keyOf(level, value));
}

void GroupColours::choose(GroupLevel level, const QString &value, const QString &colour)
{
    if (colour.isEmpty())
        m_chosen.remove(keyOf(level, value));
    else
        m_chosen.insert(keyOf(level, value), colour);
}

bool GroupColours::give(GroupLevel level, const QString &value)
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
        const QLatin1StringView colour(text);
        int count = 0;
        for (auto it = m_given.lowerBound(prefix); it != m_given.end(); ++it) {
            if (!it.key().startsWith(prefix))
                break;
            count += it.value() == colour ? 1 : 0;
        }
        if (count < fewest) {
            fewest = count;
            best = colour;
        }
    }
    m_given.insert(key, best);
    return true;
}

GroupColours GroupColours::fromJson(const QJsonObject &json)
{
    GroupColours colours;
    colours.m_chosen = coloursAt(json, "chosen"_L1);
    colours.m_given = coloursAt(json, "given"_L1);
    return colours;
}

QJsonObject GroupColours::toJson() const
{
    return {{"chosen"_L1, toObject(m_chosen)}, {"given"_L1, toObject(m_given)}};
}

} // namespace highraven
