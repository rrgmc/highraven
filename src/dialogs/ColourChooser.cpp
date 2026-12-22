// Copied from src/ui/ColourChooser.cpp of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#include "dialogs/ColourChooser.h"

#include "dialogs/ColourDot.h"

#include <QButtonGroup>
#include <QColorDialog>
#include <QHBoxLayout>
#include <QToolButton>

namespace highraven
{

namespace
{

constexpr char colourProperty[] = "colour";

QToolButton *swatch(QWidget *parent)
{
    auto *button = new QToolButton(parent);
    button->setCheckable(true);
    button->setAutoRaise(true);
    button->setIconSize(QSize(18, 18));
    return button;
}

void setSwatchColour(QToolButton *button, const QString &colour)
{
    button->setIcon(icons::colourDot(QColor(colour)));
    button->setToolTip(colour);
    button->setAccessibleName(colour);
    button->setProperty(colourProperty, colour);
}

} // namespace

ColourChooser::ColourChooser(QWidget *parent) : QWidget(parent), m_swatches(new QButtonGroup(this))
{
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(2);
    const auto add = [&](QToolButton *button) {
        m_swatches->addButton(button);
        row->addWidget(button);
        return button;
    };
    m_none = add(swatch(this));
    m_none->setObjectName(QStringLiteral("noColour"));
    m_none->setText(tr("None"));
    m_none->setProperty(colourProperty, QString());
    for (const char *colour :
         {"#3b82f6", "#14b8a6", "#8b5cf6", "#22c55e", "#ec4899", "#eab308", "#06b6d4", "#6366f1"})
        setSwatchColour(add(swatch(this)), QLatin1String(colour));
    m_custom = add(swatch(this));
    auto *other = new QToolButton(this);
    other->setText(tr("Other..."));
    other->setAutoRaise(true);
    row->addWidget(other);
    row->addStretch(1);

    connect(m_swatches, &QButtonGroup::buttonClicked, this, [this](const QAbstractButton *button) {
        setColour(button->property(colourProperty).toString());
    });
    connect(other, &QToolButton::clicked, this, &ColourChooser::chooseOther);
    setColour({});
}

void ColourChooser::setColour(const QString &colour)
{
    m_colour = QColor(colour).isValid() ? colour.toLower() : QString();
    QAbstractButton *found = nullptr;
    for (QAbstractButton *button : m_swatches->buttons()) {
        if (button != m_custom && button->property(colourProperty).toString() == m_colour)
            found = button;
    }
    if (!found) {
        setSwatchColour(m_custom, m_colour);
        found = m_custom;
    }
    m_custom->setVisible(found == m_custom);
    found->setChecked(true);
}

void ColourChooser::chooseOther()
{
    const QColor chosen = QColorDialog::getColor(
        m_colour.isEmpty() ? QColor(0x3b, 0x82, 0xf6) : QColor(m_colour), this, tr("Colour"));
    if (chosen.isValid())
        setColour(chosen.name());
}

} // namespace highraven
