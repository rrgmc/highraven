#include "ui/sessions/SessionView.h"

#include "mirante/look/Card.h"
#include "mirante/look/MessageView.h"
#include "mirante/look/PlainText.h"
#include "protocol/NoticeText.h"
#include "ui/data/Subagents.h"
#include "ui/data/Texts.h"
#include "ui/data/TimelineModel.h"
#include "ui/rows/FieldPills.h"
#include "ui/rows/PartsWidget.h"
#include "ui/rows/RowListView.h"
#include "ui/rows/SessionParts.h"
#include "ui/rows/TimelineDelegate.h"
#include "ui/sessions/SessionCommands.h"
#include "ui/style/CommandButton.h"
#include "ui/style/Icons.h"
#include "ui/style/NoteBar.h"

#include <QAction>
#include <QClipboard>
#include <QFormLayout>
#include <QGridLayout>
#include <QGuiApplication>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSplitter>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kSideBySide = 760; // the timeline goes beside the rest from here on
constexpr int kMostDays = 14;
constexpr int kMargin = 16;
constexpr int kBarHeight = 6;
// Of the progress: there is more room than in a row.
constexpr int kProgressHeight = 10;
constexpr int kStepsUnderHeight = 8;
constexpr int kProgressGap = 6;

// What a session spends its time on, in the colors of its states: working, waiting, idle.
const std::array<QColor, 3> &timeColors()
{
    static const std::array<QColor, 3> colors{rowcolors::busy, rowcolors::attention,
                                              rowcolors::neutral};
    return colors;
}

// The top of the window, on the surface of a card, over its whole width.
class Header : public QWidget
{
public:
    using QWidget::QWidget;

protected:
    void paintEvent(QPaintEvent * /*event*/) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), mirante::Card::fillOf(palette()));
        painter.fillRect(0, height() - 1, width(), 1, mirante::Card::lineOf(palette()));
    }
};

// What a number or a fact is, quieter than that itself.
QLabel *caption(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setTextFormat(Qt::PlainText);
    label->setForegroundRole(QPalette::PlaceholderText);
    return label;
}

QLabel *number(QWidget *parent, const QString &name, qreal scale)
{
    auto *label = new QLabel(parent);
    label->setObjectName(name);
    label->setTextFormat(Qt::PlainText);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    QFont font = label->font();
    font.setPointSizeF(font.pointSizeF() * scale);
    font.setWeight(QFont::DemiBold);
    label->setFont(font);
    return label;
}

// Shows one part, such as a meter, over its whole width.
void showBar(PartsWidget *widget, const RowPart &part, int height = kBarHeight)
{
    widget->setArrange([part, height](int width, const RowStyle & /*style*/) {
        RowDrawing drawing;
        drawing.height = height + part.stepsGap + part.stepsHeight;
        drawing.parts.push_back(part);
        drawing.parts.back().rect = QRect(0, 0, width, drawing.height);
        return drawing;
    });
}

RowPart meterOf(int percent, bool isBusy, bool isOld)
{
    RowPart bar;
    bar.kind = RowPart::Kind::Meter;
    bar.share = percent / 100.0;
    bar.isBusy = isBusy && !isOld;
    bar.color = SessionParts::progressColor(percent, isOld);
    return bar;
}

// How a list of steps is to be drawn.
struct StepsLook {
    bool isBusy = false;    // a dot fades before the step in progress
    bool isWorking = false; // the step in progress goes on
    bool mayBeOver = false; // grayed, ticks and dots too
    Time now{};
};

RowDrawing arrangeSteps(const QList<Task> &tasks, const StepsLook &look, int width,
                        const RowStyle &style)
{
    const auto [isBusy, isWorking, mayBeOver, now] = look;
    constexpr int mark = 14;
    constexpr int dot = 8;
    RowDrawing drawing;
    for (const Task &task : tasks) {
        const int height = style.lineHeight() + 2;
        RowLine line(drawing, style, 0, width, drawing.height, height);
        drawing.height += height;
        const bool isCurrent = task.status == Task::Status::InProgress;
        const bool isDone = task.status == Task::Status::Completed;
        if (isDone) {
            if (RowPart *tick = line.shape(RowPart::Kind::Done, mark, mark))
                tick->color = mayBeOver ? rowcolors::neutral : rowcolors::good;
        } else if (task.status == Task::Status::Failed) {
            if (RowPart *cross = line.shape(RowPart::Kind::Failed, mark, mark))
                cross->color = mayBeOver ? rowcolors::neutral : rowcolors::bad;
        } else if (isCurrent && isBusy && !mayBeOver) {
            line.skip((mark - dot) / 2);
            line.busy(rowcolors::busy, dot);
            line.skip((mark - dot) / 2);
        } else {
            line.skip((mark - dot) / 2);
            if (RowPart *step = line.shape(RowPart::Kind::Dot, dot, dot)) {
                step->color =
                    isCurrent && isWorking && !mayBeOver ? rowcolors::busy : rowcolors::neutral;
                step->isGuess = !isCurrent;
            }
            line.skip((mark - dot) / 2);
        }
        const QString lasts = isCurrent && isWorking && isSet(task.startedAt)
                                  ? texts::age(task.startedAt, now)
                                  : QString();
        const int beside =
            lasts.isEmpty() ? 0 : line.textWidth(lasts, Look::SmallDim) + RowLine::kGap;
        const Look textLook = mayBeOver || isDone ? Look::Dim
                              : isCurrent         ? Look::Strong
                                                  : Look::Plain;
        if (RowPart *text = line.text(task.text, textLook, line.room() - beside))
            text->toolTip = task.text;
        if (RowPart *text = line.text(lasts, mayBeOver ? Look::SmallFaint : Look::SmallDim))
            text->toolTip = SessionView::tr("Began at %1").arg(texts::fullMoment(task.startedAt));
    }
    return drawing;
}

void showSteps(PartsWidget *widget, const QList<Task> &tasks, const QString &name,
               const StepsLook &look)
{
    widget->setArrange([tasks, look](int width, const RowStyle &style) {
        return arrangeSteps(tasks, look, width, style);
    });
    QStringList said;
    for (const Task &task : tasks) {
        said << (task.status == Task::Status::Completed    ? SessionView::tr("%1: done")
                 : task.status == Task::Status::Failed     ? SessionView::tr("%1: failed")
                 : task.status == Task::Status::InProgress ? SessionView::tr("%1: in progress")
                                                           : SessionView::tr("%1: to do"))
                    .arg(task.text);
    }
    widget->setAccessibleName(name);
    widget->setAccessibleDescription(said.join("; "_L1));
}

RowDrawing arrangeSubagents(const std::vector<SubagentLine> &lines, bool isBusy, int width,
                            const RowStyle &style)
{
    constexpr int step = 16;
    constexpr int deepest = 4; // so that there is still room for the text
    RowDrawing drawing;
    for (const SubagentLine &one : lines) {
        const int height = style.lineHeight() + 2;
        RowLine line(drawing, style, 0, width, drawing.height, height);
        drawing.height += height;
        line.skip(step * std::min(one.depth, deepest));
        if (one.asks)
            line.dot(rowcolors::attention);
        else if (!one.isOver() && isBusy)
            line.busy(rowcolors::busy);
        else
            line.dot(one.isOver() ? rowcolors::neutral : rowcolors::busy);
        const int beside =
            one.about.isEmpty() ? 0 : line.textWidth(one.about, Look::SmallDim) + RowLine::kGap;
        // Of a long type and a narrow window, half of the line is for the task.
        const int room = std::max(line.room() - beside, line.room() / 2);
        if (RowPart *text = line.text(one.name, one.isOver() ? Look::Dim : Look::Plain, room))
            text->toolTip = one.name;
        if (RowPart *text =
                line.text(one.about, one.isOver() ? Look::SmallFaint : Look::SmallDim)) {
            QStringList times{one.about};
            if (isSet(one.run.startedAt))
                times << SessionView::tr("Began at %1").arg(texts::fullMoment(one.run.startedAt));
            if (one.isOver())
                times << SessionView::tr("Ended at %1").arg(texts::fullMoment(one.run.endedAt));
            text->toolTip = times.join(u'\n');
        }
    }
    return drawing;
}

QVBoxLayout *inside(mirante::Card *card)
{
    auto *column = new QVBoxLayout(card);
    column->setContentsMargins(14, 12, 14, 12);
    column->setSpacing(8);
    return column;
}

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

void clear(QLayout *layout)
{
    while (layout->count() > 0) { // a form layout warns when asked for an item it has not
        QLayoutItem *item = layout->takeAt(0);
        delete item->widget();
        delete item;
    }
}

} // namespace

void SessionView::Section::setVisible(bool isVisible) const
{
    heading->setVisible(isVisible);
    body->setVisible(isVisible);
}

SessionView::SessionView(CollectorData &collector, const QString &session, QWidget *parent)
    : QWidget(parent), m_data(collector), m_session(session), m_windowTitle(tr("Session"))
{
    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    m_note = new NoteBar(12, this);
    column->addWidget(m_note);
    m_terminalNote = new NoteBar(12, this);
    m_terminalNote->setObjectName(u"terminalNote"_s);
    column->addWidget(m_terminalNote);
    m_pages = new QStackedWidget(this);
    column->addWidget(m_pages, 1);

    m_content = new QWidget(m_pages);
    auto *content = new QVBoxLayout(m_content);
    content->setContentsMargins(0, 0, 0, 0);
    content->setSpacing(0);
    content->addWidget(makeHeader());
    m_splitter = new QSplitter(Qt::Horizontal, m_content);
    m_splitter->setChildrenCollapsible(false);
    m_splitter->addWidget(makeInfo());
    m_timelineSide = makeTimeline();
    m_timelineSide->installEventFilter(this);
    m_splitter->addWidget(m_timelineSide);
    m_splitter->setSizes({510, 470});
    content->addWidget(m_splitter, 1);
    m_pages->addWidget(m_content);

    connect(&collector, &CollectorData::reloaded, this, &SessionView::refresh);
    connect(&collector, &CollectorData::linkTemplatesChanged, this, [this] {
        if (m_known)
            showOpen();
    });
    connect(&collector, &CollectorData::sessionsChanged, this, [this](const QSet<QString> &ids) {
        if (ids.contains(m_session))
            refresh();
    });
    connect(&collector, &CollectorData::stateChanged, this, [this] {
        if (m_known)
            show(m_known); // with what stands still without a collector
        else
            refresh();
    });
    const auto showAgain = [this] {
        if (m_known)
            show(m_known);
    };
    connect(&collector, &CollectorData::categoriesChanged, this, showAgain);
    connect(&collector, &CollectorData::looksChanged, this, showAgain);
    connect(&collector, &CollectorData::attentionChanged, this, showAgain);
    connect(&collector, &CollectorData::terminalAnswered, this,
            [this](const QString &about, const QString &message) {
                if (about != m_session)
                    return;
                m_terminalNote->setText(message);
                m_terminalNote->show();
            });
    connect(&collector, &CollectorData::clockTicked, this, showAgain);
    refresh();
}

SessionView::~SessionView()
{
    CollectorClient::cancel(m_reply);
}

bool SessionView::isBusy() const
{
    return m_known && m_data.isLive() && SessionParts::isBusy(m_known->session);
}

void SessionView::setTitle(const QString &title)
{
    if (title == m_windowTitle)
        return;
    m_windowTitle = title;
    emit titleChanged(title);
}

SessionView::Section SessionView::addSection(QVBoxLayout *column, const QString &heading,
                                             mirante::Card *card)
{
    auto *label = mirante::Card::makeHeading(heading, card->parentWidget());
    // The space above is the label's own, so that it goes when the section is hidden.
    label->setContentsMargins(0, 10, 0, 0);
    column->addWidget(label);
    column->addWidget(card);
    return {label, card};
}

// What it is and how it goes, and beside that what can be done with it.
QWidget *SessionView::makeHeader()
{
    auto *header = new Header;
    m_header = new QBoxLayout(QBoxLayout::LeftToRight, header);
    m_header->setContentsMargins(kMargin, 14, kMargin, 14);
    m_header->setSpacing(12);

    auto *column = new QVBoxLayout;
    column->setSpacing(6);
    m_title = textLabel(header, u"sessionTitle"_s);
    QFont font = m_title->font();
    font.setPointSizeF(font.pointSizeF() * 1.5);
    font.setWeight(QFont::DemiBold);
    m_title->setFont(font);
    m_title->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_title, &QWidget::customContextMenuRequested, this, [this](const QPoint &position) {
        if (!m_known)
            return;
        auto *menu = new QMenu(this); // not exec(), as below
        menu->setAttribute(Qt::WA_DeleteOnClose);
        // In place of the label's own menu, which has the same.
        menu->addAction(tr("Copy"), m_title, [this] {
            QGuiApplication::clipboard()->setText(
                m_title->hasSelectedText() ? m_title->selectedText() : m_title->text());
        });
        menu->addSeparator();
        SessionCommands::addTitle(menu, m_data, {m_known});
        menu->popup(m_title->mapToGlobal(position));
    });
    column->addWidget(m_title);
    m_tags = new PartsWidget(header);
    m_tags->setObjectName(u"sessionTags"_s);
    column->addWidget(m_tags);
    m_attention = new PartsWidget(header);
    m_attention->setObjectName(u"sessionAttention"_s);
    column->addWidget(m_attention);
    m_fields = new PartsWidget(header);
    m_fields->setObjectName(u"sessionFields"_s);
    m_fields->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_fields, &QWidget::customContextMenuRequested, this, [this](const QPoint &position) {
        if (!m_known)
            return;
        // Not exec(): the view can go while the menu is open, when its session leaves the list.
        auto *menu = new QMenu(this);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        SessionCommands::addProjectPages(menu, m_data, m_known->session);
        SessionCommands::addLooks(menu, m_data, FieldPills::fieldsOf(m_known->session));
        if (menu->isEmpty())
            delete menu;
        else
            menu->popup(m_fields->mapToGlobal(position));
    });
    column->addWidget(m_fields);
    m_header->addLayout(column, 1);

    auto *commands = new QHBoxLayout;
    commands->setSpacing(8);
    m_openButton = new CommandButton(CommandButton::Kind::Primary, header);
    m_openButton->setObjectName(u"openButton"_s);
    m_openMenu = new QMenu(m_openButton);
    connect(m_openButton, &QToolButton::clicked, this, [this] {
        if (!m_known)
            return;
        const OpenPlan plan = SessionCommands::openPlan(m_data, m_known->session);
        if (plan.hasLink())
            SessionCommands::openLink(m_data, m_session, plan.link);
    });
    m_openDefault = m_openMenu->addAction(QString(), this, [this] {
        if (!m_known)
            return;
        const OpenPlan plan = SessionCommands::openPlan(m_data, m_known->session);
        if (!plan.defaultLink.isEmpty())
            SessionCommands::openLink(m_data, m_session, plan.defaultLink);
    });
    m_openDefault->setObjectName(u"openDefault"_s);
    m_openHere = m_openMenu->addAction(SessionCommands::openHereText(), this, [this] {
        if (m_known)
            emit m_data.pageWanted(m_known->session);
    });
    m_openHere->setObjectName(u"openHere"_s);
    m_openPage = m_openMenu->addAction(SessionCommands::openPageText(), this, [this] {
        if (m_known)
            SessionCommands::openLink(m_data, m_session, m_known->session.open.web);
    });
    m_openPage->setObjectName(u"openPage"_s);
    commands->addWidget(m_openButton);
    m_terminalButton = new CommandButton(CommandButton::Kind::Plain, header);
    m_terminalButton->setObjectName(u"terminalButton"_s);
    m_terminalButton->setText(SessionCommands::terminalText());
    connect(m_terminalButton, &QToolButton::clicked, this, [this] {
        m_terminalNote->hide();
        emit m_data.terminalWanted(m_session);
    });
    commands->addWidget(m_terminalButton);
    m_categoryButton = new CommandButton(CommandButton::Kind::Plain, header);
    m_categoryButton->setObjectName(u"categoryButton"_s);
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
    });
    commands->addWidget(m_categoryButton);
    m_attentionButton = new CommandButton(CommandButton::Kind::Plain, header);
    m_attentionButton->setObjectName(u"attentionButton"_s);
    m_attentionButton->setText(SessionCommands::attentionText());
    m_attentionButton->setPopupMode(QToolButton::InstantPopup);
    auto *attention = new QMenu(m_attentionButton);
    m_attentionButton->setMenu(attention);
    connect(attention, &QMenu::aboutToShow, this, [this, attention] {
        attention->clear();
        if (!m_known)
            return;
        SessionCommands::addLevels(attention, m_data, {m_known});
        attention->addSeparator();
        SessionCommands::addSwitches(attention, m_data, {m_known});
    });
    commands->addWidget(m_attentionButton);
    m_asideButton = new CommandButton(CommandButton::Kind::Plain, header);
    m_asideButton->setObjectName(u"asideButton"_s);
    connect(m_asideButton, &QToolButton::clicked, this, [this] {
        if (!m_known)
            return;
        const Session &session = m_known->session;
        m_data.setAside(m_session, session.isSetAside() ? QString() : session.wait);
    });
    commands->addWidget(m_asideButton);
    m_archiveButton = new CommandButton(CommandButton::Kind::Plain, header);
    m_archiveButton->setObjectName(u"archiveButton"_s);
    m_archiveButton->setText(SessionCommands::unhideText());
    m_archiveButton->setToolTip(SessionCommands::hideToolTip(false));
    connect(m_archiveButton, &QToolButton::clicked, this, [this] {
        if (m_known)
            m_data.setArchived(m_session, false);
    });
    commands->addWidget(m_archiveButton);
    commands->addStretch(1);
    auto *atTop = new QVBoxLayout;
    atTop->addLayout(commands);
    atTop->addStretch(1);
    m_header->addLayout(atTop);
    return header;
}

QWidget *SessionView::makeInfo()
{
    auto *info = new QWidget;
    auto *column = new QVBoxLayout(info);
    column->setContentsMargins(kMargin, 4, kMargin / 2, kMargin);
    column->setSpacing(6);

    auto *question = new mirante::Card(info);
    question->setTint(rowcolors::attention);
    m_question = textLabel(question, u"question"_s);
    inside(question)->addWidget(m_question);
    m_questionSection = addSection(column, tr("Waits for an answer"), question);

    auto *progress = new mirante::Card(info);
    // What I look for first, so they are large.
    m_progressPercent = number(progress, u"progressPercent"_s, 1.35);
    m_progressLeft = number(progress, u"progressLeft"_s, 1.35);
    m_progressBar = new PartsWidget(progress);
    m_progressBar->setObjectName(u"progressBar"_s);
    m_progressSaid = textLabel(progress, u"progress"_s);
    m_progressSteps = new PartsWidget(progress);
    m_progressSteps->setObjectName(u"progressSteps"_s);
    m_progressNote = caption({}, progress);
    m_progressNote->setObjectName(u"progressNote"_s);
    m_progressNote->setWordWrap(true);
    QVBoxLayout *progressColumn = inside(progress);
    auto *progressNumbers = new QHBoxLayout;
    progressNumbers->setSpacing(16);
    progressNumbers->addWidget(m_progressPercent);
    progressNumbers->addWidget(m_progressLeft);
    progressNumbers->addStretch(1);
    progressColumn->addLayout(progressNumbers);
    progressColumn->addWidget(m_progressBar);
    progressColumn->addWidget(m_progressSaid);
    progressColumn->addWidget(m_progressSteps);
    progressColumn->addWidget(m_progressNote);
    m_progressSection = addSection(column, tr("Progress"), progress);

    auto *tasks = new mirante::Card(info);
    m_tasks = new PartsWidget(tasks);
    m_tasks->setObjectName(u"tasks"_s);
    m_tasksBar = new PartsWidget(tasks);
    m_tasksBar->setObjectName(u"tasksBar"_s);
    QVBoxLayout *tasksColumn = inside(tasks);
    tasksColumn->addWidget(m_tasksBar);
    tasksColumn->addWidget(m_tasks);
    m_tasksNote = caption({}, tasks);
    m_tasksNote->setObjectName(u"tasksNote"_s);
    m_tasksNote->setWordWrap(true);
    tasksColumn->addWidget(m_tasksNote);
    m_tasksSection = addSection(column, tr("Tasks"), tasks);

    auto *subagents = new mirante::Card(info);
    m_subagents = new PartsWidget(subagents);
    m_subagents->setObjectName(u"subagents"_s);
    QVBoxLayout *subagentsColumn = inside(subagents);
    subagentsColumn->addWidget(m_subagents);
    m_subagentsNote = caption({}, subagents);
    m_subagentsNote->setObjectName(u"subagentsNote"_s);
    m_subagentsNote->setWordWrap(true);
    subagentsColumn->addWidget(m_subagentsNote);
    m_subagentsSection = addSection(column, tr("Subagents"), subagents);

    auto *summary = new mirante::Card(info);
    m_summary = textLabel(summary, u"summary"_s);
    QVBoxLayout *summaryColumn = inside(summary);
    summaryColumn->addWidget(m_summary);
    m_summaryNote = caption({}, summary);
    m_summaryNote->setObjectName(u"summaryNote"_s);
    m_summaryNote->setWordWrap(true);
    summaryColumn->addWidget(m_summaryNote);
    m_summarySection = addSection(column, tr("Summary"), summary);

    auto *repos = new mirante::Card(info);
    m_repos = new PartsWidget(repos);
    m_repos->setObjectName(u"repositories"_s);
    QVBoxLayout *reposColumn = inside(repos);
    reposColumn->addWidget(m_repos);
    m_olderPulls = new CommandButton(CommandButton::Kind::Plain, repos);
    m_olderPulls->setObjectName(u"olderPulls"_s);
    connect(m_olderPulls, &QToolButton::clicked, this, [this] {
        m_showsOlderPulls = !m_showsOlderPulls;
        showRepos();
    });
    reposColumn->addWidget(m_olderPulls, 0, Qt::AlignLeft);
    m_reposSection = addSection(column, tr("Repositories"), repos);

    auto *times = new mirante::Card(info);
    QVBoxLayout *timesColumn = inside(times);
    auto *numbers = new QGridLayout;
    numbers->setHorizontalSpacing(16);
    numbers->setVerticalSpacing(0);
    const auto addTime = [&](const QString &text, const QString &name) {
        const int at = int(m_times.size());
        QLabel *time = number(times, name, 1.35);
        numbers->addWidget(time, 0, at);
        auto *what = new PartsWidget(times);
        what->setArrange(
            [text, color = timeColors()[size_t(at)]](int width, const RowStyle &style) {
                RowDrawing drawing;
                drawing.height = style.smallLineHeight();
                RowLine line(drawing, style, 0, width, 0, drawing.height);
                line.dot(color);
                line.text(text, Look::SmallDim);
                return drawing;
            });
        time->setAccessibleDescription(text);
        numbers->addWidget(what, 1, at);
        numbers->setColumnStretch(at, 1);
        m_times.append(time);
    };
    addTime(tr("Working"), u"timeWorking"_s);
    addTime(tr("Waiting for you"), u"timeWaiting"_s);
    addTime(tr("Idle"), u"timeIdle"_s);
    timesColumn->addLayout(numbers);
    m_timesBar = new PartsWidget(times);
    timesColumn->addWidget(m_timesBar);
    m_daysLine = new mirante::Hairline(times);
    timesColumn->addWidget(m_daysLine);
    m_days = new QGridLayout;
    m_days->setHorizontalSpacing(20);
    m_days->setVerticalSpacing(4);
    m_days->setColumnStretch(0, 1);
    timesColumn->addLayout(m_days);
    m_timesSection = addSection(column, tr("Working time"), times);

    auto *tokens = new mirante::Card(info);
    QVBoxLayout *tokensColumn = inside(tokens);
    auto *context = new QHBoxLayout;
    m_context = number(tokens, u"context"_s, 1);
    context->addWidget(m_context, 1);
    m_contextShare = caption({}, tokens);
    m_contextShare->setObjectName(u"contextShare"_s);
    context->addWidget(m_contextShare);
    tokensColumn->addLayout(context);
    m_contextBar = new PartsWidget(tokens);
    tokensColumn->addWidget(m_contextBar);
    m_tokensNote = textLabel(tokens, u"tokensNote"_s);
    m_tokensNote->setForegroundRole(QPalette::PlaceholderText);
    tokensColumn->addWidget(m_tokensNote);
    m_totals = new QWidget(tokens);
    auto *totals = new QGridLayout(m_totals);
    totals->setContentsMargins(0, 2, 0, 0);
    totals->setHorizontalSpacing(12);
    totals->setVerticalSpacing(2);
    for (const QString &name : {tr("Input"), tr("Cache writes"), tr("Cache reads"), tr("Output")}) {
        const int at = int(m_tokenTotals.size());
        totals->addWidget(caption(name, m_totals), 0, at);
        QLabel *total = number(m_totals, {}, 1);
        total->setAccessibleDescription(name);
        totals->addWidget(total, 1, at);
        totals->setColumnStretch(at, 1);
        m_tokenTotals.append(total);
    }
    m_totals->setToolTip(tr("Used so far, subagents included"));
    tokensColumn->addWidget(m_totals);
    m_cacheNote = caption({}, tokens);
    m_cacheNote->setObjectName(u"cacheNote"_s);
    m_cacheNote->setWordWrap(true);
    tokensColumn->addWidget(m_cacheNote);
    m_tokensSection = addSection(column, tr("Tokens"), tokens);

    auto *facts = new mirante::Card(info);
    m_facts = new QFormLayout(facts);
    m_facts->setContentsMargins(14, 12, 14, 12);
    m_facts->setHorizontalSpacing(20);
    m_facts->setVerticalSpacing(8);
    m_facts->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    m_facts->setLabelAlignment(Qt::AlignLeft | Qt::AlignTop);
    addSection(column, tr("About"), facts);
    column->addStretch(1);

    auto *scroll = new QScrollArea;
    scroll->setObjectName(u"sessionInfo"_s);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(info);
    m_info = scroll;
    m_infoColumn = column;
    return scroll;
}

QWidget *SessionView::makeTimeline()
{
    auto *side = new QWidget;
    auto *column = new QVBoxLayout(side);
    column->setContentsMargins(kMargin / 2, 4, kMargin, kMargin);
    column->setSpacing(6);
    auto *card = new mirante::Card(side);
    addSection(column, tr("Timeline"), card);
    column->setStretchFactor(card, 1);
    auto *inCard = new QVBoxLayout(card);
    inCard->setContentsMargins(1, 8, 1, 8); // inside of its round corners
    inCard->setSpacing(0);
    m_timeline = new TimelineModel(m_data, m_session, this);
    auto *view = new RowListView(m_timeline, new TimelineDelegate(*m_timeline, this), card);
    view->setObjectName(u"timeline"_s);
    view->setAccessibleName(tr("Timeline"));
    inCard->addWidget(view, 1);
    m_timelineView = view;
    connect(m_info->verticalScrollBar(), &QScrollBar::valueChanged, this,
            &SessionView::loadTimelineNearEnd);
    connect(m_info->verticalScrollBar(), &QScrollBar::rangeChanged, this,
            &SessionView::loadTimelineNearEnd);
    m_timelineNote = new QLabel(card);
    m_timelineNote->setObjectName(u"timelineNote"_s);
    m_timelineNote->setTextFormat(Qt::PlainText);
    m_timelineNote->setWordWrap(true);
    m_timelineNote->setContentsMargins(14, 4, 14, 4);
    m_timelineNote->setForegroundRole(QPalette::PlaceholderText);
    m_timelineNote->hide();
    inCard->addWidget(m_timelineNote);
    connect(m_timeline, &TimelineModel::changed, this, [this] {
        showTimes();
        showTimelineEnd();
    });
    return side;
}

void SessionView::refresh()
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
void SessionView::ask()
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
                               "window. Or it was old, and was deleted."));
                // Later, as whoever hears it may let go of this.
                QMetaObject::invokeMethod(this, &SessionView::isGone, Qt::QueuedConnection);
            } else if (!m_known) {
                showMessage(tr("The session could not be loaded"), answer.error);
            }
            if (m_asksAgain)
                refresh();
        });
}

void SessionView::showMessage(const QString &title, const QString &text)
{
    delete m_message;
    auto *view = new mirante::MessageView(icons::icon(icons::Icon::Sessions), title, text);
    view->setObjectName(u"noSession"_s);
    m_message = view;
    m_pages->addWidget(view);
    m_pages->setCurrentWidget(view);
    setTitle(tr("Session"));
    showNote();
}

void SessionView::showNote()
{
    const bool isOld = m_known && !m_data.isLive();
    if (isOld)
        m_note->setText(texts::notLive(m_data, currentTime()));
    m_note->setVisible(isOld);
    m_categoryButton->setEnabled(m_data.isLive());
    m_attentionButton->setEnabled(m_data.isLive());
    m_asideButton->setEnabled(m_data.isLive());
    m_archiveButton->setEnabled(m_data.isLive());
}

void SessionView::show(const SessionPointer &known)
{
    m_known = known;
    const Session &session = known->session;
    const Time now = m_data.asOf();
    m_pages->setCurrentWidget(m_content);
    const QString title = session.title.isEmpty() ? tr("(no title)") : session.title;
    setTitle(title);
    m_title->setText(title);
    // To hide what I am looking at would be confusing: only the lists have that.
    m_archiveButton->setVisible(session.archived);
    const bool isSetAside = session.isSetAside();
    m_asideButton->setVisible(isSetAside || SessionCommands::canSetAside(session));
    m_asideButton->setText(isSetAside ? SessionCommands::takeBackText()
                                      : SessionCommands::asideText());
    m_asideButton->setToolTip(SessionCommands::asideToolTip(isSetAside));

    m_tags->setArrange([known, now, isBusy = isBusy()](int width, const RowStyle &style) {
        const Session &of = known->session;
        RowDrawing drawing;
        drawing.height = style.lineHeight();
        RowLine line(drawing, style, 0, width, 0, drawing.height);
        SessionParts::addStatus(line, of, now, SessionParts::AgentState::Badge, {}, isBusy);
        line.text(tr("since %1").arg(texts::moment(of.stateSince, now)), Look::SmallDim);
        if (of.work && of.work->isLeft)
            line.text(SessionParts::troubleText(*of.work), Look::Small);
        if (const QString waits = texts::background(of.subagents, of.waitPr, of.background);
            of.state == SessionState::Background)
            line.text(waits, Look::SmallDim);
        for (const SessionParts::Tag &tag : SessionParts::tagsOf(of))
            SessionParts::addTag(line, tag);
        // One that is ready to merge is said in words before.
        if (const auto work = SessionParts::workTag(of);
            work && workBadge(of) != WorkStatus::Kind::ReadyToMerge)
            SessionParts::addTag(line, *work);
        if (of.category.id != 0)
            SessionParts::addTag(line, SessionParts::categoryTag(of.category));
        // At the end, as it goes once the session counts as seen, which is soon.
        if (of.isUnseen()) {
            const QString news = texts::unseen(of.unseenSince, now);
            if (RowPart *text = line.text(news, Look::Small))
                text->toolTip = news;
        }
        return drawing;
    });
    showAttention();
    const std::vector<SessionField> fields = FieldPills::fieldsOf(session);
    m_fields->setArrange([fields, looks = m_data.looks()](int width, const RowStyle &style) {
        RowDrawing drawing;
        drawing.height = style.lineHeight();
        RowLine line(drawing, style, 0, width, 0, drawing.height);
        FieldPills::add(line, fields, looks);
        return drawing;
    });

    const bool canWait = session.asksMeanwhile();
    const bool asks = (session.state == SessionState::NeedsInput || canWait) && session.needs;
    if (asks) {
        QString text = !session.needs->message.isEmpty() ? SessionParts::askedInFull(*session.needs)
                       : session.needs->isPlan()         ? tr("It has a plan for you to approve.")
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
        if (canWait)
            text += u'\n' + SessionParts::whyItCanWait();
        m_question->setText(text);
        m_questionSection.heading->setText(isSetAside                ? tr("Set aside for later")
                                           : canWait                 ? tr("Asks you")
                                           : session.mayNeedInput()  ? tr("May wait for you")
                                           : session.needsApproval() ? tr("Waits for your approval")
                                                                     : tr("Waits for an answer"));
    }
    // One that failed waits for me too, and asks nothing.
    const QString failure = SessionParts::failureLine(session, now);
    if (!failure.isEmpty()) {
        m_question->setText(failure);
        m_questionSection.heading->setText(tr("Why it stopped"));
    }
    m_questionSection.setVisible(asks || !failure.isEmpty());

    if (!m_look) {
        m_look = session.seenUntil;
        m_timeline->setLook(*m_look);
    }
    showProgress();
    showTasks();
    showSubagents();

    m_summary->setText(session.summary);
    if (!session.summary.isEmpty()) {
        QStringList notes{texts::moment(session.summaryAt, now)};
        if (session.summarySource == SummarySource::Manual)
            notes << tr("on request");
        if (session.isSummaryOutdated())
            notes << tr("older than your last prompt");
        QString note = notes.join(u" · "_s);
        if (const QString next = SessionParts::nextSummary(session, now); !next.isEmpty())
            note += u'\n' + next;
        m_summaryNote->setText(note);
    }
    m_summarySection.setVisible(!session.summary.isEmpty());

    showRepos();

    showTokens();
    showTimes();

    showOpen();

    clear(m_facts);
    const auto add = [this](const QString &name, const QString &value) {
        if (value.isEmpty())
            return;
        auto *label = textLabel(m_facts->parentWidget());
        label->setText(value);
        m_facts->addRow(caption(name, m_facts->parentWidget()), label);
    };
    if (session.isRenamed)
        add(tr("Original title"),
            session.originalTitle.isEmpty() ? tr("(no title)") : session.originalTitle);
    add(tr("Project"), session.project);
    add(tr("Machine"), session.machine);
    add(tr("Account"), session.account);
    QString category = session.category.id == 0 ? texts::uncategorized() : session.category.name;
    if (session.category.source == SessionCategory::Source::Project)
        category = tr("%1 (the project's default)").arg(category);
    add(tr("Category"), category);
    if (session.attention)
        add(SessionCommands::attentionText(),
            texts::attention(m_data.attention(), *session.attention, now));
    add(tr("Folder"), session.cwd);
    add(tr("Agent"), u"%1 %2"_s.arg(texts::agent(session.agent), session.agentVersion).trimmed());
    if (session.tokens)
        add(tr("Model"), texts::model(*session.tokens));
    add(tr("Not reported"), SessionParts::notReported(session).join(", "_L1));
    if (const QStringList unreadable = SessionParts::unreadable(session); !unreadable.isEmpty()) {
        add(tr("Cannot be read"), tr("%1. %2 may write it in another way since an update.")
                                      .arg(unreadable.join(", "_L1), texts::agent(session.agent)));
    }
    // Only a session that could have it.
    if (session.state != SessionState::Ended && !m_openButton->isVisibleTo(this))
        add(tr("Open in %1").arg(texts::app(session.agent)), texts::howToOpen(session.agent));
    if (isSet(session.startedAt))
        add(tr("Started"), texts::fullMoment(session.startedAt));
    if (isSet(session.lastEventAt))
        add(tr("Last activity"), texts::fullMoment(session.lastEventAt));
    // Whole, and for a screen reader. The last one, so that no other moves when it goes.
    if (session.isUnseen())
        add(tr("News"), texts::unseen(session.unseenSince, now));
    showNote();
}

void SessionView::showRepos()
{
    const Session &session = m_known->session;
    const Time now = m_data.asOf();
    m_repos->setArrange([known = m_known, now, showsOlder = m_showsOlderPulls,
                         isLive = m_data.isLive()](int width, const RowStyle &style) {
        RowDrawing drawing;
        SessionParts::addReposInFull(drawing, style, width, known->session, showsOlder, now);
        if (!isLive)
            SessionParts::stopChecks(drawing);
        return drawing;
    });
    const int older = SessionParts::olderPulls(session, now);
    m_olderPulls->setText(m_showsOlderPulls ? tr("Show Fewer Pull Requests")
                          : older == 1
                              ? tr("Show 1 Older Pull Request")
                              : tr("Show %1 Older Pull Requests").arg(QString::number(older)));
    m_olderPulls->setVisible(older > 0);
    m_reposSection.setVisible(SessionParts::repoLines(session, SessionParts::Repos::All, now) > 0);
}

// What I said of it by hand, in words: a line holds no more than its icons.
void SessionView::showAttention()
{
    const Session &session = m_known->session;
    const AttentionChoices &choices = m_data.attention();
    m_attentionButton->setVisible(!choices.isEmpty());
    m_attention->setVisible(session.isRenamed || session.attention || !session.switches.isEmpty());
    m_attention->setArrange(
        [known = m_known, choices, now = m_data.asOf()](int width, const RowStyle &style) {
            const Session &of = known->session;
            RowDrawing drawing;
            drawing.height = style.lineHeight();
            RowLine line(drawing, style, 0, width, 0, drawing.height);
            SessionParts::addAttention(line, of, choices, now, SessionParts::Attention::InWords);
            return drawing;
        });
}

// What the session said when it was asked how far it is.
void SessionView::showProgress()
{
    const Session &session = m_known->session;
    const Time now = m_data.asOf();
    const bool isShown = session.hasReportToShow(now);
    m_progressSection.setVisible(isShown);
    if (!isShown)
        return;
    const Progress &progress = *session.progress;
    const bool isOld = session.isProgressOutdated(now);
    // As in the lists: with its list of tasks when both count.
    ShownProgress shown = session.shownProgress(now).value_or(ShownProgress{});
    if (!shown.hasReport()) {
        shown = {.source = ShownProgress::Source::Report,
                 .percent = progress.percent,
                 .isGuess = progress.isGuess,
                 .done = progress.done,
                 .total = progress.total,
                 .left = session.reportedLeft(now)};
        if (shown.left)
            shown.leftAfter = progress.after;
    }
    const bool isLate = shown.isOverdue();
    // Another count than that of the tasks, which stand below, is only in the note. That of a list
    // which may be out of date is only over the tasks.
    const bool isListTrue = shown.hasTasks() && !shown.isOld;
    const bool hasCount = isListTrue || (progress.total > 0 && !session.reportsAnotherCount());
    const QString count = tr("%1 of %2 done").arg(shown.done).arg(shown.total);
    m_progressSection.heading->setText(hasCount ? tr("Progress: %1").arg(count) : tr("Progress"));
    const QString percent =
        shown.percent ? SessionParts::percent(*shown.percent, shown.isGuess) : QString();
    const QString left =
        isLate ? texts::overdue(int(shown.left->count())) : SessionParts::timeLeft(shown);
    const auto showNumber = [isOld](QLabel *label, const QString &text) {
        label->setText(text);
        label->setVisible(!text.isEmpty());
        label->setForegroundRole(isOld ? QPalette::PlaceholderText : QPalette::WindowText);
    };
    showNumber(m_progressPercent, percent);
    showNumber(m_progressLeft, left.isEmpty() || isLate ? left : tr("%1 left").arg(left));
    QPalette itsColors; // all of the window's, but for what stands out
    if (isLate)
        itsColors.setColor(QPalette::WindowText,
                           RowStyle(font(), palette()).inked(rowcolors::late));
    m_progressLeft->setPalette(itsColors);
    const bool hasBar = shown.percent || !shown.steps.isEmpty();
    m_progressBar->setVisible(hasBar);
    if (hasBar) {
        RowPart bar;
        if (!shown.steps.isEmpty()) {
            // In the colors of the checklist under it, so that it is not taken for the whole bar.
            bar = SessionParts::stepsBar(
                shown, isBusy(),
                {.done = rowcolors::good, .heightUnder = kStepsUnderHeight, .gap = kProgressGap});
        } else {
            bar = meterOf(*shown.percent, isBusy(), isOld);
        }
        showBar(m_progressBar, bar, kProgressHeight);
        m_progressBar->setAccessibleName(tr("Progress"));
        m_progressBar->setAccessibleDescription(percent.isEmpty() ? count : percent);
    }

    QStringList said;
    if (const QString starts = SessionParts::leftStarts(shown.leftAfter); !starts.isEmpty())
        said << starts;
    if (!progress.goal.isEmpty())
        said << tr("Goal: %1").arg(progress.goal);
    if (!progress.now.isEmpty())
        said << tr("Now: %1").arg(progress.now);
    if (!progress.next.isEmpty())
        said << tr("Next: %1").arg(progress.next);
    m_progressSaid->setText(said.join(u'\n'));
    m_progressSaid->setVisible(!said.isEmpty());

    m_progressSteps->setVisible(!progress.steps.isEmpty());
    showSteps(m_progressSteps, progress.steps, tr("Steps"),
              {.isBusy = isBusy(), .isWorking = !isOld, .mayBeOver = isOld, .now = now});
    m_progressNote->setText(SessionParts::aboutReport(session, now));
    m_progressNote->setToolTip(texts::fullMoment(session.progressAt));
}

// The list that the agent keeps of its work, as the agent's own app shows it.
void SessionView::showTasks()
{
    const QList<Task> &tasks = m_known->session.tasks;
    m_tasksSection.setVisible(!tasks.isEmpty());
    if (tasks.isEmpty())
        return;
    const Session &session = m_known->session;
    const Time asOf = m_data.asOf();
    const bool isWorking = session.state == SessionState::Working;
    // Grayed, ticks and dots too: the agent may have lost it with its context.
    const bool mayBeOver = session.tasksMayBeOutOfDate();
    const QString heading =
        mayBeOver ? tr("Tasks: %1 of %2 done, out of date?") : tr("Tasks: %1 of %2 done");
    m_tasksSection.heading->setText(heading.arg(completedTasks(tasks)).arg(tasks.size()));
    // The bar of the lists, unless a report has its own above.
    std::optional<ShownProgress> shown;
    if (!session.hasReportToShow(asOf)) {
        shown = session.shownProgress(asOf);
        if (shown && shown->isOfChecks())
            shown.reset(); // they are with the repositories, and the list is all done
        if (!shown)
            shown = SessionParts::unfinishedProgress(session, asOf);
    }
    const bool hasBar = shown && (!shown->steps.isEmpty() || shown->percent);
    m_tasksBar->setVisible(hasBar);
    if (hasBar) {
        showBar(m_tasksBar,
                shown->steps.isEmpty()
                    ? meterOf(*shown->percent, isBusy(), shown->isOld)
                    : SessionParts::stepsBar(*shown, isBusy(), {.done = rowcolors::busy}),
                kProgressHeight);
        m_tasksBar->setAccessibleName(tr("Progress"));
        m_tasksBar->setAccessibleDescription(
            tr("%1 of %2 done").arg(shown->done).arg(shown->total));
    }
    showSteps(m_tasks, tasks, tr("Tasks"),
              {.isBusy = isBusy(), .isWorking = isWorking, .mayBeOver = mayBeOver, .now = asOf});
    QStringList notes;
    if (const QString outOfDate = SessionParts::tasksOutOfDate(session, asOf); !outOfDate.isEmpty())
        notes << outOfDate;
    if (const QString age = SessionParts::tasksAge(session, asOf); !age.isEmpty())
        notes << age + u'.';
    if (const QString left = SessionParts::tasksLeft(session, asOf); !left.isEmpty())
        notes << left + u'.';
    m_tasksNote->setText(notes.join(u' '));
    m_tasksNote->setVisible(!notes.isEmpty());
    QStringList moments;
    if (isSet(session.tasksAt))
        moments << tr("Last changed at %1").arg(texts::fullMoment(session.tasksAt));
    if (isSet(session.tasksConfirmedAt))
        moments << tr("Last confirmed at %1").arg(texts::fullMoment(session.tasksConfirmedAt));
    m_tasksNote->setToolTip(moments.join(u'\n'));
}

void SessionView::showSubagents()
{
    const Session &session = m_known->session;
    const SubagentList subagents = subagentsOf(session, m_data.asOf());
    const std::vector<SubagentLine> &lines = subagents.lines;
    m_subagentsSection.setVisible(!lines.empty());
    if (lines.empty())
        return;
    m_subagentsSection.heading->setText(session.subagents == 0
                                            ? tr("Subagents")
                                            : tr("Subagents: %1 running").arg(session.subagents));
    m_subagents->setArrange([lines, isBusy = m_data.isLive()](int width, const RowStyle &style) {
        return arrangeSubagents(lines, isBusy, width, style);
    });
    QStringList said;
    for (const SubagentLine &line : lines) {
        said << (line.asks       ? tr("%1: waits for you")
                 : line.isOver() ? tr("%1: ended")
                                 : tr("%1: running"))
                    .arg(line.name);
    }
    m_subagents->setAccessibleName(tr("Subagents"));
    m_subagents->setAccessibleDescription(said.join("; "_L1));
    const qint64 others = subagents.others;
    m_subagentsNote->setText(others == 1
                                 ? tr("And 1 more, of which nothing else is known.")
                                 : tr("And %1 more, of which nothing else is known.").arg(others));
    m_subagentsNote->setVisible(others > 0);
}

void SessionView::showOpen()
{
    const Session &session = m_known->session;
    const OpenPlan plan = SessionCommands::openPlan(m_data, session);
    const bool hasDefault = !plan.defaultLink.isEmpty();
    const QString text = hasDefault ? SessionCommands::openCustomText(m_data, session)
                                    : SessionCommands::openText(m_data, session);
    m_openButton->setText(QString(text).replace(u'&', u"&&"_s));
    // Only with something in it, or the arrow would open an empty menu.
    const bool canOpenHere = SessionCommands::canOpenHere(m_data, session);
    m_openDefault->setText(SessionCommands::openText(m_data, session).replace(u'&', u"&&"_s));
    m_openDefault->setVisible(hasDefault);
    m_openHere->setVisible(canOpenHere);
    m_openPage->setVisible(!plan.page.isEmpty());
    const bool hasMore = hasDefault || canOpenHere || !plan.page.isEmpty();
    m_openButton->setMenu(hasMore ? m_openMenu : nullptr);
    m_openButton->setPopupMode(hasMore ? QToolButton::MenuButtonPopup : QToolButton::DelayedPopup);
    m_openButton->setVisible(plan.hasLink());
    m_terminalButton->setVisible(plan.terminal);
    if (!plan.terminal)
        m_terminalNote->hide();
}

void SessionView::showTokens()
{
    const Session &session = m_known->session;
    const QString toolTip =
        SessionParts::tokensToolTip(session, m_data.asOf()); // with the numbers in full
    m_tokensSection.setVisible(!toolTip.isEmpty());
    const bool hasNumbers = session.tokens.has_value();
    const Tokens tokens = session.tokens.value_or(Tokens());
    const bool hasWindow = tokens.window > 0;

    const QString context = texts::count(tokens.context);
    m_context->setText(
        hasWindow ? tr("%1 of %2 tokens in the context").arg(context, texts::count(tokens.window))
                  : tr("%1 tokens in the context").arg(context));
    m_context->setToolTip(mirante::plainToolTip(toolTip));
    m_context->setVisible(hasNumbers);
    m_contextShare->setText(hasWindow ? texts::percent(tokens.context, tokens.window) : QString());
    m_contextShare->setVisible(hasWindow);
    RowPart meter;
    meter.kind = RowPart::Kind::Meter;
    meter.share = hasWindow ? std::min(1.0, double(tokens.context) / double(tokens.window)) : 0;
    meter.color = SessionParts::contextColor(tokens);
    if (meter.color == rowcolors::neutral)
        meter.color = rowcolors::busy;
    meter.toolTip = toolTip;
    showBar(m_contextBar, meter);
    m_contextBar->setVisible(hasWindow);
    const QString note = !hasNumbers ? SessionParts::noTokens(session)
                         : hasWindow ? QString()
                                     : SessionParts::noWindow(session);
    m_tokensNote->setText(note);
    m_tokensNote->setVisible(!note.isEmpty());
    const QString cache = texts::cacheNote(session, m_data.asOf());
    m_cacheNote->setText(cache);
    m_cacheNote->setVisible(hasNumbers && !cache.isEmpty());
    const std::array<qint64, 4> totals{tokens.input, tokens.cacheWrite, tokens.cacheRead,
                                       tokens.output};
    for (size_t i = 0; i < totals.size(); ++i)
        m_tokenTotals.at(qsizetype(i))->setText(texts::count(totals[i]));
    m_totals->setVisible(hasNumbers);
}

void SessionView::showTimes()
{
    if (!m_known)
        return;
    const WorkTimes times = timesAt(*m_known, m_data.asOf());
    m_timesSection.setVisible(!times.isEmpty() || !m_timeline->loader().days().isEmpty());
    const std::array<qint64, 3> spent{times.worked, times.waiting, times.idle};
    RowPart parts;
    parts.kind = RowPart::Kind::Segments;
    parts.toolTip = SessionParts::timesToolTip(times);
    for (size_t i = 0; i < spent.size(); ++i) {
        m_times.at(qsizetype(i))->setText(texts::duration(spent[i]));
        if (spent[i] > 0)
            parts.segments.emplace_back(timeColors()[i], int(spent[i]));
    }
    showBar(m_timesBar, parts);
    m_timesBar->setVisible(!parts.segments.empty());
    clear(m_days);
    const QList<WorkDay> &days = m_timeline->loader().days();
    m_daysLine->setVisible(days.size() >= 2);
    if (days.size() < 2) // the total says the same
        return;
    const auto add = [this](int row, int at, const QString &text, bool isNumber) {
        auto *label = new QLabel(text, m_daysLine->parentWidget());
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

void SessionView::showTimelineEnd()
{
    const bool isCut = m_timeline->loader().isStartCut() && m_timeline->loader().isComplete();
    if (isCut) {
        m_timelineNote->setText(tr("The session is older than this: the log begins on %1.")
                                    .arg(texts::fullMoment(m_timeline->loader().logStart())));
    }
    m_timelineNote->setVisible(isCut);
}

void SessionView::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    const bool isWide = event->size().width() >= kSideBySide;
    if (m_isWide == isWide)
        return;
    m_isWide = isWide;
    m_header->setDirection(isWide ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
    placeTimeline();
}

void SessionView::setTimelineOptions(const TimelineOptions &options)
{
    m_timelineOptions = options;
    placeTimeline();
}

// While I look at the timeline, what changes above it does not move it.
bool SessionView::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_timelineSide && event->type() == QEvent::Move &&
        m_timelinePlace == TimelinePlace::Under) {
        const int top = m_timelineSide->y();
        const int before = std::exchange(m_timelineTop, top).value_or(top);
        QScrollBar *bar = m_info->verticalScrollBar();
        if (before < bar->value())
            bar->setValue(bar->value() + top - before);
    }
    return QWidget::eventFilter(watched, event);
}

void SessionView::placeTimeline()
{
    const TimelinePlace place = !m_timelineOptions.isShown                  ? TimelinePlace::Hidden
                                : m_isWide && m_timelineOptions.mayBeBeside ? TimelinePlace::Beside
                                                                            : TimelinePlace::Under;
    if (place == m_timelinePlace)
        return;
    m_timelinePlace = place;
    m_timelineTop.reset();
    if (place == TimelinePlace::Under) {
        m_timelineSide->layout()->setContentsMargins(0, 0, 0, 0);
        m_infoColumn->insertWidget(m_infoColumn->count() - 1, m_timelineSide); // before the stretch
        m_timelineView->setPage(m_info);
    } else {
        m_timelineSide->layout()->setContentsMargins(kMargin / 2, 4, kMargin, kMargin);
        m_timelineView->setPage(nullptr);
        m_splitter->addWidget(m_timelineSide);
        m_splitter->setSizes({510, 470});
    }
    m_timelineSide->setVisible(place != TimelinePlace::Hidden);
    loadTimelineNearEnd();
}

// Hidden, it loads no more than its first page, which brings the days of the working time too.
void SessionView::loadTimelineNearEnd()
{
    const QScrollBar *bar = m_info->verticalScrollBar();
    const bool isUnder = m_timelinePlace == TimelinePlace::Under;
    const bool isNear = isUnder ? bar->value() + bar->pageStep() >= bar->maximum()
                                : m_timelinePlace == TimelinePlace::Beside;
    m_timeline->setNearEnd(isNear);
    if (isUnder && isNear)
        m_timeline->fetchMore({});
}

} // namespace highraven
