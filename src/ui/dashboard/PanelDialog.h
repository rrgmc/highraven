#pragma once

#include <QDialog>

class QLineEdit;

namespace highraven
{

class ColourChooser;

// The title and the colour of a panel. Both may be empty: the header then shows the filter, and
// the usual colours.
class PanelDialog : public QDialog
{
    Q_OBJECT

public:
    // filter is the short form of the filter, which an empty title shows.
    PanelDialog(const QString &title, const QString &colour, const QString &filter,
                QWidget *parent = nullptr);

    QString title() const; // trimmed
    QString colour() const;

private:
    QLineEdit *m_title = nullptr;
    ColourChooser *m_colour = nullptr;
};

} // namespace highraven
