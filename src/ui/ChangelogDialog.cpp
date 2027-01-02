#include "ui/ChangelogDialog.h"

#include "mirante/look/MessageView.h"
#include "ui/ReleaseNotesView.h"
#include "ui/style/Icons.h"

#include <highraven/Version.h>

#include <QDialogButtonBox>
#include <QPushButton>
#include <QStackedWidget>
#include <QVBoxLayout>

#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;
namespace uc = shared::update_check;

ChangelogDialog::ChangelogDialog(const QUrl &changelog, const QUrl &page,
                                 std::function<void(const QUrl &)> openUrl, QWidget *parent)
    : QDialog(parent),
      m_pages(new QStackedWidget(this)),
      m_notes(new ReleaseNotesView(openUrl, m_pages))
{
    setObjectName(u"changelogDialog"_s);
    setWindowTitle(tr("Changelog"));

    uc::Changelog::Options options;
    options.appName = u"highraven"_s;
    options.currentVersion = QString::fromLatin1(kVersion);
    options.url = changelog;
    m_changelog = new uc::Changelog(std::move(options), this);
    connect(m_changelog, &uc::Changelog::finished, this, &ChangelogDialog::finished);

    m_pages->addWidget(m_notes);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    QPushButton *releases = buttons->addButton(tr("&Releases Page"), QDialogButtonBox::ActionRole);
    releases->setObjectName(u"releasesPage"_s);
    releases->setAutoDefault(false);
    connect(releases, &QPushButton::clicked, this,
            [openUrl = std::move(openUrl), page] { openUrl(page); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_pages, 1);
    layout->addWidget(buttons);
    resize(680, 600);
    fetch();
}

void ChangelogDialog::fetch()
{
    turnTo(new mirante::MessageView(icons::icon(icons::Icon::Reload),
                                    tr("Reading the changelog..."), {}, m_pages));
    m_changelog->fetch();
}

void ChangelogDialog::finished(const QList<uc::Release> &releases, const QString &error)
{
    if (!releases.isEmpty()) {
        m_notes->setReleases(releases, QString::fromLatin1(kVersion));
        turnTo(m_notes);
        return;
    }
    auto *failed =
        new mirante::MessageView(icons::icon(icons::Icon::Unknown),
                                 tr("High Raven could not read the changelog"), error, m_pages);
    auto *again = new QPushButton(tr("&Try Again"), failed);
    again->setObjectName(u"tryAgain"_s);
    connect(again, &QPushButton::clicked, this, &ChangelogDialog::fetch);
    failed->addWidget(again);
    turnTo(failed);
}

void ChangelogDialog::turnTo(QWidget *page)
{
    if (m_message)
        m_message->deleteLater(); // "Try Again" is in it, and may be what called
    m_message = page == m_notes ? nullptr : page;
    if (m_message)
        m_pages->addWidget(m_message);
    m_pages->setCurrentWidget(page);
}

} // namespace highraven
