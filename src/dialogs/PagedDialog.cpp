#include "dialogs/PagedDialog.h"

#include "dialogs/AppStyle.h"
#include "dialogs/DialogParts.h"
#include "dialogs/TabList.h"
#include "dialogs/TabWheel.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QStyle>
#include <QTabBar>
#include <QTabWidget>
#include <QVBoxLayout>

namespace highraven
{

using namespace Qt::StringLiterals;

PagedDialog::PagedDialog(QWidget *parent) : QDialog(parent)
{
    m_tabs = new QTabWidget(this);
    m_tabs->setObjectName(u"pages"_s);
    AppStyle::setFormTabs(m_tabs, 0);
    TabWheel::scroll(m_tabs->tabBar());
    TabList::addTo(m_tabs);
    m_problem = dialogs::makeText(this, u"problem"_s);
    m_problem->hide();
    m_buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    okButton()->setObjectName(u"ok"_s);
    connect(m_buttons, &QDialogButtonBox::accepted, this, [this] {
        okButton()->setEnabled(false);
        applyThen([dialog = QPointer<PagedDialog>(this)](const QString &problem) {
            if (!dialog)
                return;
            dialog->okButton()->setEnabled(true);
            dialog->say(problem);
            if (problem.isEmpty())
                dialog->accept();
        });
    });
    connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_tabs, 1);
    layout->addWidget(m_problem);
    layout->addWidget(m_buttons);
    resize(660, 480);
}

QPushButton *PagedDialog::okButton() const
{
    return m_buttons->button(QDialogButtonBox::Ok);
}

void PagedDialog::showPage(const QString &name)
{
    for (int i = 0; i < m_tabs->count(); ++i) {
        if (m_tabs->widget(i)->objectName() == name)
            m_tabs->setCurrentIndex(i);
    }
}

QFormLayout *PagedDialog::addForm(const QString &name, const QString &title, const QString &about)
{
    auto *page = new QWidget(m_tabs);
    page->setObjectName(name);
    auto *layout = new QVBoxLayout(page);
    if (!about.isEmpty()) {
        layout->addWidget(dialogs::makeText(page, u"about"_s, about));
        layout->addSpacing(8);
    }
    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    layout->addLayout(form);
    layout->addStretch(1);
    m_tabs->addTab(page, title);
    return form;
}

void PagedDialog::addDialog(QDialog *page)
{
    page->setParent(m_tabs, Qt::Widget);
    page->setAttribute(Qt::WA_Moved); // or it centers itself on its parent when it shows
    if (const auto *box = page->findChild<QDialogButtonBox *>()) {
        if (QPushButton *close = box->button(QDialogButtonBox::Close))
            close->hide();
    }
    page->installEventFilter(this);
    m_tabs->addTab(page, page->windowTitle());
}

// Escape closes a dialog, and would leave an empty page.
bool PagedDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::KeyPress &&
        static_cast<QKeyEvent *>(event)->matches(QKeySequence::Cancel)) {
        reject();
        return true;
    }
    return QDialog::eventFilter(watched, event);
}

void PagedDialog::say(const QString &problem)
{
    m_problem->setText(problem);
    m_problem->setVisible(!problem.isEmpty());
    dialogs::fit(this);
}

void PagedDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    // Every tab in sight, rather than behind arrows.
    const QMargins margins = layout()->contentsMargins();
    const int tabs = m_tabs->tabBar()->sizeHint().width() + margins.left() + margins.right() +
                     2 * style()->pixelMetric(QStyle::PM_DefaultFrameWidth, nullptr, this);
    if (width() < tabs)
        resize(tabs, height());
    dialogs::fit(this);
}

} // namespace highraven
