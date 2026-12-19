#include "reporter/ToolCall.h"

#include <QJsonArray>

namespace highraven
{

namespace
{

void addTexts(const QJsonValue &value, QStringList &texts)
{
    if (value.isString()) {
        if (const QString text = value.toString(); !text.isEmpty())
            texts.append(text);
    } else if (value.isArray()) {
        for (const QJsonValue item : value.toArray())
            addTexts(item, texts);
    } else if (value.isObject()) {
        const QJsonObject object = value.toObject();
        const QString first = QStringLiteral("stdout"); // QJsonObject sorts its names
        addTexts(object[first], texts);
        for (auto item = object.begin(); item != object.end(); ++item) {
            if (item.key() != first)
                addTexts(item.value(), texts);
        }
    }
}

} // namespace

QString ToolCall::shellCommand() const
{
    if (tool != u"Bash" && tool != u"PowerShell")
        return {};
    return input[u"command"].toString();
}

QStringList ToolCall::responseTexts() const
{
    QStringList texts;
    addTexts(response, texts);
    return texts;
}

} // namespace highraven
