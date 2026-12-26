#include "ui/panels/SessionDetailsPanel.h"

#include "ui/data/PanelSettings.h"
#include "ui/panels/PanelDialog.h"
#include "ui/panels/PanelLookForm.h"
#include "ui/panels/SessionListPanel.h"
#include "ui/sessions/SessionView.h"
#include "ui/sessions/SessionWindows.h"
#include "ui/style/Icons.h"
#include "ui/style/MessageView.h"

#include <QComboBox>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

SessionDetailsPanel::SessionDetailsPanel(const PanelServices &services, QWidget *parent)
    : PanelWidget(parent), m_services(services)
{
    m_column = new QVBoxLayout(this);
    m_column->setContentsMargins(0, 0, 0, 0);
    m_column->setSpacing(0);
    // What the details need is not what the panel needs: see minimumSizeHint().
    m_column->setSizeConstraint(QLayout::SetNoConstraint);

    const QString text = tr("Open in a window");
    m_windowButton = new QToolButton(this);
    m_windowButton->setObjectName(u"detailsWindow"_s);
    m_windowButton->setAutoRaise(true);
    m_windowButton->setIcon(icons::icon(icons::Icon::Detach));
    m_windowButton->setFocusPolicy(Qt::TabFocus);
    m_windowButton->setToolTip(text);
    m_windowButton->setAccessibleName(text);
    connect(m_windowButton, &QToolButton::clicked, this, [this] {
        if (m_view)
            m_services.windows.open(m_view->session());
    });
    showMessage();
}

SessionDetailsPanel::~SessionDetailsPanel()
{
    if (m_list)
        m_list->removeDetailsPanel();
    delete m_windowButton; // the cell's header gives it back without a parent
}

QWidget *SessionDetailsPanel::headerWidget()
{
    return m_windowButton;
}

QString SessionDetailsPanel::session() const
{
    return m_view ? m_view->session() : QString();
}

void SessionDetailsPanel::setSettings(const QJsonObject &settings)
{
    m_settings = settings;
    follow();
}

void SessionDetailsPanel::setDashboardPanels(const QList<DashboardPanel> &panels)
{
    m_lists.clear();
    for (const DashboardPanel &panel : panels) {
        if (auto *list = qobject_cast<SessionListPanel *>(panel.widget))
            m_lists.append({panel.id, panel.name, list});
    }
    // Lists with the same name are told apart by their place in the layout.
    QStringList names;
    for (const List &list : std::as_const(m_lists))
        names << list.name;
    for (qsizetype i = 0; i < m_lists.size(); ++i) {
        if (names.count(names.at(i)) > 1)
            m_lists[i].name =
                tr("%1 (%2)").arg(names.at(i)).arg(names.first(i + 1).count(names.at(i)));
    }
    follow();
    // The only list is taken for good, so that another one does not end the link. Not in place of
    // one that is gone, which Undo can bring back.
    if (const List *only = wanted(); only && m_settings.value(kListKey).toString().isEmpty()) {
        m_settings.insert(kListKey, only->id);
        emit settingsChanged();
    }
}

const SessionDetailsPanel::List *SessionDetailsPanel::wanted() const
{
    const auto chosen =
        std::ranges::find(m_lists, m_settings.value(kListKey).toString(), &List::id);
    if (chosen != m_lists.cend())
        return &*chosen;
    return m_lists.size() == 1 ? &m_lists.first() : nullptr;
}

void SessionDetailsPanel::follow()
{
    const List *found = wanted();
    SessionListPanel *list = found ? found->panel.data() : nullptr;
    if (list != m_list) {
        if (m_list) {
            disconnect(m_list, nullptr, this, nullptr);
            m_list->removeDetailsPanel();
        }
        m_list = list;
        if (list) {
            list->addDetailsPanel();
            connect(list, &SessionListPanel::selectedSessionChanged, this,
                    &SessionDetailsPanel::showSelected);
        }
    }
    showSelected();
}

void SessionDetailsPanel::showEvent(QShowEvent *event)
{
    showSelected();
    PanelWidget::showEvent(event);
}

void SessionDetailsPanel::showSelected()
{
    // While nobody sees it, it asks the collector for nothing. showEvent() makes up for it.
    const QString session = m_list ? m_list->selectedSession() : QString();
    if (!session.isEmpty() && !isVisible())
        return;
    if (session.isEmpty()) {
        showMessage();
    } else if (session != this->session()) {
        auto *view = new SessionView(m_services.data, session, this);
        setContent(view);
        m_view = view;
        m_shownMessage.clear();
    }
    m_windowButton->setEnabled(m_view);
}

void SessionDetailsPanel::showMessage()
{
    QString title = tr("No session selected");
    QString text;
    bool canChoose = false;
    if (const List *list = wanted()) {
        text = tr("Click a session in \"%1\" to see its details here.").arg(list->name);
    } else if (m_lists.isEmpty()) {
        title = tr("No session list");
        text = tr("Add a session list to this dashboard. This panel shows the details of the "
                  "session that is selected in it.");
    } else {
        title = tr("Which session list?");
        text = tr("This panel shows the details of the session that is selected in one of the "
                  "dashboard's session lists.");
        canChoose = true;
    }
    const QString shown = title + u'\n' + text;
    if (shown == m_shownMessage)
        return;
    auto *message = new MessageView({}, title, text, this);
    message->setObjectName(u"emptyPanel"_s);
    if (canChoose) {
        auto *choose = new QPushButton(tr("Choose a Session List..."), message);
        choose->setObjectName(u"chooseList"_s);
        // Later: the choice replaces the text, which this button goes with.
        connect(choose, &QPushButton::clicked, this, [this] { edit(); }, Qt::QueuedConnection);
        message->addWidget(choose);
    }
    setContent(message);
    m_view = nullptr;
    m_shownMessage = shown;
}

void SessionDetailsPanel::setContent(QWidget *content)
{
    if (QWidget *before = std::exchange(m_content, content)) {
        m_column->removeWidget(before);
        before->hide();
        before->deleteLater(); // a button in it may be what ended the selection
    }
    m_column->addWidget(content, 1);
    content->show();
}

void SessionDetailsPanel::edit()
{
    PanelDialog dialog(look().value_or(PanelLook()), window());
    auto *choice = new QComboBox;
    choice->setObjectName(u"sessionList"_s);
    choice->setPlaceholderText(m_lists.isEmpty() ? tr("None on this dashboard")
                                                 : tr("Choose a session list"));
    for (const List &list : std::as_const(m_lists))
        choice->addItem(list.name, list.id);
    const List *current = wanted();
    choice->setCurrentIndex(current ? choice->findData(current->id) : -1);
    choice->setEnabled(!m_lists.isEmpty());
    choice->setToolTip(tr("A click on a session in this list shows its details here."));
    dialog.form()->addRow(tr("Session list"), choice);
    if (dialog.exec() != QDialog::Accepted)
        return;
    if (const QString id = choice->currentData().toString();
        !id.isEmpty() && id != m_settings.value(kListKey).toString()) {
        QJsonObject settings = m_settings;
        settings.insert(kListKey, id);
        setSettings(settings);
        emit settingsChanged();
    }
    changeLook(dialog.look());
}

} // namespace highraven
