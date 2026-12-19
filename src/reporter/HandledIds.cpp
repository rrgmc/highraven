#include "reporter/HandledIds.h"

#include "platform/core/AppPaths.h"
#include "platform/core/PrivateWrite.h"
#include "reporter/HandOver.h"
#include "reporter/Log.h"

namespace highraven
{

HandledIds::HandledIds(const AppPaths &paths, int limit)
    : m_file(paths.dataFolder(App::Reporter) + QStringLiteral("/handled-ids")), m_limit(limit)
{
    if (m_file.open(QIODevice::ReadOnly)) {
        while (!m_file.atEnd()) {
            const QString id = QString::fromLatin1(m_file.readLine()).trimmed();
            if (isEventId(id) && !contains(id)) // not a line cut by a crash
                remember(id);
        }
        m_file.close();
    }
}

void HandledIds::add(const QString &id)
{
    if (contains(id))
        return;
    remember(id);
    // The first time too, which leaves out what the file held beyond the limit.
    if (!m_file.isOpen() || m_lines >= 2 * m_limit) {
        rewrite();
        return;
    }
    ++m_lines;
    m_file.write(id.toLatin1() + '\n');
}

void HandledIds::remember(const QString &id)
{
    m_known.insert(id);
    m_order.enqueue(id);
    if (m_order.size() > m_limit)
        m_known.remove(m_order.dequeue());
}

// Leaves only the ones still known, and opens the file to add to it.
void HandledIds::rewrite()
{
    m_file.close();
    QByteArray text;
    for (const QString &id : std::as_const(m_order))
        text += id.toLatin1() + '\n';
    m_lines = static_cast<int>(m_order.size());
    QString error;
    if (!writePrivateFile(m_file.fileName(), text, &error) ||
        !m_file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Unbuffered))
        qCWarning(reporterLog) << "The handled events cannot be written down:" << error
                               << m_file.errorString();
}

} // namespace highraven
