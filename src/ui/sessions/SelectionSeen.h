#pragma once

#include <QObject>
#include <QString>
#include <QTimer>

#include <chrono>

class QWidget;

namespace highraven
{

class CollectorData;

// Details that show whatever is selected in a list. A session counts as opened
// (CollectorData::sessionOpened) once the user has selected it and its details were in sight for a
// second, so the sessions that the arrow keys pass by do not. Nor does one that merely stays there:
// an open window does not say that somebody looks (docs/design.md, "The details in a panel").
class SelectionSeen : public QObject
{
    Q_OBJECT

public:
    static constexpr std::chrono::milliseconds kAfter{1000};

    // `details` is where they show. It has to outlive this.
    SelectionSeen(CollectorData &data, QWidget &details);

    // The user selected this session, and its details show now.
    void begin(const QString &session);
    // They do not show any more.
    void end();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    CollectorData &m_data;
    QWidget &m_details;
    QString m_session;
    QTimer m_wait;
};

} // namespace highraven
