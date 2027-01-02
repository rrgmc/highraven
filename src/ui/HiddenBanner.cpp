#include "ui/HiddenBanner.h"

#include "mirante/look/Colors.h"
#include "ui/data/CollectorChoice.h"
#include "ui/data/CollectorData.h"

#include <QPainter>
#include <QPushButton>

namespace highraven
{

using namespace Qt::StringLiterals;

HiddenBanner::HiddenBanner(CollectorData &data, QWidget *parent, std::chrono::milliseconds shows)
    : Banner(parent), m_data(data)
{
    setObjectName(u"hiddenBanner"_s);
    m_end.setSingleShot(true);
    m_end.setInterval(shows);
    connect(&m_end, &QTimer::timeout, this, &HiddenBanner::forget);
    QPushButton *undo = addButton(tr("Undo"));
    undo->setObjectName(u"undoHide"_s);
    connect(undo, &QPushButton::clicked, this, [this] {
        const QStringList sessions = m_sessions;
        forget();
        m_data.setArchived(sessions, false);
    });
    connect(&data, &CollectorData::sessionsHidden, this,
            [this](const QStringList &sessions, const QString &title) {
                m_sessions = sessions;
                say(sessions.size() > 1 ? tr("%1 sessions hidden").arg(sessions.size())
                    : title.isEmpty()   ? tr("One session hidden")
                                        : tr("Hidden: %1").arg(title),
                    tr("To see hidden sessions later, choose \"Hidden\" among the statuses in "
                       "the settings of a session list."));
                m_end.start();
            });
    connect(this, &Banner::dismissed, this, &HiddenBanner::forget);
    // Another collector may not know them.
    connect(&data.choice(), &CollectorChoice::currentChanged, this, &HiddenBanner::forget);
}

void HiddenBanner::forget()
{
    m_end.stop();
    m_sessions.clear();
    hide();
}

void HiddenBanner::paintEvent(QPaintEvent * /*event*/)
{
    // Nothing went wrong, so not the amber of the other lines.
    QPainter painter(this);
    painter.fillRect(rect(), mirante::colors::mix(palette().color(QPalette::Window),
                                                  palette().color(QPalette::WindowText), 0.08));
}

} // namespace highraven
