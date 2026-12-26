#pragma once

#include <QSqlDatabase>

namespace highraven
{

// The version of the tables, which is in the file itself (user_version). Changing them raises it.
inline constexpr int kSchemaVersion = 21;
// The oldest one that is still brought along.
inline constexpr int kOldestSchemaVersion = 20;

// Makes the tables in an empty file, and brings those of kOldestSchemaVersion or later up to date.
// Throws a StoreError, also for a database of any other version.
void setUpSchema(QSqlDatabase &database);

} // namespace highraven
