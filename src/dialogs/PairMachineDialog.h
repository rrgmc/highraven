#pragma once

#include "platform/core/AppPaths.h"
#include "protocol/Machine.h"
#include "secure/PinnedClient.h"

#include <QDialog>
#include <QPointer>
#include <QTimer>

#include <memory>

class QCheckBox;
class QLabel;
class QPushButton;

namespace highraven
{

class QrCodeLabel;

// "Pair a Machine…", at the collector: opens it for pairing while the dialog is open, shows the
// machine that asks with the number to compare, and takes the user's answer. Until one asks it
// shows the QR code for a phone or tablet.
//
// It speaks to the collector as its owner (secure/OwnerClient.h), so it is only for the collector
// of this computer: the one who says yes must be able to see both numbers.
class PairMachineDialog : public QDialog
{
    Q_OBJECT

public:
    // Speaks as the owner of this computer's own collector. Null when none was ever started here.
    static std::unique_ptr<PinnedClient> ownerOf(const AppPaths &paths);

    explicit PairMachineDialog(std::unique_ptr<PinnedClient> owner, QWidget *parent = nullptr);
    ~PairMachineDialog() override;

    // What the collector says, also for pictures and tests.
    void showState(const PairingState &state);

signals:
    void paired(const QString &machine);

protected:
    void showEvent(QShowEvent *event) override;
    void done(int result) override;

private:
    void ask(const QByteArray &method, const QByteArray &path, const QJsonObject &body = {});
    void answer(bool allow);

    std::unique_ptr<PinnedClient> m_owner;
    QPointer<PinnedReply> m_reply;
    QTimer m_poll;
    PairingState m_state;
    QString m_machine; // the last one that asked
    bool m_isOpened = false;

    QLabel *m_text = nullptr;
    QLabel *m_number = nullptr;
    // For the app of a phone or tablet, while pairing is open and no machine asks.
    QrCodeLabel *m_code = nullptr;
    QLabel *m_codeText = nullptr;
    QLabel *m_note = nullptr;
    // For a machine that asks to work as a secondary too.
    QCheckBox *m_secondary = nullptr;
    QPushButton *m_yes = nullptr;
    QPushButton *m_no = nullptr;
    QPushButton *m_again = nullptr;
    QPushButton *m_close = nullptr;
};

} // namespace highraven
