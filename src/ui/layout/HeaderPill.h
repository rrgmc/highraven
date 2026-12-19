// Copied from src/layout/HeaderPill.h of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted. Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#pragma once

#include <QIcon>
#include <QLabel>

#include <vector>

namespace highraven
{

// A label for cell headers. It cuts its text with an ellipsis to fit its
// width, may show an icon before the text, and may have a rounded background,
// which makes it a "pill". The colours come from the palette when painting,
// so they follow a change between light and dark.
class HeaderPill : public QLabel
{
    Q_OBJECT

public:
    enum class Fill {
        None,    // plain text, such as the panel's title
        Neutral, // grey, for counts and for unknown panel types
        Type,    // a calm colour chosen by panel type
    };

    explicit HeaderPill(QWidget *parent = nullptr);

    void setIcon(const QIcon &icon);
    QIcon icon() const;

    void setFill(Fill fill, const QString &typeId = QString());
    Fill fill() const;

    // The background of the pill in palette, or an invalid colour for Fill::None.
    QColor fillColour(const QPalette &palette) const;

    // True if there is nothing to show: no text and no icon.
    bool isBlank() const;

    QSize sizeHint() const override;
    // The icon alone if there is one, otherwise an ellipsis.
    QSize minimumSizeHint() const override;

    // The hue, from 0 to 359, of a panel type's pills. Built-in types have
    // fixed hues; any other type gets one from its id.
    static int typeHue(const QString &typeId);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    int padding() const;
    int iconSize() const;
    int textWidth() const;

    QIcon m_icon;
    Fill m_fill = Fill::None;
    QString m_typeId;
};

// Places header parts in a row, left-aligned, at their preferred widths.
// When the row is too narrow, it shrinks the parts one at a time in the order
// they were given to setShrinkOrder(), each down to its minimum width, and
// then hides them in the same order. Blank HeaderPills take no space.
class HeaderRow : public QWidget
{
public:
    explicit HeaderRow(QWidget *parent = nullptr);

    // The parts, in display order. They become children of the row.
    void setParts(const std::vector<QWidget *> &parts);
    // The parts in the order they shrink: first the one that gives way first.
    void setShrinkOrder(const std::vector<QWidget *> &order);

    // Places the parts again. Call it after a part's text or icon changed:
    // a hidden part does not tell the row by itself.
    void refresh();

    QSize sizeHint() const override;
    // The minimum of the part that shrinks last.
    QSize minimumSizeHint() const override;

protected:
    bool event(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    std::vector<QWidget *> shownParts() const;
    void relayout();

    std::vector<QWidget *> m_parts;
    std::vector<QWidget *> m_shrinkOrder;
};

} // namespace highraven
