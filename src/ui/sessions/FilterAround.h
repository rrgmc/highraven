#pragma once

#include "ui/data/Texts.h"
#include "ui/rows/RowDrawing.h"

#include <QList>
#include <QObject>
#include <QString>

#include <functional>

class QComboBox;
class QLabel;
class QVBoxLayout;

namespace mirante
{
class CardForm;
} // namespace mirante

namespace highraven
{

class FilterBand;

// What the settings of a panel have to know of the filters around its own.
struct FilterAround {
    // A panel of the same dashboard whose filter this one can use.
    struct Source {
        QString id;
        QString name;
        QList<texts::FilterPart> filter;
        bool usesDashboardFilter = true;
    };
    QList<Source> sources;
    QString chosen; // the ID of one of them, or of one that is gone; empty for the panel's own
    QList<texts::FilterPart> dashboard;                             // the dashboard's filter
    std::function<PillFace(const texts::FilterPart &)> faceOf = {}; // the icon of a value
};

// The part of a panel's settings about them: the choice of another panel's filter, which turns the
// form of its own off, and the filters that count beside the form. That of the dashboard has a
// switch, with which the panel can do without it.
class FilterAroundParts : public QObject
{
    Q_OBJECT

public:
    // `hint` says how the form is used, and `about` what the switch does.
    FilterAroundParts(FilterAround around, bool usesDashboard, QString hint, QString about,
                      QObject *parent);

    // A row with the choice. None without a panel to choose.
    void addChoice(mirante::CardForm *form);
    // What counts beside the form that comes after it, and the hint.
    void addTexts(QVBoxLayout *column);
    // What is of the panel's own filter: off while another one's is used.
    void addOwn(QWidget *part);

    bool isOwn() const { return !source(); }
    QString chosen() const; // as in FilterAround
    // Whether the dashboard's filter counts beside the panel's own.
    bool usesDashboard() const { return m_usesDashboard; }

signals:
    void changed();

private:
    const FilterAround::Source *source() const; // null for the panel's own
    void show();

    const FilterAround m_around;
    const QString m_hint;
    const QString m_about;
    QComboBox *m_choice = nullptr;
    int m_before = 0; // what was chosen in it
    bool m_usesDashboard;
    QList<QLabel *> m_hints;
    QList<FilterBand *> m_dashboardBands;
    QList<FilterBand *> m_sourceBands;
    QList<QWidget *> m_own;
};

} // namespace highraven
