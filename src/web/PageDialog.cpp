#include "web/PageDialog.h"

#include "web/WebPage.h"

#include <QLabel>
#include <QScreen>
#include <QVBoxLayout>
#include <QWebEngineView>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kMargin = 12;

} // namespace

PageDialog::PageDialog(QWebEngineProfile *profile, const QSize &wanted, QWidget *parent)
    : QDialog(parent),
      m_host(new QLabel(this)),
      m_view(new QWebEngineView(this)),
      m_page(new WebPage(profile, m_view))
{
    setObjectName(u"pageDialog"_s);
    setAttribute(Qt::WA_DeleteOnClose);
    m_view->setPage(m_page);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    m_host->setObjectName(u"pageHost"_s);
    m_host->setTextFormat(Qt::PlainText);
    m_host->setContentsMargins(kMargin, 4, kMargin, 4);
    m_host->setMinimumWidth(1); // a long one does not widen the window
    layout->addWidget(m_host);
    layout->addWidget(m_view, 1);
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

void PageDialog::resizeEvent(QResizeEvent *event)
{
    QDialog::resizeEvent(event);
    showHost();
}

// The host too, as passwords are typed here. First, as the page chooses how long its title is.
void PageDialog::showTitle()
{
    const QString host = shownHost(m_page->url());
    const QString title = m_page->title().isEmpty() ? tr("Sign In") : m_page->title();
    setWindowTitle(host.isEmpty() ? title : tr("%1: %2", "host: title").arg(host, title));
    showHost();
}

// Its end says whose it is, so a long one loses its start.
void PageDialog::showHost()
{
    const QString host = shownHost(m_page->url());
    m_host->setText(m_host->fontMetrics().elidedText(host, Qt::ElideLeft, width() - 2 * kMargin));
    m_host->setToolTip(host);
}

} // namespace highraven
