#pragma once

#include <QDialog>

class QLabel;
class QLineEdit;
class QPushButton;

namespace highraven
{

class CollectorData;
class ColourChooser;
struct Category;

// The name and the colour of a category, new or not. The collector decides whether the name is
// free, so the dialog stays until it has answered.
class CategoryDialog : public QDialog
{
    Q_OBJECT

public:
    explicit CategoryDialog(CollectorData &collector, QWidget *parent = nullptr); // a new one
    CategoryDialog(CollectorData &collector, const Category &category, QWidget *parent = nullptr);

    QString name() const;

private:
    void build(const QString &name, const QString &colour);
    void save();

    CollectorData &m_data;
    qint64 m_id = 0;
    QLineEdit *m_name = nullptr;
    ColourChooser *m_colour = nullptr;
    QLabel *m_problem = nullptr;
    QPushButton *m_ok = nullptr;
};

} // namespace highraven
