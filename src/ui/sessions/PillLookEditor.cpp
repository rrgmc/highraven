#include "ui/sessions/PillLookEditor.h"

#include "ui/sessions/FoundIconsDialog.h"
#include "ui/sessions/IconPicker.h"
#include "ui/style/IconFinder.h"
#include "ui/style/IconLibrary.h"
#include "ui/style/ImageIcon.h"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

namespace highraven
{

using namespace Qt::StringLiterals;

PillLookEditor::PillLookEditor(QWidget *parent) : QWidget(parent)
{
    setObjectName(u"pillLookEditor"_s);
    auto *choose = new QPushButton(tr("&Choose…"), this);
    choose->setObjectName(u"choose"_s);
    choose->setAutoDefault(false);
    auto *file = new QPushButton(tr("Image &File…"), this);
    file->setObjectName(u"file"_s);
    file->setAutoDefault(false);
    file->setToolTip(tr("Takes any image as the icon"));
    auto *folder = new QPushButton(tr("F&ind in Folder…"), this);
    folder->setObjectName(u"folder"_s);
    folder->setAutoDefault(false);
    folder->setToolTip(tr("Looks in a folder for images named like an icon or a logo"));
    m_ownIcon = new QPushButton(tr("Use &Default"), this);
    m_ownIcon->setObjectName(u"ownIcon"_s);
    m_ownIcon->setAutoDefault(false);
    auto *icons = new QHBoxLayout;
    icons->addWidget(choose);
    icons->addWidget(file);
    icons->addWidget(folder);
    icons->addWidget(m_ownIcon);
    icons->addStretch(1);

    m_showsName = new QRadioButton(tr("Full &name"), this);
    m_showsName->setObjectName(u"showsName"_s);
    m_showsText = new QRadioButton(tr("&Short text:"), this);
    m_showsText->setObjectName(u"showsText"_s);
    m_showsIcon = new QRadioButton(tr("Icon &only"), this);
    m_showsIcon->setObjectName(u"showsIcon"_s);
    m_text = new QLineEdit(this);
    m_text->setObjectName(u"text"_s);
    m_text->setAccessibleName(tr("Short text"));
    m_text->setMaxLength(PillLook::kMostText);
    auto *text = new QHBoxLayout;
    text->addWidget(m_showsText);
    text->addWidget(m_text, 1);
    auto *shows = new QVBoxLayout;
    shows->addWidget(m_showsName);
    shows->addLayout(text);
    shows->addWidget(m_showsIcon);

    auto *form = new QFormLayout(this);
    form->setContentsMargins({});
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->addRow(tr("Icon:"), icons);
    form->addRow(tr("Shows:"), shows);

    connect(choose, &QPushButton::clicked, this, &PillLookEditor::chooseIcon);
    connect(file, &QPushButton::clicked, this, &PillLookEditor::chooseFile);
    connect(folder, &QPushButton::clicked, this, &PillLookEditor::chooseFolder);
    connect(m_ownIcon, &QPushButton::clicked, this, [this] { setIcon({}); });
    // Not toggled(), which setLook() sends too.
    for (const QRadioButton *button : {m_showsName, m_showsText, m_showsIcon})
        connect(button, &QRadioButton::clicked, this, &PillLookEditor::changed);
    connect(m_showsText, &QRadioButton::clicked, m_text, qOverload<>(&QWidget::setFocus));
    // Writing one means it.
    connect(m_text, &QLineEdit::textEdited, this, [this] {
        m_showsText->setChecked(true);
        emit changed();
    });
    setLook({});
}

void PillLookEditor::setLook(const PillLook &look)
{
    m_icon = look.icon;
    m_image = look.image;
    m_ownIcon->setEnabled(!m_icon.isEmpty());
    if (m_text->text() != look.text)
        m_text->setText(look.text);
    (look.shows == PillLook::Shows::Text   ? m_showsText
     : look.shows == PillLook::Shows::Icon ? m_showsIcon
                                           : m_showsName)
        ->setChecked(true);
}

PillLook PillLookEditor::look() const
{
    const QString text = m_text->text().simplified(); // as the collector keeps it
    const PillLook look{m_icon,
                        m_showsText->isChecked() && !text.isEmpty() ? PillLook::Shows::Text
                        : m_showsIcon->isChecked()                  ? PillLook::Shows::Icon
                                                                    : PillLook::Shows::Name,
                        text, m_image};
    return look.isPlain() ? PillLook() : look;
}

void PillLookEditor::chooseIcon()
{
    auto *picker = new IconPicker(m_icon, this);
    picker->setAttribute(Qt::WA_DeleteOnClose);
    connect(picker, &QDialog::accepted, this, [this, picker] { setIcon(picker->icon()); });
    picker->open();
}

void PillLookEditor::chooseFile()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Choose an Image"), m_folder,
                                                      imageicon::fileFilter());
    if (!path.isEmpty())
        useFile(path);
}

void PillLookEditor::useFile(const QString &path)
{
    const QByteArray image = imageicon::toPng(path);
    if (image.isEmpty()) {
        QMessageBox::warning(this, tr("Choose an Image"),
                             tr("High Raven cannot use %1 as an icon.")
                                 .arg(QDir::toNativeSeparators(QFileInfo(path).fileName())));
        return;
    }
    const QString id = PillLook::imageId(image);
    iconlibrary::addImage(id, image); // so that the pill shows it at once
    setIcon(id, image);
}

void PillLookEditor::chooseFolder()
{
    const QString folder =
        QFileDialog::getExistingDirectory(this, tr("Find an Icon in a Folder"), m_folder);
    if (!folder.isEmpty())
        findIn(folder);
}

void PillLookEditor::findIn(const QString &folder)
{
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    const QStringList found = iconfinder::find(folder);
    QGuiApplication::restoreOverrideCursor();
    if (found.isEmpty()) {
        QMessageBox::information(this, tr("Find an Icon in a Folder"),
                                 tr("No image in this folder looks like an icon. "
                                    "\"Image File…\" takes any image."));
        return;
    }
    auto *dialog = new FoundIconsDialog(folder, found, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::accepted, this, [this, dialog] { useFile(dialog->path()); });
    dialog->open();
}

void PillLookEditor::setIcon(const QString &icon, const QByteArray &image)
{
    m_icon = icon;
    m_image = image;
    m_ownIcon->setEnabled(!m_icon.isEmpty());
    emit changed();
}

} // namespace highraven
