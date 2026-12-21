// Copied from src/layout/CellFrame.h of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted: the header shows the panel's type, title and counts, and the frame paints its own
// border.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#pragma once

#include <QFrame>
#include <QIcon>

#include <memory>

namespace highraven
{

// A cell: a header with a pill for the panel's type, its title, its counts, the cell menu and the
// maximise button, over a body. The colours come from the palette when painting, so they follow a
// change between light and dark.
class CellFrame : public QFrame
{
    Q_OBJECT

public:
    explicit CellFrame(QWidget *parent = nullptr);
    ~CellFrame() override;

    // The pill of the panel's type. known is false for a type this version does not know. An empty
    // name hides the pill, as in an empty cell.
    void setType(const QString &typeId, const QString &name, const QIcon &icon, bool known = true);
    // The text after the pill, cut when there is no room. The tooltip holds it whole. A name the
    // user gave the panel is named: it is bold, to stand out from the type and the counts.
    void setTitle(const QString &text, bool named = false);
    QString title() const;
    // A grey pill after the title, such as "3 running". Empty hides it.
    void setCounts(const QString &text);
    QString counts() const;

    // In edit mode the header is a drag handle.
    void setEditMode(bool on);
    bool editMode() const;

    // A focused cell has a highlighted border.
    void setCellFocused(bool focused);
    bool isCellFocused() const;

    // A colour the user gave the panel, to make it stand out: its border is drawn wider in it, and
    // its header is tinted with it. An invalid colour gives the usual ones back. The focus and edit
    // mode still draw their own border over it.
    void setColour(const QColor &colour);
    QColor colour() const;

    // The widget under the header. The frame takes ownership, and deletes the one before.
    void setBody(QWidget *body);
    QWidget *body() const;

    // A widget shown in the header before the menu button, such as a panel's filter button. Null
    // removes it. The frame does not take ownership.
    void setHeaderWidget(QWidget *widget);

    // Off in an empty cell.
    void setMaximiseButtonVisible(bool visible);
    // Off in a cell whose menu has nothing to offer.
    void setMenuButtonVisible(bool visible);
    // Switches the button between "Maximise" and "Restore".
    void setMaximised(bool maximised);

signals:
    void menuRequested(const QPoint &globalPos);
    void dragStarted(); // the header was dragged in edit mode
    // The maximise button was clicked, or the header was double-clicked.
    void maximiseRequested();
    void editModeChanged(bool on);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace highraven
