#pragma once

#include <QDialog>

class QLineEdit;

namespace highraven
{

class ColourChooser;
class DashboardStore;

// The name and the colour of a dashboard.
class DashboardDialog : public QDialog
{
    Q_OBJECT

public:
    DashboardDialog(const QString &name, const QString &colour, QWidget *parent = nullptr);

    QString name() const; // never empty once accepted
    QString colour() const;

    // Asks for both, and stores them.
    static void edit(DashboardStore &store, const QString &dashboard, QWidget *parent);

private:
    QLineEdit *m_name = nullptr;
    ColourChooser *m_colour = nullptr;
};

} // namespace highraven
