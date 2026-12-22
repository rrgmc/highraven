#pragma once

#include "platform/core/AppPaths.h"
#include "platform/core/ChildProcess.h"

#include <QObject>
#include <QString>

namespace highraven
{

class CollectorData;

// Shows the terminal of a session of this computer when CollectorData::terminalWanted() asks
// (docs/design.md, "Showing the terminal"). `highraven-collector terminal` does it, in a process of
// its own: that joins the session's console, and asks other programs that can hang.
class TerminalShower : public QObject
{
    Q_OBJECT

public:
    TerminalShower(const AppPaths &paths, CollectorData &data, QObject *parent = nullptr);

private:
    void show(const QString &session);
    void finished(const ChildResult &result);

    const AppPaths m_paths;
    CollectorData &m_data;
    ChildProcess m_command;
    QString m_session; // of the command that runs
};

} // namespace highraven
