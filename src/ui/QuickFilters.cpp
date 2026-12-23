#include "ui/QuickFilters.h"

#include "dialogs/PlainText.h"
#include "platform/gui/Desktop.h"
#include "ui/data/CollectorData.h"
#include "ui/data/PanelSettings.h"
#include "ui/data/Texts.h"
#include "ui/sessions/FilterForm.h"
#include "ui/style/AppStyle.h"
#include "ui/style/Icons.h"
#include "ui/style/PopupFrame.h"

#include <QHBoxLayout>
#include <QHideEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPointer>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollArea>
#include <QShowEvent>
#include <QStyle>
#include <QStyleOptionToolButton>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kSpacing = 4;
constexpr int kIcon = 16;
constexpr int kWidestText = 150;
constexpr QSize kPopup{380, 420}; // at most this high

icons::Icon iconOf(GroupLevel level)
{
    switch (level) {
    case GroupLevel::Category:
        return icons::Icon::Category;
    case GroupLevel::Project:
        return icons::Icon::Project;
    case GroupLevel::Machine:
        return icons::Icon::Machine;
    case GroupLevel::Account:
        return icons::Icon::Account;
    case GroupLevel::Status:
    case GroupLevel::State:
        return icons::Icon::Status;
    case GroupLevel::Agent:
        break;
    }
    return icons::Icon::Agent;
}

// The values of one field. Each click counts at once.
class QuickFilterPopup : public PopupFrame
{
public:
    QuickFilterPopup(CollectorData &data, GroupLevel level, QToolButton *button)
        : PopupFrame(button), m_button(button)
    {
        setObjectName(u"quickFilterPopup"_s);
        setWindowTitle(nameOf(level));
        setAttribute(Qt::WA_DeleteOnClose);
        auto *content = new QWidget;
        auto *column = new QVBoxLayout(content);
        column->setContentsMargins(10, 10, 10, 10);
        auto *hint = new QLabel(QuickFilters::tr("Click a value to show only its sessions. Click "
                                                 "it again to leave them out."),
                                content);
        hint->setWordWrap(true);
        hint->setForegroundRole(QPalette::PlaceholderText);
        column->addWidget(hint);
        auto *form = new FilterForm(data, data.quickFilter(), level, content);
        connect(form, &FilterForm::changed, this,
                [&data, form] { data.setQuickFilter(form->filter()); });
        column->addWidget(form);
        column->addStretch(1);

        auto *scroll = new QScrollArea(this);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidgetResizable(true);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setWidget(content);
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(1, 1, 1, 1); // the edge
        layout->addWidget(scroll);

        const QSize room = button->screen()->availableGeometry().size();
        const int width = std::min(kPopup.width(), room.width());
        // The width of the scroll bar too: with it the values need more lines.
        const int height = column->totalHeightForWidth(width - 2) + 2;
        resize(width, std::min({height, kPopup.height(), room.height()}));
        placeUnder(button);
    }

protected:
    void showEvent(QShowEvent *event) override
    {
        m_button->setDown(true);
        PopupFrame::showEvent(event);
    }

    void hideEvent(QHideEvent *event) override
    {
        m_button->setDown(false);
        PopupFrame::hideEvent(event);
    }

    // A click on the button closes it. Without this the same click would open it again.
    void mousePressEvent(QMouseEvent *event) override
    {
        const QPoint at = m_button->mapFromGlobal(event->globalPosition().toPoint());
        setAttribute(Qt::WA_NoMouseReplay, m_button->rect().contains(at));
        PopupFrame::mousePressEvent(event);
    }

private:
    QToolButton *m_button;
};

} // namespace

// One field: its name, or the values that are chosen.
class QuickFilterButton : public QToolButton
{
public:
    QuickFilterButton(CollectorData &data, GroupLevel level, ToolBarLook look, QWidget *parent)
        : QToolButton(parent), m_data(data), m_level(level)
    {
        setObjectName(u"quickFilter-"_s + toText(level));
        setIcon(icons::icon(iconOf(level)));
        setIconSize(QSize(kIcon, kIcon));
        setAutoRaise(true);
        if (look == ToolBarLook::Names)
            AppStyle::setRaised(this);
        setFocusPolicy(Qt::TabFocus);
        connect(this, &QToolButton::clicked, this, [this] {
            if (!m_popup)
                m_popup = new QuickFilterPopup(m_data, m_level, this);
            m_popup->show();
        });
        showChosen();
    }

    bool isChosen() const { return !(m_data.quickFilter().*filterFieldOf(m_level)).isEmpty(); }

    void showChosen()
    {
        const auto field = filterFieldOf(m_level);
        SessionFilter alone;
        alone.*field = m_data.quickFilter().*field;
        const QString name = nameOf(m_level);
        const QString chosen = texts::filter(alone);
        const QString shown = isChosen() ? chosen : name;
        // A name can have an "&", which is no key here.
        setText(
            fontMetrics().elidedText(shown, Qt::ElideRight, kWidestText).replace(u'&', "&&"_L1));
        setAccessibleName(isChosen() ? QuickFilters::tr("Quick filter, %1: %2").arg(name, chosen)
                                     : QuickFilters::tr("Quick filter, %1").arg(name));
        setToolTip(dialogs::plainToolTip(
            accessibleName() + u'\n' +
            QuickFilters::tr("In every panel, until High Raven closes. The panels' own "
                             "filters stay as they are.")));
        update();
    }

    int widthWith(bool hasName) const
    {
        QStyleOptionToolButton option;
        initStyleOption(&option);
        option.toolButtonStyle = hasName ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly;
        QSize size(kIcon, kIcon);
        if (hasName)
            size.rwidth() += fontMetrics().size(Qt::TextShowMnemonic, text()).width() +
                             fontMetrics().horizontalAdvance(u' ') * 2 + 4;
        return style()->sizeFromContents(QStyle::CT_ToolButton, &option, size, this).width();
    }
    void showName(bool isShown)
    {
        setToolButtonStyle(isShown ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
    }

    QSize sizeHint() const override
    {
        return {widthWith(toolButtonStyle() == Qt::ToolButtonTextBesideIcon),
                QToolButton::sizeHint().height()};
    }

protected:
    void initStyleOption(QStyleOptionToolButton *option) const override
    {
        QToolButton::initStyleOption(option);
        option->features |= QStyleOptionToolButton::HasMenu; // the arrow
        if (isChosen())
            option->state |= QStyle::State_On;
    }

    // With its window, such as when that goes to the tray.
    void hideEvent(QHideEvent *event) override
    {
        if (m_popup)
            m_popup->close();
        QToolButton::hideEvent(event);
    }

private:
    CollectorData &m_data;
    const GroupLevel m_level;
    QPointer<QuickFilterPopup> m_popup;
};

ToolBarLook systemToolBarLook()
{
    return desktop::macLook() ? ToolBarLook::IconsOnly : ToolBarLook::Names;
}

QuickFilters::QuickFilters(CollectorData &data, ToolBarLook look, QWidget *parent)
    : QWidget(parent), m_data(data), m_look(look)
{
    setObjectName(u"quickFilters"_s);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(kSpacing);
    for (const GroupLevel level : {GroupLevel::Project, GroupLevel::Machine, GroupLevel::Account,
                                   GroupLevel::Category, GroupLevel::Status, GroupLevel::Agent}) {
        auto *button = new QuickFilterButton(data, level, look, this);
        row->addWidget(button);
        m_buttons.append(button);
    }
    m_agents = m_buttons.last();
    m_clear = new QToolButton(this);
    m_clear->setObjectName(u"clearQuickFilters"_s);
    m_clear->setIcon(icons::icon(icons::Icon::Close));
    m_clear->setIconSize(QSize(kIcon, kIcon));
    m_clear->setAutoRaise(true);
    if (look == ToolBarLook::Names)
        AppStyle::setRaised(m_clear);
    m_clear->setFocusPolicy(Qt::TabFocus);
    m_clear->setToolTip(tr("Clear the quick filters"));
    m_clear->setAccessibleName(m_clear->toolTip());
    row->addWidget(m_clear);
    row->addStretch(1);

    connect(m_clear, &QToolButton::clicked, this, [this] { m_data.setQuickFilter({}); });
    connect(&data, &CollectorData::quickFilterChanged, this, &QuickFilters::showChosen);
    connect(&data, &CollectorData::reloaded, this, &QuickFilters::showAgents);
    connect(&data, &CollectorData::sessionsChanged, this, &QuickFilters::showAgents);
    showChosen();
}

void QuickFilters::showChosen()
{
    for (QuickFilterButton *button : std::as_const(m_buttons))
        button->showChosen();
    m_clear->setVisible(!m_data.quickFilter().isEmpty());
    showAgents();
    updateGeometry();
    fit();
}

void QuickFilters::showAgents()
{
    const auto &sessions = m_data.sessions();
    const bool areSeveral =
        !sessions.isEmpty() &&
        std::ranges::any_of(
            sessions, [first = (*sessions.begin())->session.agent](const SessionPointer &known) {
                return known->session.agent != first;
            });
    const bool isShown = areSeveral || m_agents->isChosen();
    if (isShown == !m_agents->isHidden())
        return;
    m_agents->setVisible(isShown);
    updateGeometry();
    fit();
}

int QuickFilters::widthWith(Names names) const
{
    int width = m_clear->isHidden() ? 0 : m_clear->sizeHint().width() + kSpacing;
    for (const QuickFilterButton *button : m_buttons) {
        if (!button->isHidden())
            width += kSpacing + button->widthWith(names == Names::All ||
                                                  (names == Names::Chosen && button->isChosen()));
    }
    return width;
}

// Where icons go alone, what is chosen must be seen.
QSize QuickFilters::sizeHint() const
{
    return {widthWith(m_look == ToolBarLook::IconsOnly ? Names::Chosen : Names::All),
            m_clear->sizeHint().height()};
}

QSize QuickFilters::minimumSizeHint() const
{
    return {widthWith(Names::None), m_clear->sizeHint().height()};
}

void QuickFilters::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    fit();
}

void QuickFilters::fit()
{
    Names names = Names::None;
    if (m_look == ToolBarLook::Names && width() >= widthWith(Names::All))
        names = Names::All;
    else if (width() >= widthWith(Names::Chosen))
        names = Names::Chosen;
    for (QuickFilterButton *button : std::as_const(m_buttons))
        button->showName(names == Names::All || (names == Names::Chosen && button->isChosen()));
}

} // namespace highraven
