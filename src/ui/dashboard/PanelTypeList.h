#pragma once

#include <QWidget>

namespace highraven
{

class PanelRegistry;

// The panel types, to add one: a click picks it, and a drag takes it to where it goes. Shown by the
// Add Panel button, and in an empty cell while editing.
class PanelTypeList : public QWidget
{
    Q_OBJECT

public:
    explicit PanelTypeList(const PanelRegistry &registry, QWidget *parent = nullptr);

signals:
    void picked(const QString &type);
    // The mouse went down on a type and moved away. The receiver runs the drag.
    void dragStarted(const QString &type);
};

// The same list in a popup under a button. It deletes itself when it closes.
class PanelTypePopup : public QWidget
{
    Q_OBJECT

public:
    PanelTypePopup(const PanelRegistry &registry, QWidget *parent);

    void showUnder(const QWidget *button);

signals:
    // The popup has closed when either is sent.
    void picked(const QString &type);
    void dragStarted(const QString &type);

protected:
    void paintEvent(QPaintEvent *event) override;
};

} // namespace highraven
