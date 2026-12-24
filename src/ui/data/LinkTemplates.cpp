#include "ui/data/LinkTemplates.h"

#include <QRegularExpression>
#include <QUrl>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr qsizetype kMaxTemplate = 500;

QString filled(QString text, const QString &link)
{
    return text.replace("{link_encoded}"_L1, QString::fromLatin1(QUrl::toPercentEncoding(link)))
        .replace("{link}"_L1, link);
}

} // namespace

void LinkTemplates::set(const QString &account, const QString &text)
{
    if (text.isEmpty())
        m_templates.remove(account);
    else
        m_templates.insert(account, text);
}

bool LinkTemplates::isValid(const QString &text)
{
    // The program is the template's own choice, never the link's. Two letters at least, as one is
    // a drive on Windows.
    static const QRegularExpression scheme(u"^[A-Za-z][A-Za-z0-9+.-]+:"_s);
    if (text.size() > kMaxTemplate || !scheme.match(text).hasMatch())
        return false;
    const QString sample = filled(text, u"app://open/1"_s);
    // A placeholder with a typing error leaves its braces, which no address has.
    return sample != text && !sample.contains(u'{') && !sample.contains(u'}') &&
           QUrl(sample, QUrl::StrictMode).isValid();
}

QString LinkTemplates::applied(const QString &account, const QString &link) const
{
    const QString text = of(account);
    return text.isEmpty() ? QString() : filled(text, link);
}

LinkTemplates LinkTemplates::fromJson(const QJsonObject &json)
{
    LinkTemplates templates;
    for (auto it = json.begin(); it != json.end(); ++it) {
        if (const QString text = it.value().toString(); isValid(text))
            templates.set(it.key(), text);
    }
    return templates;
}

QJsonObject LinkTemplates::toJson() const
{
    QJsonObject json;
    for (auto it = m_templates.begin(); it != m_templates.end(); ++it)
        json.insert(it.key(), it.value());
    return json;
}

} // namespace highraven
