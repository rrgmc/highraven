#include "web/SessionPage.h"

#include "ui/WindowMenu.h"
#include "ui/sessions/SessionCommands.h"
#include "ui/style/Icons.h"
#include "ui/style/MessageView.h"
#include "web/WebPage.h"

#include <QAction>
#include <QDesktopServices>
#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>
#include <QToolBar>
#include <QWebEngineView>

namespace highraven
{

using namespace Qt::StringLiterals;
using icons::Icon;

SessionPage::SessionPage(QWebEngineProfile *profile, const QUrl &address, const QString &title,
                         const QString &account, const QList<QAction *> &appActions,
                         QWidget *parent)
    : QMainWindow(parent), m_address(address), m_title(title), m_stack(new QStackedWidget(this)),
      m_view(new QWebEngineView(m_stack)), m_page(new WebPage(profile, m_view))
{
    setObjectName(u"sessionPage"_s);
    resize(1100, 800);
    m_view->setPage(m_page);
    m_stack->addWidget(m_view);
    setCentralWidget(m_stack);
    makeToolBar(account);

    // Not Escape, which means something to the page.
    auto *close = new QAction(tr("Close"), this);
    close->setShortcut(QKeySequence::Close);
    connect(close, &QAction::triggered, this, &QWidget::close);
    addAction(close);
    addMacMenus(this, close, appActions);

    connect(m_page, &QWebEnginePage::titleChanged, this, &SessionPage::showTitle);
    connect(m_page, &QWebEnginePage::urlChanged, this, &SessionPage::showTitle);
    connect(m_page, &QWebEnginePage::loadStarted, this,
            [this] { m_stack->setCurrentWidget(m_view); });
    connect(m_page, &WebPage::failed, this, &SessionPage::showFailure);
    m_page->load(m_address);
    showTitle();
}

SessionPage::~SessionPage()
{
    delete m_view; // with the page, which can say something as it goes
}

void SessionPage::makeToolBar(const QString &account)
{
    auto *bar = addToolBar(tr("Page"));
    bar->setObjectName(u"pageToolBar"_s);
    bar->setMovable(false);
    bar->toggleViewAction()->setEnabled(false); // no menu that would hide it for good
    const auto add = [&](Icon which, const QString &text, const QKeySequence &key) {
        QAction *action = bar->addAction(icons::icon(which), text);
        action->setShortcut(key);
        return action;
    };
    QAction *back = add(Icon::Back, tr("Back"), QKeySequence::Back);
    connect(back, &QAction::triggered, m_view, &QWebEngineView::back);
    // Qt enables and disables its own actions as the page's history changes.
    const QAction *history = m_page->action(QWebEnginePage::Back);
    back->setEnabled(history->isEnabled());
    connect(history, &QAction::enabledChanged, back, &QAction::setEnabled);
    connect(add(Icon::Reload, tr("Reload"), QKeySequence::Refresh), &QAction::triggered, this,
            &SessionPage::reload);

    // Whose page this is: the address came from another computer, and the user may sign in here.
    m_host = new QLabel(bar);
    m_host->setObjectName(u"pageHost"_s);
    m_host->setTextFormat(Qt::PlainText);
    m_host->setContentsMargins(8, 0, 8, 0);
    bar->addWidget(m_host);
    auto *space = new QWidget(bar);
    space->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    bar->addWidget(space);
    if (!account.isEmpty()) {
        auto *whose = new QLabel(tr("Account: %1").arg(account), bar);
        whose->setObjectName(u"pageAccount"_s);
        whose->setTextFormat(Qt::PlainText);
        whose->setForegroundRole(QPalette::PlaceholderText);
        whose->setContentsMargins(8, 0, 8, 0);
        whose->setToolTip(tr("The session belongs to this account. Sign in with it here once: every "
                             "account keeps its own sign-in."));
        bar->addWidget(whose);
    }
    QAction *browser = bar->addAction(SessionCommands::openPageText(), this, [this] {
        const QUrl shown = m_page->url();
        const bool isWeb = shown.scheme() == "https"_L1 || shown.scheme() == "http"_L1;
        QDesktopServices::openUrl(isWeb ? shown : m_address);
    });
    browser->setObjectName(u"openPage"_s);
}

void SessionPage::showTitle()
{
    const QString title = m_page->title();
    // Until a page says its title, Chromium gives its address.
    const bool isAddress = title.isEmpty() || m_page->url().toString().contains(title);
    setWindowTitle(isAddress ? m_title : title);
    const QUrl url = m_page->url();
    m_host->setText(url.host().isEmpty() ? m_address.host() : url.host());
    m_host->setToolTip(url.toDisplayString());
}

void SessionPage::showFailure(const QString &reason)
{
    delete m_message;
    auto *message = new MessageView(icons::icon(Icon::Unknown),
                                    tr("%1 could not be shown").arg(m_host->text()), reason, m_stack);
    message->setObjectName(u"pageFailure"_s);
    auto *again = new QPushButton(tr("Reload"), message);
    connect(again, &QPushButton::clicked, this, &SessionPage::reload);
    message->addWidget(again);
    m_message = message;
    m_stack->addWidget(message);
    m_stack->setCurrentWidget(message);
}

void SessionPage::reload()
{
    // Nothing to reload when not even the first page came.
    if (m_page->url().isEmpty())
        m_page->load(m_address);
    else
        m_page->triggerAction(QWebEnginePage::Reload);
}

} // namespace highraven
