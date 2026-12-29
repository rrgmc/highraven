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

// Of categories, dashboards and panels, which stand out by themselves.
const QStringList &strongColors()
{
    static const QStringList colors{QStringLiteral("#3b82f6"), QStringLiteral("#14b8a6"),
                                    QStringLiteral("#8b5cf6"), QStringLiteral("#22c55e"),
                                    QStringLiteral("#ec4899"), QStringLiteral("#eab308"),
                                    QStringLiteral("#06b6d4"), QStringLiteral("#6366f1")};
    return colors;
}

} // namespace

ColorChooser::ColorChooser(QWidget *parent)
    : ColorChooser(strongColors(), tr("Color"), false, parent)
{
}

ColorChooser::ColorChooser(const QStringList &colors, const QString &dialogTitle, QWidget *parent)
    : ColorChooser(colors, dialogTitle, true, parent)
{
}

ColorChooser::ColorChooser(const QStringList &colors, const QString &dialogTitle, bool hasEdges,
                           QWidget *parent)
    : QWidget(parent),
      m_colors(colors),
      m_dialogTitle(dialogTitle),
      m_hasEdges(hasEdges),
      m_swatches(new QButtonGroup(this))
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
    for (const QString &color : m_colors)
        showOn(add(swatch(this)), color);
    m_custom = add(swatch(this));
    auto *other = new QToolButton(this);
    other->setText(tr("Other..."));
    other->setAutoRaise(true);
    row->addWidget(other);
    row->addStretch(1);

    // Not buttonClicked: a screen reader only toggles the button.
    connect(m_swatches, &QButtonGroup::buttonToggled, this,
            [this](const QAbstractButton *button, bool isChecked) {
                if (isChecked)
                    setColor(button->property(colorProperty).toString());
            });
    connect(other, &QToolButton::clicked, this, &ColorChooser::chooseOther);
    setColor({});
}

void ColorChooser::addChoice(const QString &value, const QString &text, const QString &toolTip)
{
    m_choices.append(value);
    QToolButton *button = swatch(this);
    button->setText(text);
    button->setToolTip(toolTip);
    button->setProperty(colorProperty, value);
    m_swatches->addButton(button);
    auto *row = static_cast<QHBoxLayout *>(layout());
    row->insertWidget(int(m_choices.size()), button); // after "None"
    setTabOrder(row->itemAt(int(m_choices.size()) - 1)->widget(), button);
}

void ColorChooser::showOn(QToolButton *button, const QString &color) const
{
    button->setIcon(m_hasEdges ? icons::outlinedColorDot(QColor(color))
                               : icons::colorDot(QColor(color)));
    button->setToolTip(color);
    button->setAccessibleName(color);
    button->setProperty(colorProperty, color);
}

void ColorChooser::setColor(const QString &color)
{
    if (m_choices.contains(color))
        m_color = color;
    else
        m_color = QColor(color).isValid() ? color.toLower() : QString();
    QAbstractButton *found = nullptr;
    for (QAbstractButton *button : m_swatches->buttons()) {
        if (button != m_custom && button->property(colorProperty).toString() == m_color)
            found = button;
    }
    if (!found) {
        showOn(m_custom, m_color);
        found = m_custom;
    }
    m_custom->setVisible(found == m_custom);
    found->setChecked(true);
}

void ColorChooser::chooseOther()
{
    const QColor now(m_color); // not valid for none, and for a choice that is no color
    const QColor chosen =
        QColorDialog::getColor(now.isValid() ? now : QColor(m_colors.first()), this, m_dialogTitle);
    if (chosen.isValid())
        setColor(chosen.name());
}

} // namespace highraven
