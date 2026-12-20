#pragma once

#include <QWidget>

#include <chrono>

class QComboBox;
class QSpinBox;

namespace highraven
{

// A time such as "20 minutes", in the units of the collector's config.json: a number, and seconds,
// minutes, hours or days.
class DurationField : public QWidget
{
    Q_OBJECT

public:
    // `whenNone` is what it says for 0, such as "never".
    explicit DurationField(const QString &whenNone, QWidget *parent = nullptr);

    std::chrono::milliseconds value() const;
    // In the largest unit that says it exactly.
    void setValue(std::chrono::milliseconds value);

private:
    QSpinBox *m_number = nullptr;
    QComboBox *m_unit = nullptr;
};

} // namespace highraven
