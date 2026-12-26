#include "ui/UpdateDialog.h"

#include "dialogs/DialogParts.h"
#include "ui/ReleaseNotesView.h"

#include <highraven/Version.h>

#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

UpdateDialog::UpdateDialog(const shared::update_check::Update &update,
                           std::function<void(const QUrl &)> openUrl, QWidget *parent)
    : QDialog(parent)
{
    setObjectName(u"updateNotice"_s);
    setWindowTitle(tr("Update Available"));

    auto *text = dialogs::makeText(this, u"updateText"_s,
                                   tr("High Raven %1 is available. You have %2.")
                                       .arg(update.version, QLatin1String(kVersion)));
    QFont bold = text->font();
    bold.setBold(true);
    text->setFont(bold);
    auto *question = dialogs::makeText(this, u"updateQuestion"_s,
                                       update.asset ? tr("Download the new version now?")
                                                    : tr("Open the page of the release now?"));

    auto *buttons = new QDialogButtonBox(this);
    QPushButton *download = buttons->addButton(update.asset ? tr("&Download") : tr("&Open"),
                                               QDialogButtonBox::AcceptRole);
    download->setObjectName(u"updateDownload"_s);
    download->setDefault(true);
    QPushButton *skip =
        buttons->addButton(tr("&Skip This Version"), QDialogButtonBox::DestructiveRole);
    skip->setObjectName(u"updateSkip"_s);
    QPushButton *later = buttons->addButton(tr("&Later"), QDialogButtonBox::RejectRole);
    later->setObjectName(u"updateLater"_s);
    connect(download, &QPushButton::clicked, this, [this] {
        emit downloadChosen();
        accept();
    });
    connect(skip, &QPushButton::clicked, this, [this] {
        emit skipChosen();
        reject();
    });
    connect(later, &QPushButton::clicked, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(text);
    if (!update.releases.isEmpty()) {
        auto *notes = new ReleaseNotesView(std::move(openUrl), this);
        notes->setReleases(update.releases);
        layout->addWidget(notes, 1);
    }
    layout->addWidget(question);
    layout->addWidget(buttons);
    if (update.releases.isEmpty())
        dialogs::fit(this);
    else
        resize(620, 520);
}

} // namespace highraven
