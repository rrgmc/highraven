// Copied from src/ui/ColourChooser.cpp of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#include "dialogs/ColorChooser.h"

#include "dialogs/ColorDot.h"

#include <QButtonGroup>
#include <QColorDialog>
#include <QHBoxLayout>
#include <QToolButton>

namespace highraven
{

namespace
{

constexpr char colorProperty[] = "color";

QToolButton *swatch(QWidget *parent)
{
    auto *button = new QToolButton(parent);
    button->setCheckable(true);
    button->setAutoRaise(true);
    button->setIconSize(QSize(18, 18));
    return button;
}

void setSwatchColor(QToolButton *button, const QString &color)
{
    button->setIcon(icons::colorDot(QColor(color)));
    button->setToolTip(color);
    button->setAccessibleName(color);
    button->setProperty(colorProperty, color);
}

} // namespace

ColorChooser::ColorChooser(QWidget *parent) : QWidget(parent), m_swatches(new QButtonGroup(this))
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
    m_none->setObjectName(QStringLiteral("noColor"));
    m_none->setText(tr("None"));
    m_none->setProperty(colorProperty, QString());
    for (const char *color :
         {"#3b82f6", "#14b8a6", "#8b5cf6", "#22c55e", "#ec4899", "#eab308", "#06b6d4", "#6366f1"})
        setSwatchColor(add(swatch(this)), QLatin1String(color));
    m_custom = add(swatch(this));
    auto *other = new QToolButton(this);
    other->setText(tr("Other..."));
    other->setAutoRaise(true);
    row->addWidget(other);
    row->addStretch(1);

    connect(m_swatches, &QButtonGroup::buttonClicked, this, [this](const QAbstractButton *button) {
        setColor(button->property(colorProperty).toString());
    });
    connect(other, &QToolButton::clicked, this, &ColorChooser::chooseOther);
    setColor({});
}

void ColorChooser::setColor(const QString &color)
{
    m_color = QColor(color).isValid() ? color.toLower() : QString();
    QAbstractButton *found = nullptr;
    for (QAbstractButton *button : m_swatches->buttons()) {
        if (button != m_custom && button->property(colorProperty).toString() == m_color)
            found = button;
    }
    if (!found) {
        setSwatchColor(m_custom, m_color);
        found = m_custom;
    }
    m_custom->setVisible(found == m_custom);
    found->setChecked(true);
}

void ColorChooser::chooseOther()
{
    const QColor chosen = QColorDialog::getColor(
        m_color.isEmpty() ? QColor(0x3b, 0x82, 0xf6) : QColor(m_color), this, tr("Color"));
    if (chosen.isValid())
        setColor(chosen.name());
}

} // namespace highraven
