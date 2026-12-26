#include "ui/ReleaseNotesView.h"

#include <QLocale>
#include <QPushButton>
#include <QScrollBar>
#include <QStringList>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTextDocument>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// QTextBrowser would read a picture from a file of this computer.
class NotesBrowser : public QTextBrowser
{
public:
    using QTextBrowser::QTextBrowser;

protected:
    QVariant loadResource(int /*type*/, const QUrl & /*name*/) override { return {}; }
};

} // namespace

ReleaseNotesView::ReleaseNotesView(std::function<void(const QUrl &)> openUrl, QWidget *parent)
    : QWidget(parent),
      m_text(new NotesBrowser(this)),
      m_older(new QPushButton(tr("Show &Older Versions"), this))
{
    m_text->setObjectName(u"releaseNotes"_s);
    m_text->setOpenLinks(false);
    m_text->document()->setIndentWidth(20);
    m_text->document()->setDocumentMargin(10);
    connect(m_text, &QTextBrowser::anchorClicked, this,
            [openUrl = std::move(openUrl)](const QUrl &url) {
                if (url.scheme() == "https"_L1 || url.scheme() == "http"_L1)
                    openUrl(url);
            });
    m_older->setObjectName(u"olderVersions"_s);
    m_older->setAutoDefault(false);
    m_older->hide();
    connect(m_older, &QPushButton::clicked, this, &ReleaseNotesView::showOlder);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_text, 1);
    layout->addWidget(m_older, 0, Qt::AlignHCenter);
}

void ReleaseNotesView::setReleases(QList<shared::update_check::Release> releases, QString installed)
{
    m_releases = std::move(releases);
    m_installed = std::move(installed);
    m_shown = 0;
    showOlder();
    m_text->verticalScrollBar()->setValue(0);
}

void ReleaseNotesView::showOlder()
{
    m_shown = std::min(m_shown + step, m_releases.size());
    m_older->setVisible(m_shown < m_releases.size());
    // The older ones come under what is read now, which stays in place.
    const int place = m_text->verticalScrollBar()->value();
    write();
    m_text->verticalScrollBar()->setValue(place);
}

QString ReleaseNotesView::text() const
{
    return m_text->toPlainText();
}

void ReleaseNotesView::write()
{
    QStringList parts;
    for (const auto &release : std::as_const(m_releases).first(m_shown)) {
        QString title = release.version;
        if (release.date.isValid())
            title += u" · "_s + QLocale().toString(release.date, QLocale::LongFormat);
        if (!m_installed.isEmpty() &&
            shared::update_check::compareVersions(release.version, m_installed) == 0)
            title += u" · "_s + tr("installed");
        parts << u"## "_s + title << release.notes;
    }
    m_text->document()->setMarkdown(parts.join("\n\n"_L1), {QTextDocument::MarkdownDialectGitHub,
                                                            QTextDocument::MarkdownNoHTML});

    // More room above a version than above its sections.
    for (QTextBlock block = m_text->document()->begin(); block.isValid(); block = block.next()) {
        QTextBlockFormat format = block.blockFormat();
        if (format.headingLevel() == 2) {
            format.setTopMargin(block.position() > 0 ? 24 : 0);
            format.setBottomMargin(8);
            QTextCursor(block).setBlockFormat(format);
        }
    }
    // The cursor is at the end now, and the view scrolls to it when it shows.
    m_text->setTextCursor(QTextCursor(m_text->document()));
}

} // namespace highraven
