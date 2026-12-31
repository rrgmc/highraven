// Copied from src/layout/CellFrame.h of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted: the header shows the panel's type, title and counts, and the frame paints its own
// border.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#pragma once

#include <QFrame>
#include <QIcon>

#include <memory>
#include <optional>

namespace highraven
{

// A cell: a header with a pill for the panel's type, its title, its counts, the cell menu and the
// maximize button, over a body. The colors come from the palette when painting, so they follow a
// change between light and dark.
class CellFrame : public QFrame
{
    Q_OBJECT

public:
    explicit CellFrame(QWidget *parent = nullptr);
    ~CellFrame() override;

    // The pill of the panel's type, in a color of this hue, from 0 to 359. It is gray without one,
    // for a type this version does not know. An empty name hides the pill, as in an empty cell.
    void setType(const QString &name, const QIcon &icon, std::optional<int> hue);
    // The text after the pill, cut when there is no room. The tooltip holds it whole. A name the
    // user gave the panel is named: it stands in the pill, in place of that of the type.
    void setTitle(const QString &text, bool named = false);
    QString title() const;
    // A gray pill after the title, such as "3 running". Empty hides it.
    void setCounts(const QString &text);
    QString counts() const;

    // How many items the body lists, for the tab that the cell is in. None for a body that is no
    // such list.
    void setItemCount(std::optional<int> count);
    std::optional<int> itemCount() const;
    // Whether a tab shows it, and so needs it while the cell is hidden too.
    void setItemCountWanted(bool isWanted);
    bool isItemCountWanted() const;

    // In edit mode the header is a drag handle.
    void setEditMode(bool on);
    bool editMode() const;

    // A focused cell has a highlighted border.
    void setCellFocused(bool focused);
    bool isCellFocused() const;

    // A color the user gave the panel, to make it stand out: its border is drawn wider in it, and
    // its header is tinted with it. An invalid color gives the usual ones back. The focus and edit
    // mode still draw their own border over it.
    void setColor(const QColor &color);
    QColor color() const;

    // What is under the panel's content: "#d0e2f7", framecolor::kOfWindow for the color around the
    // cells, or empty for the usual one. The header keeps its own.
    void setBackground(const QString &background);
    // The color that the user gave the window, for a background that follows it. An invalid one is
    // the system's.
    void setFrameColor(const QColor &color);

    // Without its header the body has the whole cell. The header then shows over the body while the
    // mouse rests at the top edge, so that its buttons and its menu stay in reach. It is back in
    // its place in edit mode, where it is the drag handle, and while the cell is maximized.
    void setHeaderHidden(bool hidden);
    bool isHeaderHidden() const;
    // Whether edit mode brings a hidden header back. On at first. When off, the one that shows
    // over the body is the drag handle.
    void setHeaderShownInEditMode(bool shown);

    // The widget under the header. The frame takes ownership, and deletes the one before.
    void setBody(QWidget *body);
    QWidget *body() const;

    // A widget shown in the header before the menu button, such as a panel's filter button. Null
    // removes it. The frame does not take ownership.
    void setHeaderWidget(QWidget *widget);

    // Off in an empty cell.
    void setMaximizeButtonVisible(bool visible);
    // Off in a cell whose menu has nothing to offer.
    void setMenuButtonVisible(bool visible);
    // Switches the button between "Maximize" and "Restore".
    void setMaximized(bool maximized);

signals:
    void menuRequested(const QPoint &globalPos);
    void dragStarted(); // the header was dragged in edit mode
    // The maximize button was clicked, or the header was double-clicked.
    void maximizeRequested();
    void editModeChanged(bool on);
    void itemCountChanged();
    void itemCountWantedChanged(bool isWanted);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void showTitle();
    void placeHeader();
    void placeOverBody();
    void showHeaderOverBody();
    void hideHeaderOverBody(); // later, while a menu is open
    void hideHeader();
    QColor headerColor() const;
    QColor backgroundColor() const; // invalid for the usual one
    void showBackground();

    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace highraven
