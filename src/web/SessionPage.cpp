#include "web/SessionPage.h"

#include "mirante/look/MessageView.h"
#include "ui/sessions/SessionCommands.h"
#include "ui/style/Icons.h"
#include "web/WebPage.h"

#include <QAction>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWebEngineView>

namespace highraven
{

using namespace Qt::StringLiterals;
using icons::Icon;

SessionPage::SessionPage(QWebEngineProfile *profile, const QUrl &address, const QString &title,
                         const QIcon &icon, const QString &account, QWidget *parent)
    : QWidget(parent), m_profile(profile), m_address(address), m_stack(new QStackedWidget(this))
{
    setObjectName(u"sessionPage"_s);
    setWindowTitle(title);
    setWindowIcon(icon);
    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    column->addWidget(makeRow(account));
    column->addWidget(m_stack, 1);
}

SessionPage::~SessionPage()
{
    unload(); // the page can say something as it goes
}

void SessionPage::load()
{
    if (m_view)
        return;
    m_view = new QWebEngineView(m_stack);
    m_page = new WebPage(m_profile, m_view);
    m_view->setPage(m_page);
    m_stack->addWidget(m_view);
    setFocusProxy(m_view);

    // Qt enables and disables its own actions as the page's history changes.
    const QAction *history = m_page->action(QWebEnginePage::Back);
    m_back->setEnabled(history->isEnabled());
    connect(history, &QAction::enabledChanged, m_back, &QAction::setEnabled);
    m_reload->setEnabled(true);
    connect(m_page, &QWebEnginePage::titleChanged, this, &SessionPage::showTitle);
    connect(m_page, &QWebEnginePage::urlChanged, this, &SessionPage::showTitle);
    connect(m_page, &QWebEnginePage::iconChanged, this, [this](const QIcon &icon) {
        if (!icon.isNull()) // as it is while the next page loads
            setWindowIcon(icon);
    });
    connect(m_page, &QWebEnginePage::loadStarted, this,
            [this] { m_stack->setCurrentWidget(m_view); });
    connect(m_page, &WebPage::failed, this, &SessionPage::showFailure);
    m_stack->setCurrentWidget(m_view);
    m_page->load(m_address);
    showTitle();
}

void SessionPage::unload()
{
    if (!m_view)
        return;
    m_address = shownAddress();
    m_page->disconnect(this);
    setFocusProxy(nullptr);
    delete m_view;
    m_view = nullptr;
    m_page = nullptr;
    delete m_message;
    m_back->setEnabled(false);
    m_reload->setEnabled(false);
}

QUrl SessionPage::shownAddress() const
{
    const QUrl shown = m_page ? m_page->url() : QUrl();
    const bool isWeb = shown.scheme() == "https"_L1 || shown.scheme() == "http"_L1;
    return isWeb ? shown : m_address;
}

QWidget *SessionPage::makeRow(const QString &account)
{
    auto *bar = new QWidget(this);
    bar->setObjectName(u"pageToolBar"_s);
    auto *row = new QHBoxLayout(bar);
    row->setContentsMargins(4, 2, 4, 2);
    row->setSpacing(2);
    const auto button = [bar, row](QAction *action) {
        auto *result = new QToolButton(bar);
        result->setDefaultAction(action);
        result->setAutoRaise(true);
        result->setIconSize(QSize(18, 18));
        result->setFocusPolicy(Qt::TabFocus);
        row->addWidget(result);
    };
    const auto add = [&](Icon which, const QString &text, const QKeySequence &key) {
        auto *action = new QAction(icons::icon(which), text, this);
        action->setIconVisibleInMenu(false);
        action->setShortcut(key);
        action->setEnabled(false);
        button(action);
        return action;
    };
    m_back = add(Icon::Back, tr("Back"), QKeySequence::Back);
    connect(m_back, &QAction::triggered, this, [this] { m_view->back(); });
    m_reload = add(Icon::Reload, tr("Reload"), QKeySequence::Refresh);
    connect(m_reload, &QAction::triggered, this, &SessionPage::reload);

    // Whose page this is: the address came from another computer, and the user may sign in here.
    m_host = new QLabel(shownHost(m_address), bar);
    m_host->setObjectName(u"pageHost"_s);
    m_host->setTextFormat(Qt::PlainText);
    m_host->setContentsMargins(8, 0, 8, 0);
    row->addWidget(m_host);
    row->addStretch(1);
    if (!account.isEmpty()) {
        auto *whose = new QLabel(tr("Account: %1").arg(account), bar);
        whose->setObjectName(u"pageAccount"_s);
        whose->setTextFormat(Qt::PlainText);
        whose->setForegroundRole(QPalette::PlaceholderText);
        whose->setContentsMargins(8, 0, 8, 0);
        whose->setToolTip(
            tr("The session belongs to this account. Sign in with it here once: every "
               "account keeps its own sign-in."));
        row->addWidget(whose);
    }
    auto *browser = new QAction(SessionCommands::openPageText(), this);
    browser->setObjectName(u"openPage"_s);
    connect(browser, &QAction::triggered, this,
            [this] { QDesktopServices::openUrl(shownAddress()); });
    button(browser);
    addActions({m_reload, browser}); // the menu of its tab
    return bar;
}

void SessionPage::showTitle()
{
    const QUrl url = m_page->url();
    // Until a page says its title, Chromium gives its address. The tab keeps the title it had.
    const QString title = m_page->title();
    if (!title.isEmpty() && !url.toString().contains(title))
        setWindowTitle(title);
    m_host->setText(shownHost(shownAddress()));
    m_host->setToolTip(QString::fromLatin1(url.toEncoded(QUrl::RemoveUserInfo)));
}

void SessionPage::showFailure(const QString &reason)
{
    delete m_message;
    auto *message =
        new mirante::MessageView(icons::icon(Icon::Unknown),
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
