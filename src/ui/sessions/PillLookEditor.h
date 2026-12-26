#pragma once

#include "protocol/PillLook.h"

#include <QWidget>

class QLineEdit;
class QPushButton;
class QRadioButton;

namespace highraven
{

// The look of one pill (docs/pills.md): its icon, and its full name, a short text or neither.
class PillLookEditor : public QWidget
{
    Q_OBJECT

public:
    explicit PillLookEditor(QWidget *parent = nullptr);

    void setLook(const PillLook &look);
    // What was chosen. A short text that says nothing is the full name.
    PillLook look() const;
    // Where the user begins to look for an image: the folder of the project, or empty.
    void setFolder(const QString &folder) { m_folder = folder; }

    // What the buttons do once a file or a folder was chosen.
    void useFile(const QString &path);
    void findIn(const QString &folder);

signals:
    void changed(); // by the user

private:
    void chooseIcon();
    void chooseFile();
    void chooseFolder();
    void setIcon(const QString &icon, const QByteArray &image = {});

    QString m_icon;
    QByteArray m_image; // when the icon is one
    QString m_folder;
    QPushButton *m_ownIcon = nullptr;
    QRadioButton *m_showsName = nullptr;
    QRadioButton *m_showsText = nullptr;
    QRadioButton *m_showsIcon = nullptr;
    QLineEdit *m_text = nullptr;
};

} // namespace highraven
