#include "dialogs/CategoryDialog.h"

#include "dialogs/DialogParts.h"
#include "mirante/look/ColorChooser.h"
#include "protocol/Category.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

CategoryDialog::CategoryDialog(PinnedClient *client, const Category &category, QWidget *parent)
    : QDialog(parent), m_client(client), m_id(category.id)
{
    setObjectName(u"categoryDialog"_s);
    setWindowTitle(m_id == 0 ? tr("New category") : tr("Edit category"));
    m_name = new QLineEdit(category.name, this);
    m_name->setMinimumWidth(260);
    m_name->selectAll();
    m_color = new mirante::ColorChooser(this);
    m_color->setColor(m_id == 0 ? u"#3b82f6"_s : category.color);
    m_problem = dialogs::makeText(this, u"problem"_s);
    m_problem->hide();
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_ok = buttons->button(QDialogButtonBox::Ok);

    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->addRow(tr("&Name:"), m_name);
    form->addRow(tr("Color:"), m_color);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(m_problem);
    layout->addWidget(buttons);

    const auto check = [this] { m_ok->setEnabled(!this->name().isEmpty()); };
    check();
    connect(m_name, &QLineEdit::textChanged, this, check);
    connect(buttons, &QDialogButtonBox::accepted, this, &CategoryDialog::save);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

CategoryDialog::~CategoryDialog()
{
    if (m_client)
        m_client->stopTelling(this);
}

QString CategoryDialog::name() const
{
    return m_name->text().trimmed();
}

void CategoryDialog::save()
{
    m_ok->setEnabled(false);
    if (!m_client) {
        failed(tr("This computer does not know that collector any more."));
        return;
    }
    const QJsonObject body{{"name"_L1, name()}, {"colour"_L1, m_color->color()}};
    PinnedReply *reply =
        m_id == 0 ? m_client->send("POST", "/categories", body, 10s)
                  : m_client->send("PATCH", "/categories/" + QByteArray::number(m_id), body, 10s);
    connect(reply, &PinnedReply::finished, this, [this](const PinnedAnswer &answer) {
        if (answer.result != PinnedAnswer::Result::Answered)
            failed(tr("The collector does not answer."));
        else if (answer.status >= 300)
            failed(answer.json()
                       .value_or(QJsonObject())
                       .value("message"_L1)
                       .toString(tr("The collector refused it.")));
        else
            accept();
    });
}

void CategoryDialog::failed(const QString &problem)
{
    m_problem->setText(problem);
    m_problem->show();
    m_ok->setEnabled(!name().isEmpty());
    dialogs::fit(this);
}

} // namespace highraven
