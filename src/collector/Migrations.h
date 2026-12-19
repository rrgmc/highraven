#pragma once

#include <QSqlDatabase>
#include <QStringList>

namespace highraven
{

// Brings the database to the newest schema. Its number is in the file itself (user_version), so an
// older database upgrades in place. Throws a StoreError, also for a database that a newer collector
// made.
void migrate(QSqlDatabase &database);

// One list of statements for each step: the first takes an empty file to version 1. Only append to
// it: a step that has shipped never changes.
const QList<QStringList> &migrations();

} // namespace highraven
