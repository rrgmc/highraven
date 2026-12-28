#pragma once

#include <QDialog>

class QLabel;
class QWebEngineProfile;
class QWebEngineView;

namespace highraven
{

class WebPage;

// The small window that a page opens to sign in with another site, which closes it when it is done.
// After the LoginDialog of Mirante Pages.
class PageDialog : public QDialog
{
    Q_OBJECT

public:
    PageDialog(QWebEngineProfile *profile, const QSize &wanted, QWidget *parent);
    ~PageDialog() override;

    WebPage *page() const { return m_page; }

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void showTitle();
    void showHost();

    QLabel *m_host = nullptr; // whose page it is, in a line that the page cannot write in
    QWebEngineView *m_view = nullptr;
    WebPage *m_page = nullptr;
};

} // namespace highraven
