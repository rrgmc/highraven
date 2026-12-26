#pragma once

#include <QSqlDatabase>

namespace highraven
{

// The version of the tables, which is in the file itself (user_version). A change of them raises it.
inline constexpr int kSchemaVersion = 20;

// Makes the tables in an empty file. Throws a StoreError, also for a database of another version.
void setUpSchema(QSqlDatabase &database);

} // namespace highraven
