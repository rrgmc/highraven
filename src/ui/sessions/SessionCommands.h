#pragma once

#include "ui/data/CollectorData.h"

#include <QCoreApplication>

class QMenu;
class QWidget;

namespace highraven
{

// What the user can do to sessions, for the menus of the list and of the details window.
class SessionCommands
{
    Q_DECLARE_TR_FUNCTIONS(SessionCommands)

public:
    // Everything here needs the collector, so without it the commands are disabled.
    static void addArchive(QMenu *menu, CollectorData &data, const QList<SessionPointer> &sessions);
    static void addCategory(QMenu *menu, CollectorData &data,
                            const QList<SessionPointer> &sessions);
    static void addProjectCategory(QMenu *menu, CollectorData &data, const QString &project);
    static void addPulls(QMenu *menu, const Session &session);
    static void addManageCategories(QMenu *menu, CollectorData &data);

    static void manageCategories(CollectorData &data, QWidget *parent);
};

} // namespace highraven
