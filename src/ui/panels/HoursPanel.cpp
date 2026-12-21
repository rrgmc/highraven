#include "ui/panels/HoursPanel.h"

#include "ui/data/Texts.h"
#include "ui/rows/HoursDelegate.h"
#include "ui/rows/RowListView.h"
#include "ui/sessions/SessionCommands.h"
#include "ui/sessions/SessionWindows.h"
#include "ui/style/Icons.h"

#include <QCalendarWidget>
#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>

namespace highraven
{

using namespace Qt::StringLiterals;

HoursPanel::HoursPanel(const PanelServices &services, QWidget *parent)
    : DataPanel(services, parent),
      m_model(new HoursModel(services.data, this)),
      m_delegate(new HoursDelegate(*m_model, this))
{
    m_model->setActive(false); // until it is shown
    auto *view = m_view = new RowListView(m_model, m_delegate, this);
    view->setObjectName(u"hoursList"_s);
    view->setAccessibleName(tr("Hours"));
    makeDayRow();
    setList(view);
    setFocusProxy(view);

    const auto open = [this](const QModelIndex &index) {
        if (const HourRow *row = m_model->at(index); row && !row->isHeading)
            this->services().windows.open(row->sessionId);
    };
    connect(view, &RowListView::rowOpened, this, open);
    connect(view, &RowListView::returnPressed, this, open);
    connect(view, &RowListView::middleClicked, this,
            [this](const QModelIndex &index, Qt::KeyboardModifiers modifiers) {
                if (const HourRow *row = m_model->at(index); row && !row->isHeading)
                    SessionCommands::openAtMiddleClick(collector(), row->sessionId, modifiers);
            });
    connect(m_model, &HoursModel::changed, this, [this] {
        showDay();
        updateState();
    });
    showDay();
}

void HoursPanel::makeDayRow()
{
    auto *row = new QWidget(this);
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(4, 2, 10, 2);
    layout->setSpacing(2);
    const auto add = [&](const QString &name, const QString &toolTip, auto command) {
        auto *button = new QToolButton(row);
        button->setObjectName(name);
        button->setToolTip(toolTip);
        button->setAccessibleName(toolTip);
        button->setAutoRaise(true);
        button->setFocusPolicy(Qt::TabFocus);
        connect(button, &QToolButton::clicked, this, command);
        layout->addWidget(button);
        return button;
    };
    m_previous =
        add(u"previousDay"_s, tr("The day before"), [this] { goTo(m_model->day().addDays(-1)); });
    m_previous->setIcon(icons::icon(icons::Icon::Back));
    m_day = add(u"chooseDay"_s, tr("Choose a day"), [this] { chooseDay(); });
    m_next = add(u"nextDay"_s, tr("The day after"), [this] { goTo(m_model->day().addDays(1)); });
    m_next->setIcon(icons::icon(icons::Icon::Forward));
    m_today = add(u"today"_s, tr("Back to today"), [this] { goTo(m_model->today()); });
    m_today->setText(tr("Today"));
    m_worked = new QLabel(row);
    m_worked->setObjectName(u"dayWorked"_s);
    m_worked->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    // The buttons come first when there is little room.
    m_worked->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    layout->addWidget(m_worked, 1);
    top()->addWidget(row);
}

// Today as such, so that it goes on to the next day at midnight.
void HoursPanel::goTo(QDate day)
{
    if (day.isValid())
        m_model->setDay(day == m_model->today() ? QDate() : day);
}

void HoursPanel::showDay()
{
    const QDate day = m_model->day();
    const bool isKnown = day.isValid();
    m_day->setText(isKnown ? texts::day(day, m_model->today()) : tr("Today"));
    m_day->setEnabled(isKnown);
    m_previous->setEnabled(isKnown && day > m_model->firstDay());
    m_next->setEnabled(isKnown && day < m_model->today());
    m_today->setVisible(isKnown && day != m_model->today());
    const HoursCount &count = m_model->count();
    const QString total = texts::duration(m_model->countedSeconds());
    m_worked->setText(!m_model->isLoaded() ? QString()
                      : count.waiting      ? tr("%1 worked or waiting").arg(total)
                                           : tr("%1 worked").arg(total));
    m_worked->setToolTip(texts::counted(count) + u' ' + tr("of all sessions together"));
}

void HoursPanel::chooseDay()
{
    auto *calendar = new QCalendarWidget(this);
    calendar->setObjectName(u"dayCalendar"_s);
    calendar->setWindowFlag(Qt::Popup);
    calendar->setAttribute(Qt::WA_DeleteOnClose);
    calendar->setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);
    calendar->setDateRange(m_model->firstDay(), m_model->today());
    calendar->setSelectedDate(m_model->day());
    const auto choose = [this, calendar](QDate day) {
        calendar->close();
        goTo(day);
    };
    connect(calendar, &QCalendarWidget::clicked, this, choose);
    connect(calendar, &QCalendarWidget::activated, this, choose);
    calendar->move(m_day->mapToGlobal(QPoint(0, m_day->height())));
    calendar->show();
    calendar->setFocus();
}

void HoursPanel::setSettings(const QJsonObject &settings)
{
    m_settings = FilterSettings::fromJson(settings);
    if (!m_settings.count) // saved before M19
        m_settings.count.emplace();
    m_model->setFilter(m_settings.filter);
    m_model->setCount(*m_settings.count);
    showDay();
    m_delegate->setColumns(m_settings.columns);
    m_view->viewport()->update();
    updateState();
}

DataPanel::Message HoursPanel::emptyMessage() const
{
    if (m_settings.filter.isEmpty())
        return {tr("Nothing happened on this day"), {}, false};
    return {tr("Nothing matches the filter"), texts::filter(m_settings.filter), true};
}

} // namespace highraven
