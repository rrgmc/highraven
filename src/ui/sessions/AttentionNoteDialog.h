#pragma once

#include "ui/data/CollectorData.h"

#include <QDialog>

class QLineEdit;

namespace highraven
{

// My note on why sessions have their level of attention: one line (docs/design.md,
// "Setting a session aside").
class AttentionNoteDialog : public QDialog
{
    Q_OBJECT

public:
    // `isMixed`: they have several notes, and one written here is for all of them.
    AttentionNoteDialog(const QString &note, bool isMixed, QWidget *parent = nullptr);

    QString note() const;

    // Asks for the note of these sessions, and stores it. Each keeps its level.
    static void edit(CollectorData &data, const QList<SessionPointer> &sessions, QWidget *parent);

private:
    QLineEdit *m_note = nullptr;
};

} // namespace highraven
