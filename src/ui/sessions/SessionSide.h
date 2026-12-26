#pragma once

#include "ui/sessions/SelectionSeen.h"

#include <QString>
#include <QWidget>

class QLabel;
class QVBoxLayout;

namespace highraven
{

class CollectorData;
class SessionView;

// The details of a session at the right of a list, with a row of buttons above them. Hidden until
// it has something to show.
class SessionSide : public QWidget
{
    Q_OBJECT

public:
    explicit SessionSide(CollectorData &data, QWidget *parent = nullptr);

    // Because the user selected it, also when it shows already: after a while it counts as seen.
    void show(const QString &session);
    void close();

    bool isOpen() const { return m_view; }
    QString session() const; // empty while closed

    // The panel that it is in can be as narrow as without it.
    QSize minimumSizeHint() const override { return {60, 40}; }

signals:
    void closed();
    void windowWanted(const QString &session); // the details in a window of their own

private:
    CollectorData &m_data;
    QVBoxLayout *m_column = nullptr;
    SessionView *m_view = nullptr;
    SelectionSeen m_seen;
};

} // namespace highraven
