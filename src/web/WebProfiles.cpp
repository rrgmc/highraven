#include "web/WebProfiles.h"

#include "platform/core/PrivateFiles.h"
#include "web/AccessibilityGuard.h"
#include "web/ChromeFolders.h"
#include "web/DownloadMark.h"
#include "web/EngineIdentity.h"
#include "web/WorkingFolder.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QPointer>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QWebEngineDownloadRequest>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineProfileBuilder>
#include <QWebEngineSettings>
#include <QWebEngineView>
#include <QtLogging>

#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// Nothing is saved without the user's word: the page may be another computer's choice.
void askWhereTo(QWebEngineDownloadRequest *download)
{
    const QWebEngineView *view =
        download->page() ? QWebEngineView::forPage(download->page()) : nullptr;
    if (!view) {
        download->cancel();
        return;
    }
    const QDir folder(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
    const QPointer<QWebEngineDownloadRequest> asked = download;
    const QString file =
        QFileDialog::getSaveFileName(view->window(), WebProfiles::tr("Save the Download"),
                                     folder.filePath(download->downloadFileName()));
    if (!asked || asked->state() != QWebEngineDownloadRequest::DownloadRequested)
        return; // the page went away meanwhile
    if (file.isEmpty()) {
        asked->cancel();
        return;
    }
    const QFileInfo place(file);
    QObject::connect(asked, &QWebEngineDownloadRequest::isFinishedChanged, asked,
                     [request = asked.data(), path = place.absoluteFilePath()] {
                         if (request->state() == QWebEngineDownloadRequest::DownloadCompleted &&
                             !markAsDownload(path))
                             qWarning("web: a download could not be marked as one");
                     });
    asked->setDownloadDirectory(place.absolutePath());
    asked->setDownloadFileName(place.fileName());
    asked->accept();
}

} // namespace

WebProfiles::WebProfiles(const AppPaths &paths, QObject *parent) : QObject(parent), m_paths(paths)
{
}

WebProfiles::~WebProfiles()
{
    qDeleteAll(std::as_const(m_profiles));
}

QString WebProfiles::nameOf(const QString &agent, const QString &account)
{
    // The line break keeps the two apart: "a" of "bc" is not "ab" of "c".
    const QByteArray whose = agent.toUtf8() + '\n' + account.toUtf8();
    return QString::fromLatin1(
        QCryptographicHash::hash(whose, QCryptographicHash::Sha256).first(16).toHex());
}

QWebEngineProfile *WebProfiles::profile(const QString &agent, const QString &account,
                                        QString *error)
{
    const QString name = nameOf(agent, account);
    if (QWebEngineProfile *known = m_profiles.value(name))
        return known;

    const QString folder = m_paths.webFolder() + u'/' + name;
    const QString cache = m_paths.webCacheFolder() + u'/' + name;
    if (!ensurePrivateFolder(folder, error) || !ensurePrivateFolder(cache, error))
        return nullptr;
    if (m_profiles.isEmpty()) {
        leaveSystemFolder();
        leaveChromeFoldersAlone();
        installAccessibilityGuard();
    }
    // With the builder, as a profile that gets its folder only afterwards first makes one in the
    // system's folder for the app's data.
    QWebEngineProfile *profile =
        QWebEngineProfileBuilder()
            .setPersistentStoragePath(folder)
            .setCachePath(cache)
            .setPersistentCookiesPolicy(QWebEngineProfile::ForcePersistentCookies)
            .setPersistentPermissionsPolicy(
                QWebEngineProfile::PersistentPermissionsPolicy::StoreOnDisk)
            .createProfile(name);
    if (!profile) {
        if (error)
            *error = tr("The web folder %1 cannot be used").arg(QDir::toNativeSeparators(folder));
        return nullptr;
    }
    const QString engineAgent = profile->httpUserAgent();
    setEngineIdentity(profile, engineAgent, plainUserAgent(engineAgent));
    // A failed load shows our own message.
    profile->settings()->setAttribute(QWebEngineSettings::ErrorPageEnabled, false);
    profile->settings()->setAttribute(QWebEngineSettings::NavigateOnDropEnabled, false);
    // A page cannot start another program, such as with a claude:// link.
    profile->settings()->setUnknownUrlSchemePolicy(QWebEngineSettings::DisallowUnknownUrlSchemes);
    connect(profile, &QWebEngineProfile::downloadRequested, this, &askWhereTo);
    m_profiles.insert(name, profile);
    return profile;
}

QString plainUserAgent(const QString &userAgent)
{
    static const QRegularExpression ours(uR"(\s*QtWebEngine/\S+)"_s);
    return QString(userAgent).remove(ours).simplified();
}

} // namespace highraven
