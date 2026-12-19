#include "ui/sessions/SessionDetails.h"

#include "ui/WindowMenu.h"
#include "ui/data/ActivityModel.h"
#include "ui/data/Texts.h"
#include "ui/rows/ActivityDelegate.h"
#include "ui/rows/PartsWidget.h"
#include "ui/rows/RowListView.h"
#include "ui/rows/SessionParts.h"
#include "ui/sessions/SessionCommands.h"
#include "ui/style/Icons.h"
#include "ui/style/MessageView.h"
#include "ui/style/NoteBar.h"

#include <QAction>
#include <QFormLayout>
#include <QGridLayout>
#include <QLabel>
#include <QMenu>
#include <QResizeEvent>
#include <QScrollArea>
#include <QSplitter>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kSideBySide = 760; // the timeline goes beside the rest from here on
constexpr int kMostDays = 14;

QLabel *textLabel(QWidget *parent, const QString &name = {})
{
    auto *label = new QLabel(parent);
    label->setObjectName(name);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    // A long word does not widen the window.
    label->setMinimumWidth(1);
    return label;
}

QToolButton *button(QWidget *parent, const QString &name)
{
    auto *button = new QToolButton(parent);
    button->setObjectName(name);
    button->setAutoRaise(true);
    button->setFocusPolicy(Qt::TabFocus);
    return button;
}

void clear(QLayout *layout)
{
    while (layout->count() > 0) { // a form layout warns when asked for an item it has not
        QLayoutItem *item = layout->takeAt(0);
        delete item->widget();
        delete item;
    }
}

} // namespace

void SessionDetails::Section::setVisible(bool isVisible) const
{
    heading->setVisible(isVisible);
    body->setVisible(isVisible);
}

SessionDetails::SessionDetails(CollectorData &collector, const QString &session,
                               const QList<QAction *> &appActions, QWidget *parent)
    : QMainWindow(parent), m_data(collector), m_session(session)
{
    setObjectName(u"sessionDetails"_s);
    setWindowTitle(tr("Session"));
    resize(940, 640);
    makeMenus(appActions);

    auto *central = new QWidget(this);
    auto *column = new QVBoxLayout(central);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    m_note = new NoteBar(12, central);
    column->addWidget(m_note);
    m_pages = new QStackedWidget(central);
    column->addWidget(m_pages, 1);
    setCentralWidget(central);

    m_splitter = new QSplitter(Qt::Horizontal, m_pages);
    m_splitter->setChildrenCollapsible(false);
    m_splitter->addWidget(makeInfo());
    m_splitter->addWidget(makeTimeline());
    m_splitter->setSizes({430, 510});
    m_pages->addWidget(m_splitter);

    connect(&collector, &CollectorData::reloaded, this, &SessionDetails::refresh);
    connect(&collector, &CollectorData::sessionsChanged, this, [this](const QSet<QString> &ids) {
        if (ids.contains(m_session))
            refresh();
    });
    connect(&collector, &CollectorData::stateChanged, this, [this] {
        if (m_known)
            showNote();
        else
            refresh();
    });
    connect(&collector, &CollectorData::categoriesChanged, this, [this] {
        if (m_known)
            show(m_known);
    });
    connect(&collector, &CollectorData::clockTicked, this, [this] {
        if (m_known)
            show(m_known);
    });
    refresh();
}

SessionDetails::~SessionDetails()
{
    CollectorClient::cancel(m_reply);
}

void SessionDetails::makeMenus(const QList<QAction *> &appActions)
{
    auto *close = new QAction(tr("Close"), this);
    close->setShortcuts({QKeySequence(QKeySequence::Close), QKeySequence(Qt::Key_Escape)});
    connect(close, &QAction::triggered, this, &QWidget::close);
    addAction(close);
    addMacMenus(this, close, appActions);
}

SessionDetails::Section SessionDetails::addSection(QVBoxLayout *column, const QString &heading,
                                                   QWidget *body)
{
    auto *label = new QLabel(heading, body->parentWidget());
    QFont font = label->font();
    font.setWeight(QFont::DemiBold);
    label->setFont(font);
    column->addSpacing(8);
    column->addWidget(label);
    column->addWidget(body);
    return {label, body};
}

QWidget *SessionDetails::makeInfo()
{
    auto *info = new QWidget;
    auto *column = new QVBoxLayout(info);
    column->setContentsMargins(16, 14, 16, 14);
    column->setSpacing(6);

    m_title = textLabel(info, u"sessionTitle"_s);
    QFont font = m_title->font();
    font.setPointSizeF(font.pointSizeF() * 1.35);
    font.setWeight(QFont::DemiBold);
    m_title->setFont(font);
    column->addWidget(m_title);
    m_tags = new PartsWidget(info);
    column->addWidget(m_tags);

    auto *commands = new QHBoxLayout;
    commands->setSpacing(4);
    m_openButton = button(info, u"openButton"_s);
    m_openMenu = new QMenu(m_openButton);
    connect(m_openButton, &QToolButton::clicked, this, [this] {
        if (!m_known)
            return;
        const OpenPlan plan = SessionCommands::openPlan(m_data, m_known->session);
        if (!plan.isEmpty())
            SessionCommands::openLink(m_data, plan.link);
    });
    QAction *page = m_openMenu->addAction(SessionCommands::openPageText(), this, [this] {
        if (m_known)
            SessionCommands::openLink(m_data, m_known->session.open.web);
    });
    page->setObjectName(u"openPage"_s);
    commands->addWidget(m_openButton);
    m_categoryButton = button(info, u"categoryButton"_s);
    m_categoryButton->setText(tr("Category"));
    m_categoryButton->setPopupMode(QToolButton::InstantPopup);
    auto *menu = new QMenu(m_categoryButton);
    m_categoryButton->setMenu(menu);
    connect(menu, &QMenu::aboutToShow, this, [this, menu] {
        menu->clear();
        if (!m_known)
            return;
        SessionCommands::addCategory(menu, m_data, {m_known});
        SessionCommands::addProjectCategory(menu, m_data, m_known->session.project);
        menu->addSeparator();
        SessionCommands::addManageCategories(menu, m_data);
    });
    commands->addWidget(m_categoryButton);
    m_archiveButton = button(info, u"archiveButton"_s);
    connect(m_archiveButton, &QToolButton::clicked, this, [this] {
        if (m_known)
            m_data.setArchived(m_session, !m_known->session.archived);
    });
    commands->addWidget(m_archiveButton);
    commands->addStretch(1);
    column->addLayout(commands);

    m_question = textLabel(info, u"question"_s);
    m_questionSection = addSection(column, tr("Waits for an answer"), m_question);
    m_summary = textLabel(info, u"summary"_s);
    m_summarySection = addSection(column, tr("Summary"), m_summary);
    m_repos = new PartsWidget(info);
    m_repos->setObjectName(u"repositories"_s);
    m_reposSection = addSection(column, tr("Repositories"), m_repos);

    auto *times = new QWidget(info);
    auto *timesColumn = new QVBoxLayout(times);
    timesColumn->setContentsMargins(0, 0, 0, 0);
    m_times = textLabel(times, u"times"_s);
    timesColumn->addWidget(m_times);
    m_days = new QGridLayout;
    m_days->setHorizontalSpacing(16);
    m_days->setVerticalSpacing(2);
    m_days->setColumnStretch(4, 1);
    timesColumn->addLayout(m_days);
    m_timesSection = addSection(column, tr("Working time"), times);
    m_tokens = textLabel(info, u"tokens"_s);
    m_tokensSection = addSection(column, tr("Tokens"), m_tokens);

    auto *facts = new QWidget(info);
    m_facts = new QFormLayout(facts);
    m_facts->setContentsMargins(0, 0, 0, 0);
    m_facts->setVerticalSpacing(3);
    m_facts->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    addSection(column, tr("About"), facts);
    column->addStretch(1);

    auto *scroll = new QScrollArea;
    scroll->setObjectName(u"sessionInfo"_s);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(info);
    return scroll;
}

QWidget *SessionDetails::makeTimeline()
{
    auto *side = new QWidget;
    auto *column = new QVBoxLayout(side);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    m_timeline = new ActivityModel(m_data, m_session, this);
    auto *view = new RowListView(
        m_timeline, new ActivityDelegate(*m_timeline, ActivityDelegate::Names::Hidden, this), side);
    view->setObjectName(u"timeline"_s);
    view->setAccessibleName(tr("Timeline"));
    column->addWidget(view, 1);
    m_timelineNote = new QLabel(side);
    m_timelineNote->setObjectName(u"timelineNote"_s);
    m_timelineNote->setTextFormat(Qt::PlainText);
    m_timelineNote->setWordWrap(true);
    m_timelineNote->setContentsMargins(10, 4, 10, 4);
    m_timelineNote->setForegroundRole(QPalette::PlaceholderText);
    m_timelineNote->hide();
    column->addWidget(m_timelineNote);
    connect(m_timeline, &ActivityModel::changed, this, [this] {
        showTimes();
        showTimelineEnd();
    });
    return side;
}

void SessionDetails::refresh()
{
    if (const SessionPointer known = m_data.find(m_session)) {
        CollectorClient::cancel(std::exchange(m_reply, nullptr));
        show(known);
        return;
    }
    if (!m_data.isLoaded())
        m_known = nullptr; // another collector, or none yet
    if (m_data.isLive()) {
        ask();
        return;
    }
    if (m_known) {
        showNote();
        return;
    }
    const auto state = m_data.client().state();
    if (state == CollectorClient::State::Connecting || state == CollectorClient::State::Connected)
        showMessage(tr("Loading..."), {});
    else if (state == CollectorClient::State::Paused)
        showMessage(tr("Paused"), tr("The session is loaded when you resume in the main window."));
    else if (state == CollectorClient::State::NoCollector)
        showMessage(tr("No collector"), m_data.client().problem());
    else
        showMessage(tr("%1 does not answer").arg(m_data.collectorName()),
                    m_data.client().problem());
}

// The copy has no archived sessions, unless a panel shows them, so one that is not in it may still
// be there.
void SessionDetails::ask()
{
    if (m_reply) {
        m_asksAgain = true;
        return;
    }
    m_asksAgain = false;
    m_reply = m_data.client().get(
        u"/sessions/%1"_s.arg(m_session), {}, this, [this](const CollectorClient::Answer &answer) {
            m_reply = nullptr;
            if (answer.ok()) {
                show(std::make_shared<const KnownSession>(
                    KnownSession{Session::fromJson(answer.json), currentTime()}));
            } else if (answer.isNotFound()) {
                m_known = nullptr;
                showMessage(tr("%1 does not know this session").arg(m_data.collectorName()),
                            tr("It may belong to another collector: choose that one in the main "
                               "window."));
            } else if (!m_known) {
                showMessage(tr("The session could not be loaded"), answer.error);
            }
            if (m_asksAgain)
                refresh();
        });
}

void SessionDetails::showMessage(const QString &title, const QString &text)
{
    delete m_message;
    auto *view = new MessageView(icons::icon(icons::Icon::Sessions), title, text);
    view->setObjectName(u"noSession"_s);
    m_message = view;
    m_pages->addWidget(view);
    m_pages->setCurrentWidget(view);
    setWindowTitle(tr("Session"));
    showNote();
}

void SessionDetails::showNote()
{
    const bool isOld = m_known && !m_data.isLive();
    if (isOld)
        m_note->setText(texts::notLive(m_data, currentTime()));
    m_note->setVisible(isOld);
    m_categoryButton->setEnabled(m_data.isLive());
    m_archiveButton->setEnabled(m_data.isLive());
}

void SessionDetails::show(const SessionPointer &known)
{
    m_known = known;
    const Session &session = known->session;
    const Time now = m_data.asOf();
    m_pages->setCurrentWidget(m_splitter);
    const QString title = session.title.isEmpty() ? tr("(no title)") : session.title;
    setWindowTitle(title);
    m_title->setText(title);
    m_archiveButton->setText(session.archived ? tr("Bring Back") : tr("Archive"));

    m_tags->setArrange([known, now](int width, const RowStyle &style) {
        const Session &of = known->session;
        RowDrawing drawing;
        drawing.height = style.lineHeight();
        RowLine line(drawing, style, 0, width, 0, drawing.height);
        SessionParts::addState(line, of, now);
        SessionParts::addAgent(line, of);
        for (const SessionParts::Tag &tag : SessionParts::tagsOf(of))
            SessionParts::addTag(line, tag);
        if (of.category.id != 0)
            SessionParts::addTag(line, SessionParts::categoryTag(of.category));
        if (const QString waits = texts::background(of.subagents, of.waitPr, of.background);
            of.state == SessionState::Background)
            line.text(waits, Look::SmallDim);
        line.text(tr("since %1").arg(texts::moment(of.stateSince, now)), Look::SmallDim);
        return drawing;
    });

    const bool asks = session.state == SessionState::NeedsInput && session.needs;
    if (asks) {
        QString text = !session.needs->message.isEmpty() ? session.needs->message
                       : !session.needs->tool.isEmpty()
                           ? (session.mayNeedInput() ? tr("It may wait for a yes to use %1.")
                                                     : tr("It wants to use %1."))
                                 .arg(session.needs->tool)
                           : tr("It does not say for what.");
        // Only a guess has to be explained. The rest is in the tooltip of the state.
        if (session.mayNeedInput()) {
            const QString why = SessionParts::howKnown(session, now);
            text += u'\n' +
                    (why.isEmpty() ? tr("This is a guess.") : tr("This is a guess: %1.").arg(why));
        }
        m_question->setText(text);
        m_questionSection.heading->setText(session.mayNeedInput() ? tr("May wait for you")
                                                                  : tr("Waits for an answer"));
    }
    m_questionSection.setVisible(asks);

    m_summary->setText(session.summary);
    if (!session.summary.isEmpty()) {
        QStringList notes{tr("Summary"), texts::moment(session.summaryAt, now)};
        if (session.summarySource == SummarySource::Manual)
            notes << tr("on request");
        if (session.isSummaryOutdated())
            notes << tr("it was asked something else since");
        m_summarySection.heading->setText(notes.join(u" · "_s));
    }
    m_summarySection.setVisible(!session.summary.isEmpty());

    const int repos = SessionParts::repoLines(session, SessionParts::Repos::All);
    m_repos->setArrange([known, now, repos](int width, const RowStyle &style) {
        RowDrawing drawing;
        for (int i = 0; i < repos; ++i) {
            RowLine line(drawing, style, 0, width, drawing.height, style.lineHeight());
            SessionParts::addRepoLine(line, known->session, SessionParts::Repos::All, i, now);
            drawing.height += style.lineHeight();
        }
        return drawing;
    });
    m_reposSection.setVisible(repos > 0);

    const QString tokens = SessionParts::tokensToolTip(session);
    m_tokens->setText(tokens);
    m_tokensSection.setVisible(!tokens.isEmpty());
    showTimes();

    showOpen();

    clear(m_facts);
    const auto add = [this](const QString &name, const QString &value) {
        if (value.isEmpty())
            return;
        auto *label = textLabel(m_facts->parentWidget());
        label->setText(value);
        m_facts->addRow(name, label);
    };
    add(tr("Project:"), session.project);
    add(tr("Machine:"), session.machine);
    add(tr("Account:"), session.account);
    QString category = session.category.id == 0 ? texts::uncategorized() : session.category.name;
    if (session.category.source == SessionCategory::Source::Project)
        category = tr("%1 (the project's default)").arg(category);
    add(tr("Category:"), category);
    add(tr("Folder:"), session.cwd);
    add(tr("Agent:"), u"%1 %2"_s.arg(texts::agent(session.agent), session.agentVersion).trimmed());
    add(tr("Not reported:"), SessionParts::notReported(session).join(", "_L1));
    // Only a session that could have it.
    if (session.state != SessionState::Ended && !m_openButton->isVisibleTo(this))
        add(tr("Open in %1:").arg(texts::app(session.agent)), texts::howToOpen(session.agent));
    if (isSet(session.startedAt))
        add(tr("Started:"), texts::fullMoment(session.startedAt));
    if (isSet(session.lastEventAt))
        add(tr("Last activity:"), texts::fullMoment(session.lastEventAt));
    showNote();
}

void SessionDetails::showOpen()
{
    const Session &session = m_known->session;
    const OpenPlan plan = SessionCommands::openPlan(m_data, session);
    m_openButton->setText(SessionCommands::openText(m_data, session).replace(u'&', u"&&"_s));
    // Only with something in it, or the arrow would open an empty menu.
    m_openButton->setMenu(plan.page.isEmpty() ? nullptr : m_openMenu);
    m_openButton->setPopupMode(plan.page.isEmpty() ? QToolButton::DelayedPopup
                                                   : QToolButton::MenuButtonPopup);
    m_openButton->setVisible(!plan.isEmpty());
}

void SessionDetails::showTimes()
{
    if (!m_known)
        return;
    const WorkTimes times = timesAt(*m_known, m_data.asOf());
    m_timesSection.setVisible(!times.isEmpty() || !m_timeline->days().isEmpty());
    m_times->setText(tr("%1 working, %2 waiting on me, %3 idle")
                         .arg(texts::duration(times.worked), texts::duration(times.waiting),
                              texts::duration(times.idle)));
    clear(m_days);
    const QList<WorkDay> &days = m_timeline->days();
    if (days.size() < 2) // the total says the same
        return;
    const auto add = [this](int row, int at, const QString &text, bool isNumber) {
        auto *label = new QLabel(text, m_times->parentWidget());
        label->setTextFormat(Qt::PlainText);
        if (isNumber)
            label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        if (row == 0)
            label->setForegroundRole(QPalette::PlaceholderText);
        m_days->addWidget(label, row, at);
    };
    add(0, 0, tr("Day"), false);
    add(0, 1, tr("Working"), true);
    add(0, 2, tr("Waiting"), true);
    add(0, 3, tr("Idle"), true);
    const QDate today = texts::dayOf(currentTime());
    for (int i = 0; i < std::min<qsizetype>(kMostDays, days.size()); ++i) {
        const WorkDay &day = days.at(i);
        add(i + 1, 0, texts::day(QDate::fromString(day.day, Qt::ISODate), today), false);
        add(i + 1, 1, texts::duration(day.times.worked), true);
        add(i + 1, 2, texts::duration(day.times.waiting), true);
        add(i + 1, 3, texts::duration(day.times.idle), true);
    }
}

void SessionDetails::showTimelineEnd()
{
    const bool isCut = m_timeline->isStartCut() && m_timeline->isComplete();
    if (isCut) {
        m_timelineNote->setText(tr("The session is older than this: the log begins on %1.")
                                    .arg(texts::fullMoment(m_timeline->logStart())));
    }
    m_timelineNote->setVisible(isCut);
}

void SessionDetails::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    const Qt::Orientation wanted =
        event->size().width() >= kSideBySide ? Qt::Horizontal : Qt::Vertical;
    if (m_splitter->orientation() != wanted)
        m_splitter->setOrientation(wanted);
}

} // namespace highraven
