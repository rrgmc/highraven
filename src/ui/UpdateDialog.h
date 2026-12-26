#pragma once

#include <shared/update_check.h>

#include <QDialog>
#include <QUrl>

#include <functional>

namespace highraven
{

// Tells of a newer version, with what changed since the one that runs. Closing it is "Later".
class UpdateDialog : public QDialog
{
    Q_OBJECT

public:
    // `openUrl` as for ReleaseNotesView.
    UpdateDialog(const shared::update_check::Update &update,
                 std::function<void(const QUrl &)> openUrl, QWidget *parent = nullptr);

signals:
    void downloadChosen();
    void skipChosen();
};

} // namespace highraven
