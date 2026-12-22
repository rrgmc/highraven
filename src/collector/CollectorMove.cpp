#include "collector/CollectorMove.h"

#include "platform/core/PrivateFiles.h"
#include "secure/CollectorIdentity.h"
#include "secure/LocalPairing.h"

#include <QDir>
#include <QFile>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

const QString kDatabase = u"/collector.db"_s;

// What makes it this collector. The -wal file is there only after a crash, and then holds the last
// of its events.
const QStringList kFiles{u"/identity.pem"_s, u"/config.json"_s, kDatabase, kDatabase + u"-wal"_s};

QString native(const QString &path)
{
    return QDir::toNativeSeparators(path);
}

} // namespace

CollectorMove::CollectorMove(const AppPaths &from)
    : m_folder(from.dataFolder(App::Collector)), m_lock(from, App::Collector)
{
}

std::unique_ptr<CollectorMove> CollectorMove::prepare(const AppPaths &from, QString *error)
{
    std::unique_ptr<CollectorMove> move(new CollectorMove(from));
    const QString &folder = move->m_folder;
    if (!QFile::exists(folder + kDatabase) || !QFile::exists(CollectorIdentity::fileIn(folder))) {
        *error = u"there is no collector in %1"_s.arg(native(folder));
        return nullptr;
    }
    // Taking its lock would make it private to whoever runs this, and shut its user out.
    if (!isPrivate(folder) && !claimRestored(folder)) {
        *error = u"%1 belongs to another user. Run this as that user"_s.arg(native(folder));
        return nullptr;
    }
    switch (move->m_lock.take()) {
    case InstanceLock::Result::Taken:
        return move;
    case InstanceLock::Result::AlreadyRunning:
        *error = u"the collector in %1 runs. Stop it first"_s.arg(native(folder));
        return nullptr;
    case InstanceLock::Result::Failed:
        break;
    }
    *error = move->m_lock.errorString();
    return nullptr;
}

bool CollectorMove::copyTo(const AppPaths &to, QString *error)
{
    const QString folder = to.dataFolder(App::Collector);
    if (!ensurePrivateFolder(folder, error))
        return false;
    if (QFile::exists(folder + kDatabase)) {
        *error = u"there is a collector in %1 already"_s.arg(native(folder));
        return false;
    }
    for (const QString &name : kFiles) {
        QFile file(m_folder + name);
        if (!file.exists())
            continue;
        const QString copy = folder + name;
        // Only the database makes a collector, so these can be left from one that never started.
        QFile::remove(copy);
        m_copies.append(copy);
        if (!file.copy(copy)) {
            *error = u"%1: %2"_s.arg(native(copy), file.errorString());
            takeBack();
            return false;
        }
        if (!makePrivate(copy, error)) {
            takeBack();
            return false;
        }
    }
    return true;
}

void CollectorMove::takeBack()
{
    for (const QString &copy : std::as_const(m_copies))
        QFile::remove(copy);
    m_copies.clear();
}

QString CollectorMove::setAside(QString *error)
{
    QString aside = m_folder + u"/moved"_s;
    for (int number = 2; QFile::exists(aside); ++number)
        aside = u"%1/moved-%2"_s.arg(m_folder).arg(number);
    // As private as the folder it is in, and for the same user.
    if (!QDir().mkpath(aside)) {
        *error = u"%1 cannot be made"_s.arg(native(aside));
        return {};
    }
    // It says where the old one listened, and is of no use any more.
    QFile::remove(LocalPairing::fileIn(m_folder));
    for (const QString &name : kFiles) {
        QFile file(m_folder + name);
        if (file.exists() && !file.rename(aside + name)) {
            *error = u"%1: %2"_s.arg(native(m_folder + name), file.errorString());
            return {};
        }
    }
    return aside;
}

} // namespace highraven
