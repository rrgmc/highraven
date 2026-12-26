#include "ui/sessions/SessionSide.h"

#include "ui/sessions/SessionView.h"
#include "ui/style/Card.h"
#include "ui/style/Icons.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>
#include <QVBoxLayout>

#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

SessionSide::SessionSide(CollectorData &data, QWidget *parent)
    : QWidget(parent), m_data(data), m_seen(data, *this)
{
    setObjectName(u"sessionSide"_s);
    m_column = new QVBoxLayout(this);
    m_column->setContentsMargins(0, 0, 0, 0);
    m_column->setSpacing(0);
    // What the view needs is not what the panel needs: see minimumSizeHint().
    m_column->setSizeConstraint(QLayout::SetNoConstraint);

    auto *row = new QHBoxLayout;
    row->setContentsMargins(16, 3, 6, 3);
    row->setSpacing(2);
    auto *title = new QLabel(tr("Details"), this);
    title->setForegroundRole(QPalette::PlaceholderText);
    row->addWidget(title, 1);
    const auto add = [&](const QString &name, icons::Icon icon, const QString &text) {
        auto *button = new QToolButton(this);
        button->setObjectName(name);
        button->setAutoRaise(true);
        button->setIcon(icons::icon(icon));
        button->setFocusPolicy(Qt::TabFocus);
        button->setToolTip(text);
        button->setAccessibleName(text);
        row->addWidget(button);
        return button;
    };
    connect(add(u"detailsWindow"_s, icons::Icon::Detach, tr("Open in a window")),
            &QToolButton::clicked, this, [this] {
                const QString session = this->session();
                close();
                emit windowWanted(session);
            });
    connect(add(u"closeDetails"_s, icons::Icon::Close, tr("Close the details (Esc)")),
            &QToolButton::clicked, this, &SessionSide::close);
    m_column->addLayout(row);
    m_column->addWidget(new Hairline(this));
    hide();
}

QString SessionSide::session() const
{
    return m_view ? m_view->session() : QString();
}

void SessionSide::show(const QString &session)
{
    if (session != this->session()) {
        delete std::exchange(m_view, nullptr);
        m_view = new SessionView(m_data, session, this);
        m_column->addWidget(m_view, 1);
        m_view->setVisible(true);
        setVisible(true);
    }
    m_seen.begin(session);
}

void SessionSide::close()
{
    if (!m_view)
        return;
    hide();
    // Later: a button in it may be what closes it.
    m_view->hide();
    std::exchange(m_view, nullptr)->deleteLater();
    emit closed();
}

} // namespace highraven
