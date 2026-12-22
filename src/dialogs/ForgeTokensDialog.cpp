#include "dialogs/ForgeTokensDialog.h"

#include "dialogs/DialogParts.h"
#include "dialogs/ForgeTokenDialog.h"
#include "dialogs/PlainText.h"
#include "protocol/Json.h"

#include <QDateTime>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QShowEvent>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

struct Tr {
    Q_DECLARE_TR_FUNCTIONS(highraven::ForgeTokensDialog)
};

// "github.com: example-org", for the list and the question.
QString nameOf(const ForgeToken &token, const QList<ForgeToken> &all)
{
    if (!token.owners.isEmpty())
        return Tr::tr("%1: %2").arg(token.host, token.owners.join(", "_L1));
    const bool isAlone = std::ranges::none_of(all, [&token](const ForgeToken &other) {
        return other.host == token.host && other.id != token.id;
    });
    return isAlone ? Tr::tr("%1: all repositories").arg(token.host)
                   : Tr::tr("%1: all other repositories").arg(token.host);
}

QString stateOf(const ForgeToken &token)
{
    if (token.state == "new"_L1)
        return Tr::tr("not used yet");
    if (token.state == "works"_L1)
        return Tr::tr("works");
    if (token.state == "rejected"_L1)
        return Tr::tr("rejected");
    if (token.state == "failed"_L1)
        return Tr::tr("no answer");
    if (token.state != "rate_limited"_L1)
        return token.state; // from a newer collector
    if (!isSet(token.until))
        return Tr::tr("limit reached");
    return Tr::tr("limit reached until %1")
        .arg(QLocale().toString(QDateTime::fromStdTimePoint(token.until).toLocalTime().time(),
                                QLocale::ShortFormat));
}

} // namespace

ForgeTokensDialog::ForgeTokensDialog(PinnedClient *client, const QString &collector,
                                     QWidget *parent)
    : QDialog(parent), m_client(client)
{
    setObjectName(u"forgeTokensDialog"_s);
    setWindowTitle(tr("GitHub and GitLab"));
    auto *intro = dialogs::makeText(
        this, u"intro"_s,
        tr("With these tokens the collector \"%1\" looks up the pull requests and checks of your "
           "sessions. Its paired computers get them too, to ask by themselves.")
            .arg(dialogs::shortName(this, collector)));
    m_list = dialogs::makeList(this, u"tokens"_s, {tr("Token for"), tr("State")});
    m_problem = dialogs::makeText(this, u"problem"_s);
    m_problem->hide();
    m_copied = dialogs::makeText(this, u"copied"_s);
    m_copied->hide();

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    const auto add = [&](const QString &text, const QString &name) {
        auto *button = buttons->addButton(text, QDialogButtonBox::ActionRole);
        button->setObjectName(name);
        button->setAutoDefault(false);
        return button;
    };
    m_add = add(tr("Add..."), u"addToken"_s);
    m_edit = add(tr("Edit..."), u"editToken"_s);
    m_remove = add(tr("Remove..."), u"removeToken"_s);
    const auto editCurrent = [this] {
        if (const ForgeToken *token = current(); token && !m_isCopy)
            edit(*token);
    };
    connect(m_add, &QPushButton::clicked, this, [this] { edit({}); });
    connect(m_edit, &QPushButton::clicked, this, editCurrent);
    connect(m_remove, &QPushButton::clicked, this, &ForgeTokensDialog::remove);
    connect(m_list, &QTreeWidget::itemDoubleClicked, this, editCurrent);
    connect(m_list, &QTreeWidget::itemSelectionChanged, this, &ForgeTokensDialog::update);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(intro);
    layout->addWidget(m_copied);
    layout->addWidget(m_list, 1);
    layout->addWidget(m_problem);
    layout->addWidget(buttons);
    m_refresh.setSingleShot(true);
    connect(&m_refresh, &QTimer::timeout, this, [this] { ask("GET", "/forges/tokens"); });
    update();
    resize(500, 320);
}

ForgeTokensDialog::~ForgeTokensDialog()
{
    if (m_client) // it may be a child of this
        m_client->stopTelling(this);
}

void ForgeTokensDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    dialogs::fit(this);
    if (!event->spontaneous()) {
        m_refresh.start(0ms);
        askRole();
    }
}

void ForgeTokensDialog::askRole()
{
    if (!m_client)
        return;
    connect(m_client->send("GET", "/settings", {}, 10s), &PinnedReply::finished, this,
            [this](const PinnedAnswer &answer) {
                // One too old to know it is no secondary.
                if (answer.result != PinnedAnswer::Result::Answered || answer.status != 200)
                    return;
                const QJsonObject json = answer.json().value_or(QJsonObject());
                if (json.value("role"_L1) == "secondary"_L1)
                    showCopiedFrom(json.value("primary"_L1)["name"_L1].toString());
            });
}

void ForgeTokensDialog::showCopiedFrom(const QString &primary)
{
    m_isCopy = true;
    m_copied->setText(tr("This collector is a secondary: it copies these from the primary, "
                         "\"%1\", where they are changed.")
                          .arg(dialogs::shortName(this, primary)));
    m_copied->show();
    update();
    dialogs::fit(this);
}

void ForgeTokensDialog::ask(const QByteArray &method, const QByteArray &path)
{
    if (!m_client) {
        say(tr("This computer does not know that collector any more."));
        return;
    }
    const bool isList = method == "GET";
    connect(m_client->send(method, path, {}, 10s), &PinnedReply::finished, this,
            [this, isList](const PinnedAnswer &answer) {
                const QJsonObject json = answer.json().value_or(QJsonObject());
                if (answer.result != PinnedAnswer::Result::Answered)
                    say(tr("The collector does not answer."));
                else if (answer.status == 404 && isList)
                    say(tr("That collector is too old for this. Update it, or write the tokens in "
                           "its config.json."));
                else if (answer.status >= 300 && answer.status != 404)
                    say(json.value("message"_L1).toString());
                else
                    say({});
                if (answer.result == PinnedAnswer::Result::Answered && answer.status == 200)
                    showTokens(fromJsonArray<ForgeToken>(json.value("tokens"_L1).toArray()));
                // One that is gone already shows as that at once.
                m_refresh.start(!isList && answer.status == 404 ? 0s : 5s);
            });
}

const ForgeToken *ForgeTokensDialog::current() const
{
    const QList<QTreeWidgetItem *> items = m_list->selectedItems();
    const int row = items.isEmpty() ? -1 : m_list->indexOfTopLevelItem(items.first());
    return row >= 0 && row < m_tokens.size() ? &m_tokens.at(row) : nullptr;
}

void ForgeTokensDialog::showTokens(const QList<ForgeToken> &tokens)
{
    if (m_isKnown && tokens == m_tokens)
        return;
    m_isKnown = true;
    const QString chosen = current() ? current()->id : QString();
    m_tokens = tokens;
    m_list->clear();
    for (const ForgeToken &token : tokens) {
        const QString name = nameOf(token, tokens);
        auto *item = new QTreeWidgetItem(m_list, {name, stateOf(token)});
        item->setToolTip(0, dialogs::plainToolTip(name));
        if (token.state == "works"_L1) {
            item->setToolTip(1, tr("The host accepted the token. A missing repository or "
                                   "permission shows as \"no access\" on a session."));
        }
        if (token.id == chosen)
            item->setSelected(true);
    }
    update();
}

void ForgeTokensDialog::update()
{
    m_add->setEnabled(m_isKnown && !m_isCopy);
    m_edit->setEnabled(current() != nullptr && !m_isCopy);
    m_remove->setEnabled(current() != nullptr && !m_isCopy);
}

void ForgeTokensDialog::say(const QString &problem)
{
    m_problem->setText(problem);
    m_problem->setVisible(!problem.isEmpty());
    dialogs::fit(this);
}

void ForgeTokensDialog::edit(const ForgeToken &token)
{
    auto *dialog = new ForgeTokenDialog(m_client, token, m_tokens, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &ForgeTokenDialog::saved, this, [this](const QList<ForgeToken> &tokens) {
        showTokens(tokens);
        m_refresh.start(2s); // by then it has been asked with
    });
    dialog->open();
}

void ForgeTokensDialog::remove()
{
    const ForgeToken *found = current();
    if (!found)
        return;
    const ForgeToken token = *found; // the list can change while the question is open
    auto *question = new QMessageBox(QMessageBox::Question, tr("Remove token"),
                                     tr("Remove the token for \"%1\" from the collector?")
                                         .arg(dialogs::shortName(this, nameOf(token, m_tokens))),
                                     QMessageBox::Cancel, this);
    question->setObjectName(u"confirmRemove"_s);
    question->setAttribute(Qt::WA_DeleteOnClose);
    question->setTextFormat(Qt::PlainText);
    question->setInformativeText(
        tr("The collector then uses it no more. It stays valid at %1 until you revoke it there.")
            .arg(token.host));
    auto *yes = question->addButton(tr("Remove"), QMessageBox::DestructiveRole);
    question->setDefaultButton(QMessageBox::Cancel);
    connect(yes, &QAbstractButton::clicked, this, [this, id = token.id] {
        ask("DELETE", "/forges/tokens/" + QUrl::toPercentEncoding(id));
    });
    question->open();
}

} // namespace highraven
