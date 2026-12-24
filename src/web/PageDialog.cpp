#include "web/PageDialog.h"

#include "web/WebPage.h"

#include <QScreen>
#include <QVBoxLayout>
#include <QWebEngineView>

namespace highraven
{

using namespace Qt::StringLiterals;

PageDialog::PageDialog(QWebEngineProfile *profile, const QSize &wanted, QWidget *parent)
    : QDialog(parent), m_view(new QWebEngineView(this)), m_page(new WebPage(profile, m_view))
{
    setObjectName(u"pageDialog"_s);
    setAttribute(Qt::WA_DeleteOnClose);
    m_view->setPage(m_page);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_view);
    connect(m_page, &QWebEnginePage::windowCloseRequested, this, &QDialog::close);
    connect(m_page, &QWebEnginePage::titleChanged, this, &PageDialog::showTitle);
    connect(m_page, &QWebEnginePage::urlChanged, this, &PageDialog::showTitle);
    showTitle();
    resize(wanted.expandedTo({500, 600}).boundedTo(screen()->availableSize()));
}

PageDialog::~PageDialog()
{
    delete m_view; // with the page, which can say something as it goes
}

// The host too, as passwords are typed here.
void PageDialog::showTitle()
{
    const QString host = m_page->url().host();
    const QString title = m_page->title().isEmpty() ? tr("Sign In") : m_page->title();
    setWindowTitle(host.isEmpty() ? title : tr("%1 (%2)").arg(title, host));
}

} // namespace highraven
