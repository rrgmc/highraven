// Copied from src/ui/ActionIconDialog.h of favdir (https://github.com/rrgmc/favdir), and adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/favdir.txt
#pragma once

#include <QDialog>
#include <QString>

class QLabel;
class QLineEdit;
class QListView;
class QPushButton;

namespace highraven
{

class IconListModel;

// The icons that a pill can have (ui/style/IconLibrary.h), with a search, to choose one.
class IconPicker : public QDialog
{
    Q_OBJECT

public:
    // `current` is the ID of the icon that there is, or empty.
    explicit IconPicker(const QString &current, QWidget *parent = nullptr);

    // The ID of the chosen one.
    QString icon() const { return m_icon; }

private:
    void search(const QString &text);
    void showCurrent();

    QString m_icon;
    IconListModel *m_model = nullptr;
    QLineEdit *m_search = nullptr;
    QListView *m_list = nullptr;
    QLabel *m_title = nullptr;
    QPushButton *m_ok = nullptr;
};

} // namespace highraven
