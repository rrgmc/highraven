#include "ui/panels/SessionDetailsPanel.h"

#include "mirante/dashboard/panels/PanelDialog.h"
#include "mirante/dashboard/panels/PanelLookForm.h"
#include "mirante/look/MessageView.h"
#include "mirante/look/SwitchBox.h"
#include "ui/data/PanelSettings.h"
#include "ui/data/SessionListModel.h"
#include "ui/panels/SessionListPanel.h"
#include "ui/sessions/SessionView.h"
#include "ui/sessions/SessionWindows.h"
#include "ui/style/Icons.h"
#include "ui/style/PinnedBar.h"

#include <QAction>
#include <QComboBox>
#include <QDragEnterEvent>
#include <QHBoxLayout>
#include <QMenu>
#include <QPainter>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

SessionView::TimelineOptions timelineOptions(const QJsonObject &settings)
{
    return {.isShown = settings.value(kTimelineKey).toBool(true),
            .mayBeBeside = settings.value(kTimelineBesideKey).toBool(true)};
}

// Says what a drop does. The mouse goes through it to the panel.
class DropMark : public QWidget
{
public:
    explicit DropMark(QWidget *parent) : QWidget(parent)
    {
        setObjectName(u"dropMark"_s);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        hide();
    }

protected:
    void paintEvent(QPaintEvent * /*event*/) override
    {
        QPainter painter(this);
        QColor fill = palette().color(QPalette::Base);
        fill.setAlphaF(0.85F);
        painter.fillRect(rect(), fill);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(palette().color(QPalette::Highlight), 2));
        painter.drawRoundedRect(QRectF(rect()).adjusted(3, 3, -3, -3), 6, 6);
        painter.setPen(palette().color(QPalette::Text));
        painter.drawText(rect().adjusted(12, 12, -12, -12), Qt::AlignCenter | Qt::TextWordWrap,
                         SessionDetailsPanel::tr("Drop to pin the session here"));
    }
};

} // namespace

SessionDetailsPanel::SessionDetailsPanel(const PanelServices &services, QWidget *parent)
    : PanelWidget(parent), m_services(services), m_seen(services.data, *this)
{
    m_column = new QVBoxLayout(this);
    m_column->setContentsMargins(0, 0, 0, 0);
    m_column->setSpacing(0);
    // What the details need is not what the panel needs: see minimumSizeHint().
    m_column->setSizeConstraint(QLayout::SetNoConstraint);

    m_pinnedBar =
        new PinnedBar(tr("Pinned to this session"),
                      tr("This panel keeps its session, whatever is selected in the lists."), this);
    connect(m_pinnedBar, &PinnedBar::unpinned, this, [this] { setPinned(false); });
    m_column->addWidget(m_pinnedBar);
    m_dropMark = new DropMark(this);
    setAcceptDrops(true);

    m_buttons = new QWidget(this);
    auto *row = new QHBoxLayout(m_buttons);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(2);
    const auto addButton = [this, row](const QString &name, icons::Icon icon, const QString &text) {
        auto *button = new QToolButton(m_buttons);
        button->setObjectName(name);
        button->setAutoRaise(true);
        button->setIcon(icons::icon(icon));
        button->setFocusPolicy(Qt::TabFocus);
        button->setToolTip(text);
        button->setAccessibleName(text);
        row->addWidget(button);
        return button;
    };
    m_pinButton = addButton(u"pinSession"_s, icons::Icon::Pin, tr("Pin this session"));
    m_pinButton->setCheckable(true);
    connect(m_pinButton, &QToolButton::clicked, this, &SessionDetailsPanel::setPinned);
    m_windowButton = addButton(u"detailsWindow"_s, icons::Icon::Detach, tr("Open in a window"));
    connect(m_windowButton, &QToolButton::clicked, this, [this] {
        if (m_view)
            m_services.windows.open(m_view->session());
    });
    showMessage();
    updateButtons();
}

SessionDetailsPanel::~SessionDetailsPanel()
{
    delete m_buttons; // the cell's header gives them back without a parent
}

QWidget *SessionDetailsPanel::headerWidget()
{
    return m_buttons;
}

void SessionDetailsPanel::fillCellMenu(QMenu *menu)
{
    QAction *pin = menu->addAction(tr("Pin This Session"), this, &SessionDetailsPanel::setPinned);
    pin->setObjectName(u"pinSession"_s);
    pin->setCheckable(true);
    pin->setChecked(isPinned());
    pin->setEnabled(m_pinButton->isEnabled());
}

QString SessionDetailsPanel::pinned() const
{
    return m_settings.value(kPinnedKey).toString();
}

void SessionDetailsPanel::setPinned(bool isPinned)
{
    if (isPinned != this->isPinned() && !(isPinned && session().isEmpty())) {
        if (isPinned)
            m_settings.insert(kPinnedKey, session());
        else
            m_settings.remove(kPinnedKey);
        emit settingsChanged();
        showSelected();
    }
    updateButtons();
}

void SessionDetailsPanel::pinTo(const QString &session)
{
    if (session == pinned())
        return;
    m_settings.insert(kPinnedKey, session);
    emit settingsChanged();
    showSelected();
    if (session == this->session())
        m_seen.begin(session); // who drops it here wants to read it
}

void SessionDetailsPanel::resizeEvent(QResizeEvent *event)
{
    mirante::PanelWidget::resizeEvent(event);
    m_dropMark->setGeometry(rect());
}

void SessionDetailsPanel::dragEnterEvent(QDragEnterEvent *event)
{
    // One panel shows one session.
    const QStringList sessions = SessionListModel::draggedSessions(event->mimeData());
    if (sessions.size() != 1 || !m_services.data.find(sessions.first()))
        return;
    event->setDropAction(Qt::MoveAction);
    event->accept();
    m_dropMark->setGeometry(rect());
    m_dropMark->raise();
    m_dropMark->show();
}

void SessionDetailsPanel::dragLeaveEvent(QDragLeaveEvent * /*event*/)
{
    m_dropMark->hide();
}

void SessionDetailsPanel::dropEvent(QDropEvent *event)
{
    m_dropMark->hide();
    const QStringList sessions = SessionListModel::draggedSessions(event->mimeData());
    if (sessions.size() != 1 || !m_services.data.find(sessions.first()))
        return;
    event->setDropAction(Qt::MoveAction);
    event->accept();
    pinTo(sessions.first());
}

QString SessionDetailsPanel::session() const
{
    return m_view ? m_view->session() : QString();
}

void SessionDetailsPanel::setSettings(const QJsonObject &settings)
{
    m_settings = settings;
    if (m_view)
        m_view->setTimelineOptions(timelineOptions(m_settings));
    follow();
}

void SessionDetailsPanel::setDashboardPanels(const QList<mirante::DashboardPanel> &panels)
{
    m_lists.clear();
    for (const mirante::DashboardPanel &panel : panels) {
        if (auto *list = qobject_cast<SessionListPanel *>(panel.widget))
            m_lists.append({panel.id, panel.name, list});
    }
    QStringList names;
    for (const List &list : std::as_const(m_lists))
        names << list.name;
    names = mirante::toldApart(names);
    for (qsizetype i = 0; i < m_lists.size(); ++i)
        m_lists[i].name = names.at(i);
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
    mirante::PanelWidget::showEvent(event);
}

void SessionDetailsPanel::showSelected()
{
    const auto found = std::ranges::find_if(
        m_followed, [](const auto &list) { return list && !list->selectedSession().isEmpty(); });
    const QString session = isPinned()                   ? pinned()
                            : found != m_followed.cend() ? (*found)->selectedSession()
                                                         : QString();
    // While nobody sees it, it asks the collector for nothing. showEvent() makes up for it.
    if (!session.isEmpty() && !isVisible())
        return;
    if (session.isEmpty()) {
        showMessage();
    } else if (session != this->session()) {
        auto *view = new SessionView(m_services.data, session, this);
        view->setTimelineOptions(timelineOptions(m_settings));
        connect(view, &SessionView::isGone, this, [this, view] {
            if (view == m_view)
                setPinned(false);
        });
        setContent(view);
        m_view = view;
        m_shownMessage.clear();
    }
    updateButtons();
}

void SessionDetailsPanel::updateButtons()
{
    m_windowButton->setEnabled(m_view);
    // Also where the title bar with the pin is hidden.
    m_pinnedBar->setVisible(isPinned());
    // One that is pinned can always be let go.
    m_pinButton->setEnabled(m_view || isPinned());
    m_pinButton->setChecked(isPinned());
    m_pinButton->setToolTip(
        isPinned() ? tr("Pinned to this session. Click to show the selected one again.")
                   : tr("Pin this session, so that it stays here whatever is selected"));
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
    auto *message = new mirante::MessageView({}, title, text, this);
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
    mirante::PanelDialog dialog(look().value_or(mirante::PanelLook()), window());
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
    const auto addSwitch = [&dialog](const QString &text, const QString &name, bool isOn) {
        auto *box = new mirante::SwitchBox(text, dialog.form());
        box->setObjectName(name);
        box->setChecked(isOn);
        dialog.form()->addRow(box);
        return box;
    };
    const SessionView::TimelineOptions timeline = timelineOptions(m_settings);
    auto *shown = addSwitch(tr("Show the timeline"), u"showsTimeline"_s, timeline.isShown);
    auto *beside = addSwitch(tr("Timeline at the right when there is room"), u"timelineBeside"_s,
                             timeline.mayBeBeside);
    beside->setToolTip(tr("When this is off, the timeline is always under the other sections."));
    beside->setEnabled(timeline.isShown);
    connect(shown, &QCheckBox::toggled, beside, &QWidget::setEnabled);
    if (dialog.exec() != QDialog::Accepted)
        return;
    QJsonObject settings = m_settings;
    // Unchanged, a list that is gone stays chosen, for when Undo brings it back.
    if (choice->currentIndex() != before) {
        if (const QString id = choice->currentData().toString(); !id.isEmpty())
            settings.insert(kListKey, id);
        else
            settings.remove(kListKey);
    }
    const auto setSwitch = [&settings](QLatin1StringView key, bool isOn) {
        if (isOn)
            settings.remove(key);
        else
            settings.insert(key, false);
    };
    setSwitch(kTimelineKey, shown->isChecked());
    setSwitch(kTimelineBesideKey, beside->isChecked());
    if (settings != m_settings) {
        setSettings(settings);
        emit settingsChanged();
    }
    changeLook(dialog.look());
}

} // namespace highraven
