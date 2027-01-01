#pragma once

#include <QDialog>

class QLineEdit;

namespace highraven
{

class ColorChooser;
class DashboardStore;

// The name and the color of a dashboard.
class DashboardDialog : public QDialog
{
    Q_OBJECT

public:
    DashboardDialog(const QString &name, const QString &color, QWidget *parent = nullptr);

    QString name() const; // never empty once accepted
    QString color() const;

    // Asks for both, and stores them.
    static void edit(DashboardStore &store, const QString &dashboard, QWidget *parent);

private:
    QLineEdit *m_name = nullptr;
    ColorChooser *m_color = nullptr;
};

} // namespace highraven
