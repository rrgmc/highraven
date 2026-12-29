#pragma once

#include <QList>
#include <QObject>
#include <QString>

class QCheckBox;
class QComboBox;
class QLabel;
class QVBoxLayout;

namespace highraven
{

class CardForm;

// What the settings of a panel have to know of the filters around its own.
struct FilterAround {
    // A panel of the same dashboard whose filter this one can use.
    struct Source {
        QString id;
        QString name;
        QString text; // its filter in words, or empty without one
        bool usesDashboardFilter = true;
    };
    QList<Source> sources;
    QString chosen;    // the ID of one of them, or of one that is gone; empty for the panel's own
    QString dashboard; // the dashboard's filter in words, or empty without one
};

// The part of a panel's settings about them: the choice of another panel's filter, which turns the
// form of its own off, and the filters that count beside the form, in words.
class FilterAroundParts : public QObject
{
    Q_OBJECT

public:
    // `hint` says how the form is used.
    FilterAroundParts(FilterAround around, QString hint, QObject *parent);

    // A row with the choice. None without a panel to choose.
    void addChoice(CardForm *form);
    // The hint, and what counts beside the form that comes after it.
    void addTexts(QVBoxLayout *column);
    // What is of the panel's own filter: off while another one's is used.
    void addOwn(QWidget *part);
    // Whether the dashboard's filter counts.
    void addSwitch(QCheckBox *ignoresDashboard);

    bool isOwn() const { return !source(); }
    QString chosen() const; // as in FilterAround

signals:
    void changed();

private:
    const FilterAround::Source *source() const; // null for the panel's own
    void show();

    const FilterAround m_around;
    const QString m_hint;
    QComboBox *m_choice = nullptr;
    int m_before = 0; // what was chosen in it
    QCheckBox *m_ignoresDashboard = nullptr;
    QList<QLabel *> m_hints;
    QList<QLabel *> m_dashboardTexts;
    QList<QWidget *> m_own;
};

} // namespace highraven
