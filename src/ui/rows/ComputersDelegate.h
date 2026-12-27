#pragma once

#include "ui/data/ComputersModel.h"
#include "ui/rows/RowDelegate.h"

namespace highraven
{

// A computer in one line: its name, how much of the processor and of the memory is used, and the
// age of that. In a narrow view the two bars go under the name.
class ComputersDelegate : public RowDelegate
{
    Q_OBJECT

public:
    explicit ComputersDelegate(const ComputersModel &model, QObject *parent = nullptr);

    RowDrawing arrange(const QModelIndex &index, int width, int viewWidth,
                       const RowStyle &style) const override;
    int heightOf(const QModelIndex &index, int viewWidth, const RowStyle &style) const override;

private:
    const ComputersModel &m_model;
};

} // namespace highraven
