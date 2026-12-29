#pragma once

#include "ui/data/SessionLook.h"

#include <QWidget>

class QRadioButton;

namespace highraven
{

class PillLooks;
class RowListView;

// How the sessions of a list look with a layout: a few invented ones, drawn by the code of the
// real lists, in their wide or their narrow form. It has no collector. Nothing in it can be
// clicked, and its times stand still.
class LayoutPreview : public QWidget
{
    Q_OBJECT

public:
    // The pills look as in `looks`, and the rows as in `rows`.
    LayoutPreview(const PillLooks &looks, const RowsLook &rows, QWidget *parent = nullptr);

    void setLook(const SessionLook &look);
    // How wide the list of the wide form is at least: enough for the columns of this look.
    static int wideFrom(const SessionLook &look);

private:
    class Context;
    class Model;

    void placeList();

    Context *m_context;
    Model *m_model;
    RowListView *m_list = nullptr;
    QRadioButton *m_wide = nullptr;
};

} // namespace highraven
