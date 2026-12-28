#pragma once

#include "ui/rows/BusyMotion.h"
#include "ui/rows/RowDrawing.h"

#include <QWidget>

#include <functional>
#include <optional>

namespace highraven
{

// Parts as the lists draw them, by themselves: with their tooltips, and links that open.
class PartsWidget : public QWidget
{
    Q_OBJECT

public:
    using Arrange = std::function<RowDrawing(int width, const RowStyle &style)>;

    explicit PartsWidget(QWidget *parent = nullptr);

    // What it shows. It is asked again for every painting.
    void setArrange(Arrange arrange);
    void setOpenLink(std::function<void(const QUrl &)> open) { m_openLink = std::move(open); }

    // What it shows at its width now.
    RowDrawing shown() const { return drawing(width()); }

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    bool event(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void timerEvent(QTimerEvent *event) override;

private:
    const RowStyle &style() const;
    RowDrawing drawing(int width) const;
    std::optional<RowPart> partAt(const QPoint &position) const;

    Arrange m_arrange;
    std::function<void(const QUrl &)> m_openLink;
    BusyDots m_dots{this, this};
    mutable std::optional<RowStyle> m_style;
};

} // namespace highraven
