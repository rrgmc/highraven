#include "dialogs/PairMachineDialog.h"

#include "dialogs/DialogParts.h"
#include "protocol/ProtocolVersion.h"
#include "secure/OwnerClient.h"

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
    m_note = dialogs::makeText(this, u"note"_s);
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
    layout->addStretch(1);
    layout->addWidget(m_note);
    layout->addWidget(buttons);

    m_poll.setSingleShot(true);
    m_poll.setInterval(500ms);
    connect(&m_poll, &QTimer::timeout, this, [this] { ask("GET", "/pairing"); });
    for (QWidget *widget : std::initializer_list<QWidget *>{m_number, m_yes, m_no, m_again})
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
    ask("PUT", "/pairing/" + m_state.request.id.toUtf8(), {{"allow"_L1, allow}});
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
    m_yes->setVisible(isAsking);
    m_no->setVisible(isAsking);
    m_yes->setEnabled(isAsking && !request.isAllowed);
    m_no->setEnabled(isAsking);
    m_again->setVisible(isOver);
    m_again->setText(state.whyClosed == "paired"_L1 ? tr("Pair Another") : tr("Open Again"));
    if (isAsking) {
        m_text->setText(
            tr("\"%1\" wants to connect, and must show the same number. Does it?").arg(machine));
        m_note->setText(request.isAllowed
                            ? tr("Allowed. Now it needs the same answer on that machine.")
                            : tr("Refuse it when the numbers differ, or when nobody is at that "
                                 "machine."));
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
