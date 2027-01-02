#pragma once

#include "ui/data/CollectorData.h"

#include <QPointer>
#include <QWidget>

#include <optional>

class QAction;
class QBoxLayout;
class QFormLayout;
class QGridLayout;
class QLabel;
class QMenu;
class QScrollArea;
class QSplitter;
class QStackedWidget;
class QToolButton;
class QVBoxLayout;

namespace mirante
{
class Card;
class Hairline;
} // namespace mirante

namespace highraven
{

class NoteBar;
class TimelineModel;
class PartsWidget;
class RowListView;

// Everything about one session: what it is, its summary, repositories, pull requests, tokens and
// working time, and its timeline. It follows the collector, also to another one. It is in a window
// of its own (SessionDetails), or in a panel
// (SessionDetailsPanel).
class SessionView : public QWidget
{
    Q_OBJECT

public:
    SessionView(CollectorData &collector, const QString &session, QWidget *parent = nullptr);
    ~SessionView() override;

    QString session() const { return m_session; }
    // Null while it is not known.
    const SessionPointer &known() const { return m_known; }
    // Its title, or "Session" while that is not known.
    QString title() const { return m_windowTitle; }

    struct TimelineOptions {
        bool isShown = true;
        bool mayBeBeside = true; // when there is room. Otherwise it is always under the rest.
    };
    void setTimelineOptions(const TimelineOptions &options);

signals:
    void titleChanged(const QString &title);
    // The collector does not have the session, or not any more.
    void isGone();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    // A heading with something under it, hidden together.
    struct Section {
        QLabel *heading = nullptr;
        QWidget *body = nullptr;

        void setVisible(bool isVisible) const;
    };

    enum class TimelinePlace { Beside, Under, Hidden };

    QWidget *makeHeader();
    QWidget *makeInfo();
    QWidget *makeTimeline();
    Section addSection(QVBoxLayout *column, const QString &heading, mirante::Card *card);

    void setTitle(const QString &title);
    bool isBusy() const; // and followed, so that it is still true
    void refresh();      // takes the session from the copy, or asks for it
    void ask();
    void show(const SessionPointer &known);
    void showMessage(const QString &title, const QString &text);
    void showNote();
    void showAttention();
    void showProgress();
    void showTasks();
    void showSubagents();
    void showOpen();
    void showTokens();
    void showTimes();
    void showTimelineEnd();
    // Under each other, the timeline is the last section and scrolls with the rest. Beside it, it
    // scrolls by itself.
    void placeTimeline();
    void loadTimelineNearEnd();
    void showRepos();

    CollectorData &m_data;
    const QString m_session;
    SessionPointer m_known;
    QString m_windowTitle;
    QPointer<PinnedReply> m_reply;
    bool m_asksAgain = false;

    QStackedWidget *m_pages = nullptr;
    QWidget *m_content = nullptr; // the header and the splitter
    QBoxLayout *m_header = nullptr;
    QSplitter *m_splitter = nullptr;
    QScrollArea *m_info = nullptr;
    QVBoxLayout *m_infoColumn = nullptr;
    QWidget *m_timelineSide = nullptr;
    RowListView *m_timelineView = nullptr;
    TimelineOptions m_timelineOptions;
    TimelinePlace m_timelinePlace = TimelinePlace::Beside;
    bool m_isWide = true;
    std::optional<int> m_timelineTop; // where it began under the rest
    QWidget *m_message = nullptr;
    NoteBar *m_note = nullptr;
    NoteBar *m_terminalNote = nullptr; // why its terminal, or the tab, could not be shown
    QLabel *m_title = nullptr;
    PartsWidget *m_tags = nullptr;
    PartsWidget *m_attention = nullptr; // what I said of it by hand
    PartsWidget *m_fields = nullptr;    // what it belongs to
    QToolButton *m_openButton = nullptr;
    QToolButton *m_terminalButton = nullptr;
    QMenu *m_openMenu = nullptr;      // its arrow's: the page beside the app
    QAction *m_openDefault = nullptr; // beside a custom link
    QAction *m_openHere = nullptr;
    QAction *m_openPage = nullptr;
    QToolButton *m_categoryButton = nullptr;
    QToolButton *m_attentionButton = nullptr;
    QToolButton *m_asideButton = nullptr;
    QToolButton *m_archiveButton = nullptr;
    // How far I had seen it when it was opened, which is a look too. Not set until it is known.
    std::optional<Time> m_look;
    QLabel *m_question = nullptr;
    QLabel *m_progressSaid = nullptr; // the goal, and what it does now and next
    QLabel *m_progressPercent = nullptr;
    QLabel *m_progressLeft = nullptr;
    PartsWidget *m_progressBar = nullptr;
    PartsWidget *m_tasksBar = nullptr;
    PartsWidget *m_progressSteps = nullptr;
    QLabel *m_progressNote = nullptr; // how old the report is, and whether it is a guess
    PartsWidget *m_tasks = nullptr;
    QLabel *m_tasksNote = nullptr; // how old the list is, and whether it may be out of date
    PartsWidget *m_subagents = nullptr;
    QLabel *m_subagentsNote = nullptr; // those of which only the number is known
    QLabel *m_cacheNote = nullptr;
    QLabel *m_summary = nullptr;
    QLabel *m_summaryNote = nullptr;
    QLabel *m_context = nullptr;
    QLabel *m_contextShare = nullptr;
    PartsWidget *m_contextBar = nullptr;
    QLabel *m_tokensNote = nullptr; // why there is no number
    QWidget *m_totals = nullptr;
    QList<QLabel *> m_tokenTotals; // input, cache writes, cache reads, output
    QList<QLabel *> m_times;       // working, waiting, idle
    PartsWidget *m_timesBar = nullptr;
    mirante::Hairline *m_daysLine = nullptr;
    QGridLayout *m_days = nullptr;
    QFormLayout *m_facts = nullptr;
    PartsWidget *m_repos = nullptr;
    QToolButton *m_olderPulls = nullptr;
    bool m_showsOlderPulls = false;
    Section m_questionSection;
    Section m_progressSection;
    Section m_tasksSection;
    Section m_subagentsSection;
    Section m_summarySection;
    Section m_reposSection;
    Section m_tokensSection;
    Section m_timesSection;
    TimelineModel *m_timeline = nullptr;
    QLabel *m_timelineNote = nullptr;
};

} // namespace highraven
