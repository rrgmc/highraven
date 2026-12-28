#pragma once

#include <QDialog>

#include <functional>

class QDialogButtonBox;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QStackedWidget;

namespace highraven
{

class SettingsPage;

// A window with the settings of a program: the names of its pages at the left, under headings where
// there are several kinds, and the page that is chosen beside them, over OK and Cancel. Some pages
// are other dialogs of ours, whose own buttons act at once.
class PagedDialog : public QDialog
{
    Q_OBJECT

public:
    explicit PagedDialog(QWidget *parent = nullptr);

    // Brings the page with that name to the front.
    void showPage(const QString &name);
    // Brings the page that `field` is on to the front, opens what hides it there, and goes to it.
    void showField(QWidget *field);
    // The object name of the page in front.
    QString currentPage() const;

    // These build it, also from parts that several windows share (tray/CollectorPages.h).
    // A heading in the list, over the pages that follow.
    void addHeading(const QString &text);
    // A page with cards, below a text about them, which may be empty.
    SettingsPage *addPage(const QString &name, const QString &title, const QString &about = {});
    // A dialog as a page. It goes with this, and its Close button goes away.
    void addDialog(QDialog *page);
    // A problem below the pages; empty for none.
    void say(const QString &problem);
    QPushButton *okButton() const;

    using Done = std::function<void(const QString &problem)>;

protected:
    // Takes the settings, and gives what is wrong with them, or an empty text to close.
    virtual QString apply() { return {}; }
    // The same for settings that take a while: calls `done` once, maybe later, and OK is off
    // meanwhile. By default with what apply() gives.
    virtual void applyThen(const Done &done) { done(apply()); }

    void showEvent(QShowEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void add(QWidget *page, const QString &name, const QString &title);
    void fitPages();

    QListWidget *m_list = nullptr;
    QStackedWidget *m_pages = nullptr;
    QLabel *m_problem = nullptr;
    QDialogButtonBox *m_buttons = nullptr;
    bool m_wasShown = false;
};

} // namespace highraven
