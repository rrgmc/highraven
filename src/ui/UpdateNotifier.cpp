#include "ui/UpdateNotifier.h"

#include "platform/core/PrivateFiles.h"

#include <highraven/Version.h>

#include <QDesktopServices>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QWidget>

#include <array>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;
namespace uc = shared::update_check;

namespace
{

const QString LastCheckKey = u"lastCheck"_s;
const QString SkippedKey = u"skippedVersion"_s;

QJsonObject read(const QString &file)
{
    QFile input(file);
    return input.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(input.readAll()).object()
                                           : QJsonObject();
}

// Losing it costs one more check, or one more notice.
void write(const QString &file, const QString &key, const QString &value)
{
    QString error;
    if (!ensurePrivateFolder(QFileInfo(file).path(), &error)) {
        qWarning("updates: %s", qPrintable(error));
        return;
    }
    QJsonObject json = read(file);
    json.insert(key, value);
    const QByteArray data = QJsonDocument(json).toJson();
    QSaveFile output(file);
    if (!output.open(QIODevice::WriteOnly) || output.write(data) != data.size() || !output.commit())
        qWarning("updates: %s", qPrintable(output.errorString()));
}

} // namespace

UpdateNotifier::UpdateNotifier(Options options, QWidget *window, QObject *parent)
    : QObject(parent), m_options(std::move(options)), m_window(window)
{
    uc::Checker::Options checker;
    checker.appName = u"highraven"_s;
    checker.currentVersion = QString::fromLatin1(kVersion);
    checker.manifestUrl = m_options.manifest;
    checker.platform = m_options.platform;
    m_checker = new uc::Checker(std::move(checker), this);
    connect(m_checker, &uc::Checker::finished, this, &UpdateNotifier::finished);
    m_timer.setInterval(m_options.interval);
    connect(&m_timer, &QTimer::timeout, this, [this] { check(uc::Trigger::Automatic); });
    m_window->installEventFilter(this);
}

QUrl UpdateNotifier::manifestUrl()
{
    const QString other = qEnvironmentVariable("HIGHRAVEN_UPDATE_URL");
    return other.isEmpty() ? uc::manifestUrl(u"rrgmc", u"highraven")
                           : QUrl::fromUserInput(other, QDir::currentPath(), QUrl::AssumeLocalFile);
}

// As the Android app does it (updates/Release.kt). QTextDocument would lose the marks of the lists.
QString UpdateNotifier::plainNotes(const QString &markdown)
{
    static const std::array<std::pair<QRegularExpression, QString>, 5> marks{{
        {QRegularExpression(u"^ {0,3}#{1,6} +"_s, QRegularExpression::MultilineOption), {}},
        {QRegularExpression(u"^( *)[-*+] +"_s, QRegularExpression::MultilineOption), u"\\1• "_s},
        {QRegularExpression(u"!?\\[([^\\]]*)\\]\\([^)]*\\)"_s), u"\\1"_s},
        {QRegularExpression(u"\\*\\*([^*]+)\\*\\*"_s), u"\\1"_s},
        {QRegularExpression(u"`([^`]*)`"_s), u"\\1"_s},
    }};
    QString text = markdown;
    text.replace("\r\n"_L1, "\n"_L1);
    for (const auto &[mark, by] : marks)
        text.replace(mark, by);
    return text.trimmed();
}

void UpdateNotifier::start()
{
    QTimer::singleShot(m_options.delay, this, [this] { check(uc::Trigger::Automatic); });
    m_timer.start();
}

void UpdateNotifier::checkNow()
{
    // An automatic one may be about to find out that it is not due, which answers nothing.
    if (m_checker->isRunning())
        m_askNext = !m_isAsked;
    else
        check(uc::Trigger::Manual);
}

void UpdateNotifier::check(uc::Trigger trigger)
{
    if (m_checker->isRunning())
        return;
    m_isAsked = trigger == uc::Trigger::Manual;
    const QJsonObject json = read(m_options.file);
    m_checker->check({m_options.isOn(),
                      QDateTime::fromString(json.value(LastCheckKey).toString(), Qt::ISODate),
                      json.value(SkippedKey).toString()},
                     trigger);
}

void UpdateNotifier::finished(const uc::Result &result)
{
    const bool wasAsked = std::exchange(m_isAsked, false);
    const bool wasRead = result.outcome == uc::Result::Outcome::UpdateAvailable ||
                         result.outcome == uc::Result::Outcome::UpToDate;
    // Not after a failure: a computer without a network tries again at the next look.
    if (wasRead)
        write(m_options.file, LastCheckKey, result.state.lastCheck.toString(Qt::ISODate));
    if (std::exchange(m_askNext, false)) {
        check(uc::Trigger::Manual);
        return;
    }
    if (result.update) {
        m_pending = result.update;
        if (canShow())
            showUpdate(*std::exchange(m_pending, std::nullopt));
        return;
    }
    if (!wasAsked)
        return;
    if (wasRead)
        showAnswer(false, tr("High Raven %1 is the latest version.").arg(QLatin1String(kVersion)));
    else
        showAnswer(true, tr("High Raven could not check for updates: %1").arg(result.error));
}

bool UpdateNotifier::canShow() const
{
    return m_window->isVisible() && !m_window->isMinimized();
}

void UpdateNotifier::put(QMessageBox *box)
{
    if (m_box)
        m_box->close();
    m_box = box;
    // Not modal: the user can go on, and answer later.
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setWindowModality(Qt::NonModal);
    box->setTextFormat(Qt::PlainText);
    box->show();
}

void UpdateNotifier::showAnswer(bool isWarning, const QString &text)
{
    auto *box = new QMessageBox(isWarning ? QMessageBox::Warning : QMessageBox::Information,
                                tr("Check for Updates"), text, QMessageBox::Ok, m_window);
    box->setObjectName(u"updateAnswer"_s);
    m_shown.clear();
    put(box);
}

void UpdateNotifier::showUpdate(const uc::Update &update)
{
    // Left open for more than a day.
    if (m_box && m_shown == update.version) {
        m_box->raise();
        return;
    }
    auto *box = new QMessageBox(m_window);
    box->setObjectName(u"updateNotice"_s);
    box->setIcon(QMessageBox::Information);
    box->setWindowTitle(tr("Update Available"));
    box->setText(tr("High Raven %1 is available. You have %2.")
                     .arg(update.version, QLatin1String(kVersion)));
    box->setInformativeText(update.asset ? tr("Download the new version now?")
                                         : tr("Open the page of the release now?"));
    if (const QString notes = plainNotes(update.notes); !notes.isEmpty())
        box->setDetailedText(notes);
    QPushButton *download =
        box->addButton(update.asset ? tr("&Download") : tr("&Open"), QMessageBox::AcceptRole);
    download->setObjectName(u"updateDownload"_s);
    QPushButton *skip = box->addButton(tr("&Skip This Version"), QMessageBox::DestructiveRole);
    skip->setObjectName(u"updateSkip"_s);
    QPushButton *later = box->addButton(tr("&Later"), QMessageBox::RejectRole);
    later->setObjectName(u"updateLater"_s);
    box->setDefaultButton(download);
    box->setEscapeButton(later);

    connect(box, &QMessageBox::buttonClicked, this,
            [this, download, skip, version = update.version,
             url = update.asset ? update.asset->url : update.url](const QAbstractButton *button) {
                if (button == skip)
                    write(m_options.file, SkippedKey, version);
                else if (button == download && m_options.openUrl)
                    m_options.openUrl(url);
                else if (button == download)
                    QDesktopServices::openUrl(url);
            });
    m_shown = update.version;
    put(box);
}

bool UpdateNotifier::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_window && m_pending &&
        (event->type() == QEvent::Show || event->type() == QEvent::WindowStateChange)) {
        // Once the window has finished showing, so that the notice opens on top of it.
        QTimer::singleShot(0, this, [this] {
            if (m_pending && canShow())
                showUpdate(*std::exchange(m_pending, std::nullopt));
        });
    }
    return QObject::eventFilter(watched, event);
}

} // namespace highraven
