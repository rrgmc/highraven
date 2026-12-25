#pragma once

#include "ui/Banner.h"

#include <QStringList>
#include <QTimer>

#include <chrono>

namespace highraven
{

class CollectorData;

// Says which session the user just hid, and brings it back with Undo (docs/design.md, "Hiding a
// session"). It goes by itself after a while.
class HiddenBanner : public Banner
{
    Q_OBJECT

public:
    // The data must outlive it.
    explicit HiddenBanner(CollectorData &data, QWidget *parent = nullptr,
                          std::chrono::milliseconds shows = std::chrono::seconds(12));

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void forget();

    CollectorData &m_data;
    QStringList m_sessions;
    QTimer m_end;
};

} // namespace highraven
