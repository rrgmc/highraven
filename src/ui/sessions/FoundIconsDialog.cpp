// Copied from src/ui/IconPickerDialog.cpp of favdir (https://github.com/rrgmc/favdir), and adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/favdir.txt
#include "ui/sessions/FoundIconsDialog.h"

#include "dialogs/DialogParts.h"
#include "ui/style/ImageIcon.h"

#include <QDialogButtonBox>
#include <QDir>
#include <QLabel>
#include <QListWidget>
#include <QVBoxLayout>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kPreview = 40;

} // namespace

FoundIconsDialog::FoundIconsDialog(const QString &folder, const QStringList &paths, QWidget *parent)
    : QDialog(parent)
{
    setObjectName(u"foundIcons"_s);
    setWindowTitle(tr("Icons in the Folder"));
    auto *intro = dialogs::makeText(
        this, u"intro"_s,
        tr("Images in this folder that look like its icon, the likeliest first:"));
    m_list = new QListWidget(this);
    m_list->setObjectName(u"icons"_s);
    m_list->setAccessibleName(tr("Icons"));
    m_list->setIconSize(QSize(kPreview, kPreview));
    m_list->setUniformItemSizes(true);
    const QDir dir(folder);
    for (const QString &path : paths) {
        QImage preview = imageicon::read(path, qRound(kPreview * devicePixelRatioF()));
        preview.setDevicePixelRatio(devicePixelRatioF());
        auto *item =
            new QListWidgetItem(QIcon(QPixmap::fromImage(preview)),
                                QDir::toNativeSeparators(dir.relativeFilePath(path)), m_list);
        item->setData(Qt::UserRole, path);
    }
    m_list->setCurrentRow(0);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(m_list, &QListWidget::itemDoubleClicked, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(intro);
    layout->addWidget(m_list, 1);
    layout->addWidget(buttons);
    resize(520, 420);
}

QString FoundIconsDialog::path() const
{
    const QListWidgetItem *item = m_list->currentItem();
    return item ? item->data(Qt::UserRole).toString() : QString();
}

} // namespace highraven
