#pragma once

#include "ui/data/UsageModel.h"
#include "ui/rows/RowDelegate.h"

namespace highraven
{

// A line of the account usage: an account's heading, or one of its limits with a bar.
class UsageDelegate : public RowDelegate
{
    Q_OBJECT

public:
    explicit UsageDelegate(const UsageModel &model, QObject *parent = nullptr);

    RowDrawing arrange(const QModelIndex &index, int width, int viewWidth,
                       const RowStyle &style) const override;
    int heightOf(const QModelIndex &index, int viewWidth, const RowStyle &style) const override;

private:
    void arrangeAccount(RowDrawing &drawing, const UsageRow &row, int right,
                        const RowStyle &style) const;
    void arrangeLimit(RowDrawing &drawing, const UsageRow &row, int right,
                      const RowStyle &style) const;

    const UsageModel &m_model;
};

} // namespace highraven
