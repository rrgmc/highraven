// Copied from src/layout/DropOverlay.h of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted. Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#pragma once

#include "dashboard/layout/DragMime.h"
#include "dashboard/layout/LayoutTree.h"

#include <QWidget>

#include <functional>
#include <memory>

namespace highraven
{

class LayoutView;

// Where a drop lands: a node of the view's tree and a zone on it.
struct DropTarget {
    NodePath path;
    DropZone zone;
};

// A transparent child of a LayoutView, shown while a drag is over it. It
// divides the cell under the cursor into five zones, and shows an insert marker
// over a tab bar. Implemented in DropOverlay.cpp.
class DropOverlay : public QWidget
{
    Q_OBJECT

public:
    explicit DropOverlay(LayoutView *view);
    // Holding a drag this long over a tab that is not shown opens it.
    static constexpr int tabOpenDelay = 600;
    ~DropOverlay() override;

    // Says whether a drop would be accepted. The overlay highlights a zone,
    // and accepts the drag there, only if it returns true. Without one, every
    // zone is accepted.
    using Acceptor = std::function<bool(const DropTarget &target, const DragPayload &payload)>;
    void setAcceptor(Acceptor acceptor);

signals:
    void dropped(const highraven::DropTarget &target, const highraven::DragPayload &payload);

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace highraven
