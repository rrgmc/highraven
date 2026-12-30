#pragma once

#include "platform/core/AppPaths.h"

#include <QHash>
#include <QObject>
#include <QString>

class QWebEngineProfile;

namespace highraven
{

// The web folders: one for each account of an agent, with its cookies and what else pages keep. So
// a session's page opens signed in to the account that owns the session, once the user signed in
// there, and two accounts of one agent do not get in each other's way.
//
// After the ProfileManager of Mirante Pages. The pages must be gone before this is.
class WebProfiles : public QObject
{
    Q_OBJECT

public:
    explicit WebProfiles(const AppPaths &paths, QObject *parent = nullptr);
    ~WebProfiles() override;

    // Made when it is first asked for, which starts Qt WebEngine. `account` is the ID that the
    // sessions have, and can be empty. Null when the folder cannot be made private; `error` says
    // why.
    QWebEngineProfile *profile(const QString &agent, const QString &account,
                               QString *error = nullptr);

    // The name of its folder. Agent and account come from other computers, so it is a hash.
    static QString nameOf(const QString &agent, const QString &account);

private:
    const AppPaths m_paths;
    QHash<QString, QWebEngineProfile *> m_profiles; // by the name
};

// Chromium's own user agent, without the "QtWebEngine/<version>" that some sites refuse. Google's sign-in
// pages want it (EngineIdentity.h).
QString plainUserAgent(const QString &userAgent);

} // namespace highraven
