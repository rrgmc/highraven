#include "dialogs/DurationField.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QSpinBox>

#include <iterator>

namespace highraven
{

using namespace std::chrono_literals;

namespace
{

// The largest number that config.json takes (durationFromText() of collector/Rules.h).
constexpr int kMost = 100000;

constexpr std::chrono::milliseconds kUnits[] = {1s, 1min, 1h, 24h};

} // namespace

DurationField::DurationField(const QString &whenNone, QWidget *parent) : QWidget(parent)
{
    m_number = new QSpinBox(this);
    m_number->setRange(0, kMost);
    m_number->setSpecialValueText(whenNone);
    m_unit = new QComboBox(this);
    m_unit->addItems({tr("seconds"), tr("minutes"), tr("hours"), tr("days")});
    connect(m_number, &QSpinBox::valueChanged, this,
            [this](int number) { m_unit->setEnabled(number > 0); });
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_number);
    layout->addWidget(m_unit);
    layout->addStretch(1);
    setFocusProxy(m_number);
    setValue(0ms);
}

std::chrono::milliseconds DurationField::value() const
{
    return m_number->value() * kUnits[m_unit->currentIndex()];
}

void DurationField::setValue(std::chrono::milliseconds value)
{
    int unit = 1; // minutes, for when a time is turned on
    if (value > 0ms) {
        unit = int(std::size(kUnits)) - 1;
        while (unit > 0 && value % kUnits[unit] != 0ms)
            --unit;
    }
    m_unit->setCurrentIndex(unit);
    m_number->setValue(int(value / kUnits[unit]));
    m_unit->setEnabled(value > 0ms);
}

} // namespace highraven
