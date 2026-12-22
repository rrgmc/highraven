#include "platform/core/OldNames.h"

#include "platform/core/AppPaths.h"
#include "platform/core/Autostart.h"
#include "platform/core/InstanceLock.h"
#include "platform/core/PrivateWrite.h"
#include "platform/core/Programs.h"
#include "platform/core/SystemChanges.h"

#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QThread>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// An old version that was told to stop takes some seconds for the events in hand.
constexpr int kWaitMs = 15000;
constexpr unsigned long kPauseMs = 100;

const QString kOldName = u"reporter"_s;

QString renewalFile(const AppPaths &paths)
{
    return paths.dataFolder(App::Watcher) + u"/renew-hooks"_s;
}

} // namespace

bool moveOldFolders(const AppPaths &paths, QString *error)
{
    const QString old = paths.root() + u'/' + kOldName;
    const QString now = paths.dataFolder(App::Watcher);
    const auto isToMove = [&] { return QFileInfo(old).isDir() && !QFileInfo::exists(now); };
    if (!isToMove())
        return true;
    const QDeadlineTimer deadline(kWaitMs);
    while (true) {
        InstanceLock lock(old);
        const InstanceLock::Result result = lock.take();
        lock.release(); // Windows moves no folder with an open file
        if (result != InstanceLock::Result::AlreadyRunning && QDir().rename(old, now))
            break;
        if (!isToMove()) // another program of ours was faster
            return true;
        if (deadline.hasExpired()) {
            if (error)
                *error = (result == InstanceLock::Result::AlreadyRunning
                              ? u"High Raven Reporter, the version before this one, still runs. "
                                "Stop it, and start this one again"_s
                              : u"cannot rename %1 to %2"_s.arg(QDir::toNativeSeparators(old),
                                                                QDir::toNativeSeparators(now)));
            return false;
        }
        QThread::msleep(kPauseMs);
    }
    writePrivateFile(renewalFile(paths), QByteArray(), nullptr);
    // Nothing is lost when this one stays.
    const QString cache = paths.cacheFolder(App::Watcher);
    if (!QFileInfo::exists(cache))
        QDir().rename(QFileInfo(cache).path() + u'/' + kOldName, cache);
    return true;
}

bool needsRenewal(const AppPaths &paths)
{
    return QFileInfo::exists(renewalFile(paths));
}

void renewed(const AppPaths &paths)
{
    QFile::remove(renewalFile(paths));
}

std::unique_ptr<Autostart> oldSignIn(const AppPaths &paths)
{
    return maySetUpSystem(paths)
               ? makeAutostart({u"com.rangelreale.highraven.reporter"_s, u"High Raven Reporter"_s,
                                programFile(u"highraven-reporter-tray"_s)})
               : nullptr;
}

bool moveSignIn(Autostart &old, Autostart &now, QString *error)
{
    const Autostart::State before = old.state();
    if (before == Autostart::State::Off)
        return true;
    if (before != Autostart::State::Refused && now.state() != Autostart::State::On &&
        now.state() != Autostart::State::Refused && !now.setOn(true, error))
        return false;
    return old.setOn(false, error);
}

} // namespace highraven
