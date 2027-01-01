#pragma once

#include "secure/PinnedClient.h"

#include <QDialog>
#include <QPointer>

class QLabel;
class QLineEdit;
class QPushButton;

namespace mirante
{
class ColorChooser;
} // namespace mirante

namespace highraven
{

struct Category;

// The name and the color of a category, new or not. The collector decides whether the name is
// free, so the dialog stays until it has answered.
class CategoryDialog : public QDialog
{
    Q_OBJECT

public:
    // One without an ID is new. `client` may go first.
    CategoryDialog(PinnedClient *client, const Category &category, QWidget *parent = nullptr);
    ~CategoryDialog() override;

    QString name() const;

private:
    void save();
    void failed(const QString &problem);

    const QPointer<PinnedClient> m_client;
    const qint64 m_id;
    QLineEdit *m_name = nullptr;
    mirante::ColorChooser *m_color = nullptr;
    QLabel *m_problem = nullptr;
    QPushButton *m_ok = nullptr;
};

} // namespace highraven
