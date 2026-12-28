#include "web/WebPage.h"

#include "web/PageDialog.h"

#include <QDesktopServices>
#include <QMessageBox>
#include <QWebEngineLoadingInfo>
#include <QWebEngineNewWindowRequest>
#include <QWebEnginePermission>
#include <QWebEngineView>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kAborted = -3; // Chromium's net::ERR_ABORTED: a download, or another page came first

bool isWebAddress(const QUrl &url)
{
    return url.scheme() == "https"_L1 || url.scheme() == "http"_L1;
}

} // namespace

WebPage::WebPage(QWebEngineProfile *profile, QObject *parent) : QWebEnginePage(profile, parent)
{
    connect(this, &QWebEnginePage::newWindowRequested, this, &WebPage::openBeside);
    connect(this, &QWebEnginePage::permissionRequested, this, &WebPage::decide);
    connect(this, &QWebEnginePage::loadingChanged, this, [this](const QWebEngineLoadingInfo &info) {
        // The page that a server sends with an error, such as 404, is shown as it is.
        if (info.status() != QWebEngineLoadingInfo::LoadFailedStatus ||
            info.errorDomain() == QWebEngineLoadingInfo::HttpStatusCodeDomain ||
            info.errorCode() == kAborted)
            return;
        emit failed(info.errorString().isEmpty() ? tr("Error %1").arg(info.errorCode())
                                                 : info.errorString());
    });
    connect(this, &QWebEnginePage::renderProcessTerminated, this,
            [this](RenderProcessTerminationStatus status) {
                if (status != NormalTerminationStatus)
                    emit failed(tr("The page stopped."));
            });
}

QWidget *WebPage::window() const
{
    const QWebEngineView *view = QWebEngineView::forPage(this);
    return view ? view->window() : nullptr;
}

void WebPage::openBeside(QWebEngineNewWindowRequest &request)
{
    const QUrl url = request.requestedUrl();
    // A window with a size is how a site signs in with another. One without an address yet gets it
    // from the page's script, so it cannot go to the browser.
    const bool isSignIn = request.destination() == QWebEngineNewWindowRequest::InNewDialog;
    if (isSignIn || url.isEmpty() || url.scheme() == "about"_L1) {
        auto *dialog = new PageDialog(profile(), request.requestedGeometry().size(), window());
        // It can outlive neither this page's web folder nor the window that waits for it.
        connect(this, &QObject::destroyed, dialog, [dialog] { delete dialog; });
        request.openIn(dialog->page());
        dialog->show();
        return;
    }
    if (isWebAddress(url))
        QDesktopServices::openUrl(url);
}

void WebPage::decide(QWebEnginePermission permission)
{
    QWidget *asker = window();
    if (permission.permissionType() != QWebEnginePermission::PermissionType::ClipboardReadWrite ||
        !asker) {
        permission.deny();
        return;
    }
    auto *question = new QMessageBox(
        QMessageBox::Question, tr("Use the Clipboard"),
        tr("May %1 read and change the clipboard?").arg(shownHost(permission.origin())),
        QMessageBox::Yes | QMessageBox::No, asker);
    question->setObjectName(u"clipboardQuestion"_s);
    question->setAttribute(Qt::WA_DeleteOnClose);
    question->setTextFormat(Qt::PlainText);
    connect(question, &QMessageBox::finished, this, [permission](int answer) {
        if (!permission.isValid())
            return;
        if (answer == QMessageBox::Yes)
            permission.grant();
        else
            permission.deny();
    });
    connect(this, &QObject::destroyed, question, &QWidget::close);
    question->open();
}

QString shownHost(const QUrl &url)
{
    return url.host(QUrl::FullyEncoded);
}

} // namespace highraven
