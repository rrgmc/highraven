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
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

SessionDetailsPanel::SessionDetailsPanel(const PanelServices &services, QWidget *parent)
    : PanelWidget(parent), m_services(services), m_seen(services.data, *this)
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
    for (const QPointer<SessionListPanel> &list : std::as_const(m_followed)) {
        if (list)
            list->removeDetailsPanel();
    }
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
}

const SessionDetailsPanel::List *SessionDetailsPanel::chosen() const
{
    const auto found = std::ranges::find(m_lists, m_settings.value(kListKey).toString(), &List::id);
    return found != m_lists.cend() ? &*found : nullptr;
}

void SessionDetailsPanel::follow()
{
    QList<SessionListPanel *> wanted;
    const List *only = chosen();
    for (const List &list : std::as_const(m_lists)) {
        if (list.panel && (!only || &list == only))
            wanted << list.panel;
    }
    m_followed.removeIf([&](const QPointer<SessionListPanel> &list) {
        if (list && wanted.contains(list))
            return false;
        if (list)
            unfollow(list);
        return true;
    });
    for (SessionListPanel *list : std::as_const(wanted)) {
        if (m_followed.contains(list))
            continue;
        m_followed.append(list);
        list->addDetailsPanel();
        const auto take = [this, list] {
            putFirst(list);
            showSelected();
        };
        connect(list, &SessionListPanel::selectedSessionChanged, this, take);
        connect(list, &SessionListPanel::selectedSessionPicked, this, take);
        // Not in showSelected(): that also shows what was selected already.
        connect(list, &SessionListPanel::selectedByUser, this, [this](const QString &session) {
            if (session == this->session())
                m_seen.begin(session);
        });
    }
    showSelected();
}

void SessionDetailsPanel::unfollow(SessionListPanel *list)
{
    disconnect(list, nullptr, this, nullptr);
    list->removeDetailsPanel();
}

void SessionDetailsPanel::putFirst(SessionListPanel *list)
{
    if (list->selectedSession().isEmpty())
        return;
    if (const qsizetype at = m_followed.indexOf(list); at > 0)
        m_followed.move(at, 0);
}

void SessionDetailsPanel::showEvent(QShowEvent *event)
{
    showSelected();
    PanelWidget::showEvent(event);
}

void SessionDetailsPanel::showSelected()
{
    const auto found = std::ranges::find_if(
        m_followed, [](const auto &list) { return list && !list->selectedSession().isEmpty(); });
    const QString session = found != m_followed.cend() ? (*found)->selectedSession() : QString();
    // While nobody sees it, it asks the collector for nothing. showEvent() makes up for it.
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
    if (m_lists.isEmpty()) {
        title = tr("No session list");
        text = tr("Add a session list to this dashboard. This panel shows the details of the "
                  "session that is selected in it.");
    } else if (const List *list = chosen()) {
        text = tr("Click a session in \"%1\" to see its details here.").arg(list->name);
    } else {
        text = tr("Click a session in a session list to see its details here.");
    }
    const QString shown = title + u'\n' + text;
    if (shown == m_shownMessage)
        return;
    auto *message = new MessageView({}, title, text, this);
    message->setObjectName(u"emptyPanel"_s);
    setContent(message);
    m_view = nullptr;
    m_shownMessage = shown;
}

void SessionDetailsPanel::setContent(QWidget *content)
{
    m_seen.end();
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
    choice->addItem(tr("All session lists"), QString());
    for (const List &list : std::as_const(m_lists))
        choice->addItem(list.name, list.id);
    const List *current = chosen();
    const int before = current ? choice->findData(current->id) : 0;
    choice->setCurrentIndex(before);
    choice->setToolTip(tr("A click on a session in this list shows its details here. With all "
                          "lists, the session that was selected last shows."));
    dialog.form()->addRow(tr("Session list"), choice);
    if (dialog.exec() != QDialog::Accepted)
        return;
    // Unchanged, a list that is gone stays chosen, for when Undo brings it back.
    if (choice->currentIndex() != before) {
        QJsonObject settings = m_settings;
        if (const QString id = choice->currentData().toString(); !id.isEmpty())
            settings.insert(kListKey, id);
        else
            settings.remove(kListKey);
        setSettings(settings);
        emit settingsChanged();
    }
    changeLook(dialog.look());
}

} // namespace highraven
