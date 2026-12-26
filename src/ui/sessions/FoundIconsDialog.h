// Copied from src/ui/IconPickerDialog.h of favdir (https://github.com/rrgmc/favdir), and adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/favdir.txt
#pragma once

#include <QDialog>
#include <QString>
#include <QStringList>

class QListWidget;

namespace highraven
{

// The images that were found in a folder (ui/style/IconFinder.h), the likeliest first, to choose
// one.
class FoundIconsDialog : public QDialog
{
    Q_OBJECT

public:
    // `paths` are absolute, and at least one.
    FoundIconsDialog(const QString &folder, const QStringList &paths, QWidget *parent = nullptr);

    // The absolute path of the chosen one.
    QString path() const;

private:
    QListWidget *m_list = nullptr;
};

} // namespace highraven
