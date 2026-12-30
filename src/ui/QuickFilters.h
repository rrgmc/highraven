#pragma once

#include <QWidget>

class QToolButton;

namespace highraven
{

class CollectorData;
class QuickFilterButton;

// How a toolbar shows its commands: raised, with their names where there is room, or as icons
// alone, as in the title bar of macOS. The quick filters have their names in both, where there is
// room: they are in no menu that would say what an icon is.
enum class ToolBarLook { Names, IconsOnly };
ToolBarLook systemToolBarLook();

// The quick filters of a window's toolbar (docs/design.md, "Quick filters"): a button for each
// field, which opens its values, and one that clears them all. They are the program's one
// (CollectorData::quickFilter()), so what is chosen in one window shows in all.
//
// Where there is little room, the buttons go without their names.
class QuickFilters : public QWidget
{
    Q_OBJECT

public:
    QuickFilters(CollectorData &data, ToolBarLook look, QWidget *parent = nullptr);

    enum class Names { All, Chosen, None };
    int widthWith(Names names) const;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void showChosen();
    // The agents are of use with more than one, and the marks with a collector that has some.
    void showOffered();
    void fit();

    CollectorData &m_data;
    QList<QuickFilterButton *> m_buttons;
    QuickFilterButton *m_marks = nullptr; // the switches that are on
    QuickFilterButton *m_agents = nullptr;
    QToolButton *m_clear = nullptr;
};

} // namespace highraven
