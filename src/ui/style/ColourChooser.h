// Copied from src/ui/ColourChooser.h of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted. Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#pragma once

#include <QString>
#include <QWidget>

class QButtonGroup;
class QToolButton;

namespace highraven
{

// A row of colours to choose one from, with "None" and any other colour.
class ColourChooser : public QWidget
{
    Q_OBJECT

public:
    explicit ColourChooser(QWidget *parent = nullptr);

    // "#4a7bd0", or empty for none.
    QString colour() const { return m_colour; }
    void setColour(const QString &colour);

private:
    void chooseOther();

    QString m_colour;
    QButtonGroup *m_swatches = nullptr;
    QToolButton *m_none = nullptr;
    QToolButton *m_custom = nullptr; // one that is not in the row; hidden without one
};

} // namespace highraven
