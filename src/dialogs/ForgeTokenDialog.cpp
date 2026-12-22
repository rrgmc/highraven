#include "dialogs/ForgeTokenDialog.h"

#include "dialogs/DialogParts.h"
#include "paired/HostPort.h"
#include "protocol/Json.h"

#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QShowEvent>
#include <QUrl>
#include <QVBoxLayout>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

const QString kGitHub = u"github"_s;
const QString kGitLab = u"gitlab"_s;

QString usualHost(const QString &kind)
{
    return kind == kGitLab ? u"gitlab.com"_s : u"github.com"_s;
}

} // namespace

ForgeTokenDialog::ForgeTokenDialog(PinnedClient *client, const ForgeToken &token,
                                   const QList<ForgeToken> &all, QWidget *parent)
    : QDialog(parent), m_client(client), m_before(token), m_all(all)
{
    const bool isNew = token.id.isEmpty();
    setObjectName(u"forgeTokenDialog"_s);
    setWindowTitle(isNew ? tr("Add a token") : tr("Edit the token"));
    m_kind = new QComboBox(this);
    m_kind->setObjectName(u"kind"_s);
    m_kind->addItem(u"GitHub"_s, kGitHub);
    m_kind->addItem(u"GitLab"_s, kGitLab);
    m_kind->setCurrentIndex(token.kind == kGitLab ? 1 : 0);
    const auto field = [this](const QString &name, const QString &text, const QString &hint) {
        auto *edit = new QLineEdit(text, this);
        edit->setObjectName(name);
        edit->setPlaceholderText(hint);
        return edit;
    };
    m_host = field(u"host"_s, isNew ? usualHost(kGitHub) : token.host, {});
    m_owners = field(u"owners"_s, token.owners.join(", "_L1), tr("all that have no other token"));
    m_owners->setToolTip(tr("Organizations, users or groups, with commas between them, such as "
                            "example-org or team/platform."));
    m_token = field(u"token"_s, {}, isNew ? QString() : tr("as it is"));
    m_token->setEchoMode(QLineEdit::Password);
    m_api = field(u"api"_s, token.api, tr("the usual one"));
    m_api->setToolTip(tr("Only for a server whose API is at an unusual address, such as "
                         "https://gitlab.example/api/v4."));
    m_rights = dialogs::makeText(this, u"rights"_s);
    auto *create = new QPushButton(tr("Create One in the Browser"), this);
    create->setObjectName(u"createToken"_s);
    create->setAutoDefault(false);
    m_problem = dialogs::makeText(this, u"problem"_s);
    m_problem->hide();

    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->addRow(tr("&Service:"), m_kind);
    form->addRow(tr("&Host:"), m_host);
    form->addRow(tr("&Owners:"), m_owners);
    form->addRow(tr("&Token:"), m_token);
    form->addRow(tr("&API address:"), m_api);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    buttons->addButton(create, QDialogButtonBox::ActionRole);
    m_save = buttons->button(QDialogButtonBox::Save);
    m_save->setObjectName(u"save"_s);
    m_save->setDefault(true);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(m_rights);
    layout->addWidget(m_problem);
    layout->addStretch(1);
    layout->addWidget(buttons);

    connect(m_kind, &QComboBox::currentIndexChanged, this, &ForgeTokenDialog::changeKind);
    connect(create, &QPushButton::clicked, this, &ForgeTokenDialog::createOne);
    connect(buttons, &QDialogButtonBox::accepted, this, &ForgeTokenDialog::save);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    changeKind();
    m_token->setFocus();
    resize(480, 260);
}

ForgeTokenDialog::~ForgeTokenDialog()
{
    if (m_client)
        m_client->stopTelling(this);
}

void ForgeTokenDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    dialogs::fit(this);
}

void ForgeTokenDialog::changeKind()
{
    const QString kind = m_kind->currentData().toString();
    // Only what nobody has typed.
    const QString host = m_host->text().trimmed();
    if (host.isEmpty() || host == usualHost(kGitHub) || host == usualHost(kGitLab))
        m_host->setText(usualHost(kind));
    m_rights->setText(
        kind == kGitLab
            ? tr("A token that can only read is enough: the scope read_api.")
            : tr("A fine-grained token that can only read is enough, with the permissions Actions, "
                 "Commit statuses, Contents, Metadata and Pull requests."));
    dialogs::fit(this);
}

ForgeToken ForgeTokenDialog::entered() const
{
    ForgeToken token;
    token.kind = m_kind->currentData().toString();
    token.host = m_host->text().trimmed().toLower();
    // Someone can paste the address from the browser.
    if (const QUrl url(token.host); !url.host().isEmpty() && token.host.contains("://"_L1))
        token.host = url.authority();
    static const QRegularExpression separators(u"[,;\\s]+"_s);
    token.owners = m_owners->text().split(separators, Qt::SkipEmptyParts);
    token.api = m_api->text().trimmed();
    while (token.api.endsWith(u'/'))
        token.api.chop(1);
    return token;
}

// The collector checks it all again. This says it in the words of the dialog.
QString ForgeTokenDialog::mistake() const
{
    const ForgeToken token = entered();
    if (token.host.isEmpty())
        return tr("The host is missing, such as github.com.");
    if (m_token->text().trimmed().isEmpty()) {
        if (m_before.id.isEmpty())
            return tr("The token is missing.");
        if (token.host != m_before.host || token.kind != m_before.kind || token.api != m_before.api)
            return tr("For another host or address, enter the token again.");
    }
    for (const ForgeToken &other : m_all) {
        if (other.id == m_before.id || other.host != token.host)
            continue;
        if (token.owners.isEmpty() && other.owners.isEmpty())
            return tr("There is already a token for all repositories of %1. Change that one, or "
                      "enter the owners that this one is for.")
                .arg(token.host);
        for (const QString &owner : token.owners) {
            if (other.owners.contains(owner, Qt::CaseInsensitive))
                return tr("There is already a token for %1 at %2.").arg(owner, token.host);
        }
    }
    return {};
}

void ForgeTokenDialog::createOne()
{
    constexpr quint16 usualPort = 443;
    const ForgeToken token = entered();
    if (token.host.isEmpty()) {
        say(tr("The host is missing, such as github.com."));
        return;
    }
    // Only a host: "github.com@evil.example" would open a page of evil.example.
    const auto place = HostPort::parse(token.host, usualPort);
    if (!place) {
        say(tr("\"%1\" is not a host, such as github.com.")
                .arg(dialogs::shortName(this, token.host)));
        return;
    }
    QUrl page;
    page.setScheme(u"https"_s);
    page.setHost(place->host);
    if (place->port != usualPort)
        page.setPort(place->port);
    page.setPath(token.kind == kGitLab ? u"/-/user_settings/personal_access_tokens"_s
                                       : u"/settings/personal-access-tokens/new"_s);
    if (!QDesktopServices::openUrl(page))
        say(tr("Cannot open the browser. The page is %1").arg(page.toString()));
}

void ForgeTokenDialog::save()
{
    if (const QString wrong = mistake(); !wrong.isEmpty()) {
        say(wrong);
        return;
    }
    if (!m_client) {
        say(tr("This computer does not know that collector any more."));
        return;
    }
    const ForgeToken token = entered();
    QJsonObject body{{"host"_L1, token.host}, {"kind"_L1, token.kind}};
    put(body, "owners"_L1, token.owners);
    put(body, "api"_L1, token.api);
    put(body, "token"_L1, m_token->text().trimmed());
    const bool isNew = m_before.id.isEmpty();
    say({});
    m_save->setEnabled(false);
    const QByteArray path = isNew ? QByteArray("/forges/tokens")
                                  : "/forges/tokens/" + QUrl::toPercentEncoding(m_before.id);
    connect(m_client->send(isNew ? "POST" : "PUT", path, body, 10s), &PinnedReply::finished, this,
            [this](const PinnedAnswer &answer) {
                m_save->setEnabled(true);
                const QJsonObject json = answer.json().value_or(QJsonObject());
                if (answer.result != PinnedAnswer::Result::Answered) {
                    say(tr("The collector does not answer."));
                } else if (answer.status == 404) {
                    say(tr("That token was changed or removed meanwhile. Close this, and look at "
                           "the list again."));
                } else if (answer.status >= 300) {
                    say(tr("The collector does not take it: %1")
                            .arg(json.value("message"_L1).toString()));
                } else {
                    emit saved(fromJsonArray<ForgeToken>(json.value("tokens"_L1).toArray()));
                    accept();
                }
            });
}

void ForgeTokenDialog::say(const QString &problem)
{
    m_problem->setText(problem);
    m_problem->setVisible(!problem.isEmpty());
    dialogs::fit(this);
}

} // namespace highraven
