#include "dialogs/PairMachineDialog.h"

#include "dialogs/DialogParts.h"
#include "dialogs/QrCodeLabel.h"
#include "protocol/ProtocolVersion.h"
#include "secure/OwnerClient.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QShowEvent>
#include <QVBoxLayout>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

PairMachineDialog::PairMachineDialog(std::unique_ptr<PinnedClient> owner, QWidget *parent)
    : QDialog(parent), m_owner(std::move(owner))
{
    setObjectName(u"pairMachineDialog"_s);
    setWindowTitle(tr("Pair a machine"));
    m_text = dialogs::makeText(this, u"text"_s, tr("Opening the collector for pairing..."));
    m_number = dialogs::makeNumber(this);
    m_code = new QrCodeLabel(this);
    m_code->setObjectName(u"code"_s);
    m_code->setAccessibleName(tr("QR code for pairing a phone or tablet"));
    m_codeText = dialogs::makeText(this, u"codeText"_s);
    m_note = dialogs::makeText(this, u"note"_s);
    m_secondary = new QCheckBox(this);
    m_secondary->setObjectName(u"secondary"_s);
    m_secondary->setToolTip(
        tr("Its collector then has the tokens for GitHub and GitLab too. If that "
           "machine is lost, revoke them there."));
    auto *buttons = new QDialogButtonBox(this);
    const auto add = [&](const QString &text, const QString &name, auto command) {
        QPushButton *button = buttons->addButton(text, QDialogButtonBox::ActionRole);
        button->setObjectName(name);
        button->setAutoDefault(false);
        connect(button, &QPushButton::clicked, this, command);
        return button;
    };
    m_yes = add(tr("The Numbers Match"), u"allow"_s, [this] { answer(true); });
    m_no = add(tr("Refuse"), u"refuse"_s, [this] { answer(false); });
    m_again = add(tr("Open Again"), u"openAgain"_s, [this] { ask("POST", "/pairing"); });
    m_close = buttons->addButton(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_text);
    layout->addStretch(1);
    layout->addWidget(m_number);
    layout->addWidget(m_code);
    layout->addStretch(1);
    layout->addWidget(m_codeText);
    layout->addWidget(m_note);
    layout->addWidget(m_secondary);
    layout->addWidget(buttons);

    m_poll.setSingleShot(true);
    m_poll.setInterval(500ms);
    connect(&m_poll, &QTimer::timeout, this, [this] { ask("GET", "/pairing"); });
    for (QWidget *widget : std::initializer_list<QWidget *>{m_number, m_code, m_codeText,
                                                            m_secondary, m_yes, m_no, m_again})
        widget->hide();
    resize(440, 250);
}

std::unique_ptr<PinnedClient> PairMachineDialog::ownerOf(const AppPaths &paths)
{
    QString error;
    std::unique_ptr<PinnedClient> client = ownerClient(paths.dataFolder(App::Collector), &error);
    if (client)
        client->setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
    return client;
}

PairMachineDialog::~PairMachineDialog()
{
    if (m_owner)
        m_owner->stopTelling(this);
}

void PairMachineDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    dialogs::fit(this);
    if (!m_isOpened && m_owner && !event->spontaneous()) {
        m_isOpened = true;
        ask("POST", "/pairing");
    }
}

// Nobody looks at the numbers any more, so nobody may ask.
void PairMachineDialog::done(int result)
{
    m_poll.stop();
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply = nullptr;
    }
    if (m_owner && m_state.isOpen) {
        PinnedClient *owner = m_owner.release();
        connect(owner->send("DELETE", "/pairing", {}, 5s), &PinnedReply::finished, owner,
                &QObject::deleteLater);
    }
    QDialog::done(result);
}

void PairMachineDialog::ask(const QByteArray &method, const QByteArray &path,
                            const QJsonObject &body)
{
    if (!m_owner)
        return;
    m_poll.stop();
    if (m_reply)
        m_reply->disconnect(this); // an older look
    m_reply = m_owner->send(method, path, body, 5s);
    connect(m_reply, &PinnedReply::finished, this, [this](const PinnedAnswer &answer) {
        m_reply = nullptr;
        const bool isAnswered = answer.result == PinnedAnswer::Result::Answered;
        if (isAnswered && answer.status == 200) {
            showState(PairingState::fromJson(answer.json().value_or(QJsonObject())));
        } else if (isAnswered && answer.status == 404) {
            m_poll.start(); // the machine has left meanwhile: look what there is now
        } else {
            showState({});
            m_text->setText(tr("The collector of this computer does not answer."));
            m_note->setText(isAnswered
                                ? answer.json().value_or(QJsonObject())["message"_L1].toString()
                                : answer.error);
        }
    });
}

void PairMachineDialog::answer(bool allow)
{
    m_yes->setEnabled(false);
    m_no->setEnabled(false);
    m_secondary->setEnabled(false);
    QJsonObject body{{"allow"_L1, allow}};
    if (allow && m_state.request.asksSecondary)
        body.insert("secondary"_L1, m_secondary->isChecked());
    ask("PUT", "/pairing/" + m_state.request.id.toUtf8(), body);
}

void PairMachineDialog::showState(const PairingState &state)
{
    const bool wasGoingOn = m_state.isOpen || !m_state.request.id.isEmpty();
    const bool isOther = state.request.id != m_state.request.id;
    m_state = state;
    const PairingState::Request &request = state.request;
    const bool isAsking = !request.id.isEmpty();
    const bool isOver = !state.isOpen && !isAsking;
    if (isAsking)
        m_machine = request.machine;
    const QString machine = dialogs::shortName(this, m_machine);

    m_number->setVisible(isAsking);
    m_number->setText(request.number);
    // One request at a time: while a number is to be compared, nothing is to be scanned.
    const bool isAwaiting = state.isOpen && !isAsking;
    m_code->setCode(isAwaiting ? state.link : QString());
    m_code->setVisible(m_code->hasCode());
    m_codeText->setVisible(isAwaiting);
    m_codeText->setText(
        m_code->hasCode()
            ? tr("On a phone or tablet, scan this code with the High Raven app.")
            : tr("There is no code for a phone or tablet to scan, as this collector knows no "
                 "address that one could reach. If it has one, type it there."));
    m_yes->setVisible(isAsking);
    m_no->setVisible(isAsking);
    m_yes->setEnabled(isAsking && !request.isAllowed);
    m_no->setEnabled(isAsking);
    // Off for each new request: the yes is to be given on purpose (docs/one-app.md).
    if (isOther)
        m_secondary->setChecked(false);
    m_secondary->setVisible(isAsking && request.asksSecondary);
    m_secondary->setEnabled(isAsking && !request.isAllowed);
    m_secondary->setText(tr("Let \"%1\" work as a secondary. It gets a copy of the settings, with "
                            "the tokens for GitHub and GitLab.")
                             .arg(machine));
    m_again->setVisible(isOver);
    m_again->setText(state.whyClosed == "paired"_L1 ? tr("Pair Another") : tr("Open Again"));
    if (isAsking) {
        m_text->setText(
            (request.isViewer
                 ? tr("\"%1\", a phone or tablet, wants to connect as a viewer, and "
                      "must show the same number. Does it?")
                 : tr("\"%1\" wants to connect, and must show the same number. Does it?"))
                .arg(machine));
        m_note->setText(request.isAllowed
                            ? (request.isViewer
                                   ? tr("Allowed. Now it needs the same answer on that device.")
                                   : tr("Allowed. Now it needs the same answer on that machine."))
                        : request.isViewer
                            ? tr("Refuse it when the numbers differ, or when nobody is at that "
                                 "device. Once paired, it sees every session, can archive one and "
                                 "set its category, and gets the tokens for GitHub and GitLab.")
                            : tr("Refuse it when the numbers differ, or when nobody is at that "
                                 "machine. Once paired, it sees every session and gets the tokens "
                                 "for GitHub and GitLab."));
        if (isOther)
            m_close->setFocus(); // Enter must not be a yes to a number that nobody read
    } else if (state.isOpen) {
        m_text->setText(tr("This collector is open for pairing. On the other machine, choose "
                           "Connect to a Collector, and pick this one."));
        m_note->setText(tr("It closes in %1:%2.")
                            .arg(state.secondsLeft / 60)
                            .arg(state.secondsLeft % 60, 2, 10, QLatin1Char('0')));
    } else if (state.whyClosed == "paired"_L1) {
        m_text->setText(tr("\"%1\" is paired.").arg(machine));
        m_note->clear();
        if (wasGoingOn)
            emit paired(m_machine);
    } else {
        m_text->setText(state.whyClosed == "too_many_tries"_L1
                            ? tr("Too many machines asked, so pairing was closed. Open it again if "
                                 "that was you.")
                            : tr("Pairing is closed."));
        m_note->clear();
    }
    if (!isOver)
        m_poll.start();
    dialogs::fit(this);
}

} // namespace highraven
