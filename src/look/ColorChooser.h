// Copied from src/ui/ColourChooser.h of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted. Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#pragma once

#include <QString>
#include <QStringList>
#include <QWidget>

class QButtonGroup;
class QToolButton;

namespace highraven
{

// A row of colors to choose one from, with "None" and any other color.
class ColorChooser : public QWidget
{
    Q_OBJECT

public:
    explicit ColorChooser(QWidget *parent = nullptr);
    // With colors of its own, which can be close to that of the window.
    ColorChooser(const QStringList &colors, const QString &dialogTitle, QWidget *parent);

    // Another choice beside "None", for a value that is no color, such as "window".
    void addChoice(const QString &value, const QString &text, const QString &toolTip);

    // "#4a7bd0", the value of a choice that was added, or empty for none.
    QString color() const { return m_color; }
    void setColor(const QString &color);

private:
    ColorChooser(const QStringList &colors, const QString &dialogTitle, bool hasEdges,
                 QWidget *parent);

    void showOn(QToolButton *button, const QString &color) const;
    void chooseOther();

    QStringList m_colors;
    QString m_dialogTitle;
    bool m_hasEdges = false;
    QString m_color;
    QStringList m_choices; // the values that were added
    QButtonGroup *m_swatches = nullptr;
    QToolButton *m_none = nullptr;
    QToolButton *m_custom = nullptr; // one that is not in the row; hidden without one
};

} // namespace highraven
