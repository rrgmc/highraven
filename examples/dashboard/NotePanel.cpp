#include "NotePanel.h"

#include "ExampleIcons.h"

#include <QCoreApplication>
#include <QPlainTextEdit>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace example
{

namespace
{

const QString textKey = QStringLiteral("text");

} // namespace

QString NotePanelType::id() const
{
    return QStringLiteral("note"); // in the files, so it never changes
}

QString NotePanelType::name() const
{
    return QCoreApplication::translate("NotePanelType", "Note");
}

QString NotePanelType::description() const
{
    return QCoreApplication::translate("NotePanelType", "A text of your own");
}

QIcon NotePanelType::icon() const
{
    return noteIcon();
}

highraven::PanelWidget *NotePanelType::createWidget(QWidget *parent) const
{
    return new NotePanel(parent);
}

NotePanel::NotePanel(QWidget *parent) : PanelWidget(parent), m_text(new QPlainTextEdit(this))
{
    m_text->setFrameShape(QFrame::NoFrame); // the cell has a border
    m_text->setPlaceholderText(tr("Write something"));
    m_text->setTabChangesFocus(true);
    setFocusProxy(m_text);
    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 0);
    column->addWidget(m_text);
    connect(m_text, &QPlainTextEdit::textChanged, this, &NotePanel::textChanged);
}

void NotePanel::setSettings(const QJsonObject &settings)
{
    m_settings = settings;
    const QString text = settings.value(textKey).toString();
    if (text == m_text->toPlainText())
        return;                           // the cursor stays
    const QSignalBlocker blocker(m_text); // it is no change of the user
    m_text->setPlainText(text);           // never as HTML, whatever the file has
}

void NotePanel::textChanged()
{
    m_settings.insert(textKey, m_text->toPlainText());
    emit settingsChanged(); // the library saves settings() a moment later
}

} // namespace example
