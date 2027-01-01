#pragma once

namespace mirante
{
class DashboardRules;
} // namespace mirante

namespace highraven
{

// The rules for the dashboards of High Raven, whose panels show sessions. The only ones that the
// program makes.
const mirante::DashboardRules &sessionDashboardRules();

} // namespace highraven
