#pragma once

#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>

namespace highraven
{

// One of my own labels for sessions (docs/collector.md, "Categories").
struct Category {
    qint64 id = 0;
    QString name;
    QString colour; // "#rrggbb"

    QJsonObject toJson() const;
    static Category fromJson(const QJsonObject &json);
    bool operator==(const Category &) const = default;
};

// What GET /categories gives: every category in my order, and the projects' defaults.
struct Categories {
    QList<Category> categories;
    QMap<QString, qint64> projects; // project → the ID of its default category

    QJsonObject toJson() const;
    static Categories fromJson(const QJsonObject &json);
    bool operator==(const Categories &) const = default;
};

// The category that counts for a session: its own, else its project's default, else none, which is
// Uncategorized.
struct SessionCategory {
    enum class Source {
        None,    // Uncategorized, since nothing says otherwise
        Project, // the project's default
        Manual   // put there by hand, which may also be Uncategorized
    };

    qint64 id = 0; // 0 is Uncategorized
    QString name;
    QString colour;
    Source source = Source::None;

    QJsonObject toJson() const;
    static SessionCategory fromJson(const QJsonObject &json);
    bool operator==(const SessionCategory &) const = default;
};

} // namespace highraven
