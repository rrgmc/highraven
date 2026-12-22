#include "platform/core/PrivateWrite.h"

#include <QFile>
#include <QSaveFile>
#include <QThread>

namespace highraven
{

bool writePrivateFile(const QString &path, const QByteArray &data, QString *error)
{
    QString reason;
    for (int attempt = 0; attempt < 25; ++attempt) {
        if (attempt > 0)
            QThread::msleep(20);
        QSaveFile file(path);
        if (file.open(QIODevice::WriteOnly)) {
            // On Windows the folder's access list does this.
            file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
            if (file.write(data) == data.size() && file.commit())
                return true;
        }
        reason = file.errorString();
    }
    if (error)
        *error = QStringLiteral("%1: %2").arg(path, reason);
    return false;
}

} // namespace highraven
