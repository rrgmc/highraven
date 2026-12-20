#pragma once

#include "platform/gui/Desktop.h"

#include <QDialog>

#include <functional>
#include <memory>
#include <utility>

namespace highraven
{

// The dialog of an entry of an icon's menu. The program goes on behind it, so it is not modal, and
// asking for it again brings the open one to the front. Copies share the dialog, which goes with
// the last of them: a menu's entry keeps one, so that it is gone before what it speaks to.
class TrayDialog
{
public:
    using Make = std::function<std::unique_ptr<QDialog>()>;

    // `make` may give none.
    explicit TrayDialog(Make make) : m_make(std::move(make)) {}

    // Gives the dialog, or null.
    QDialog *operator()() const
    {
        std::unique_ptr<QDialog> &dialog = *m_dialog;
        if (!dialog || !dialog->isVisible())
            dialog = m_make();
        if (!dialog)
            return nullptr;
        desktop::showInFront(dialog.get());
        return dialog.get();
    }

private:
    Make m_make;
    std::shared_ptr<std::unique_ptr<QDialog>> m_dialog =
        std::make_shared<std::unique_ptr<QDialog>>();
};

} // namespace highraven
