#include "ui/dashboard/DashboardFiles.h"

#include "ui/dashboard/DashboardStore.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QJsonDocument>
#include <QMessageBox>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

namespace highraven::dashboardfiles
{

namespace
{

constexpr qint64 largestFile = 16LL * 1024 * 1024;

QString tr(const char *text)
{
    return QCoreApplication::translate("DashboardFiles", text);
}

QString filter()
{
    return tr("Dashboards (*.json)");
}

QString documents()
{
    return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
}

// The error can quote the file, so it is never taken for markup.
void warn(QWidget *parent, const QString &title, const QString &text)
{
    QMessageBox box(QMessageBox::Warning, title, text, QMessageBox::Ok, parent);
    box.setTextFormat(Qt::PlainText);
    box.exec();
}

} // namespace

bool write(const DashboardStore &store, const QString &dashboard, const QString &file,
           QString *error)
{
    const Dashboard *found = store.find(dashboard);
    if (!found)
        return false;
    const QByteArray json = QJsonDocument(dashboardToJson(*found)).toJson();
    QSaveFile target(file);
    if (target.open(QIODevice::WriteOnly) && target.write(json) == json.size() && target.commit())
        return true;
    *error = target.errorString();
    return false;
}

QString read(DashboardStore &store, const QString &file, QString *error)
{
    QFile source(file);
    if (!source.open(QIODevice::ReadOnly)) {
        *error = source.errorString();
        return {};
    }
    // Not by its size, which a file may not tell, such as a pipe.
    const QByteArray json = source.read(largestFile + 1);
    if (json.size() > largestFile) {
        *error = tr("It is too large to be a dashboard.");
        return {};
    }
    const std::optional<Dashboard> dashboard = dashboardFromJson(json, error);
    return dashboard ? store.add(withNewIds(*dashboard)) : QString();
}

void exportTo(const DashboardStore &store, const QString &dashboard, QWidget *parent)
{
    const Dashboard *found = store.find(dashboard);
    if (!found)
        return;
    QString name = found->name;
    static const QRegularExpression unsafe(QStringLiteral("[\\\\/:*?\"<>|\\x00-\\x1f]"));
    name.replace(unsafe, QStringLiteral("_"));
    const QString file = QFileDialog::getSaveFileName(
        parent, tr("Export dashboard"), QDir(documents()).filePath(name + QStringLiteral(".json")),
        filter());
    QString error;
    if (!file.isEmpty() && !write(store, dashboard, file, &error))
        warn(parent, tr("Export dashboard"),
             tr("The dashboard could not be exported: %1").arg(error));
}

QString importFrom(DashboardStore &store, QWidget *parent)
{
    const QString file =
        QFileDialog::getOpenFileName(parent, tr("Import dashboard"), documents(), filter());
    if (file.isEmpty())
        return {};
    QString error;
    const QString id = read(store, file, &error);
    if (id.isEmpty())
        warn(parent, tr("Import dashboard"), tr("The file could not be imported: %1").arg(error));
    return id;
}

} // namespace highraven::dashboardfiles
