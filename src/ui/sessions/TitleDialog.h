#pragma once

#include "ui/data/CollectorData.h"

#include <QDialog>

class QLineEdit;

namespace highraven
{

// The title that I give a session in High Raven alone (docs/design.md, "Renaming a session").
class TitleDialog : public QDialog
{
    Q_OBJECT

public:
    explicit TitleDialog(const Session &session, QWidget *parent = nullptr);

    // Empty for the agent's own title.
    QString title() const;

    // Asks for the session's title, and stores it.
    static void edit(CollectorData &data, const SessionPointer &session, QWidget *parent);

private:
    QLineEdit *m_title = nullptr;
};

} // namespace highraven
