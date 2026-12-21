#pragma once

#include "paired/CollectorPairer.h"

#include <QDialog>
#include <QTimer>

#include <functional>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QStackedWidget;
class QTreeWidget;

namespace highraven
{

// "Connect to a Collector…": the collectors that answer on the network, or an address, then the
// number to compare. accept() once they are paired: collector() is the new one, and it is already
// in the list that Reporter and the UI share.
class ConnectDialog : public QDialog
{
    Q_OBJECT

public:
    // "Work without it too" (docs/one-app.md, "Becoming a secondary"), where this computer's
    // collector can be a secondary of the one it pairs with.
    struct SecondaryOffer {
        // This computer's collector has settings of its own, which the copy takes the place of.
        bool wasUsed = false;
        // Makes it a secondary of that one, whose token for it is in the list then. Gives what went
        // wrong, or an empty text.
        std::function<QString(const KnownCollector &primary)> become;
    };

    explicit ConnectDialog(const AppPaths &paths, QWidget *parent = nullptr);

    // Offers it before pairing, as the question goes with the first message.
    void offerSecondary(SecondaryOffer offer);

    const KnownCollector &collector() const { return m_collector; }

    // What the search and the pairing say, also for pictures and tests.
    void showFound(const QList<highraven::CollectorPairer::Candidate> &candidates,
                   const QString &error);
    void showNumber(const QString &number, const QString &collectorName);

protected:
    void showEvent(QShowEvent *event) override;
    void done(int result) override;

private:
    enum class Step { Choosing, Connecting, Comparing, Waiting, Done };

    void setStep(Step step);
    void next();
    void update();
    void say(const QString &problem);
    void showSecondaryNote();
    void finish(const KnownCollector &collector);
    const CollectorPairer::Candidate *chosen() const;

    CollectorPairer m_pairer;
    QList<CollectorPairer::Candidate> m_candidates;
    KnownCollector m_collector;
    SecondaryOffer m_offer;
    bool m_wantsSecondary = false; // ticked, whatever is picked
    bool m_asksSecondary = false;  // in the pairing that goes on
    Step m_step = Step::Choosing;
    bool m_hasSought = false;
    QTimer m_again;

    QStackedWidget *m_pages = nullptr;
    QTreeWidget *m_list = nullptr;
    QLabel *m_hint = nullptr;
    QLineEdit *m_address = nullptr;
    QCheckBox *m_secondary = nullptr;
    QLabel *m_secondaryNote = nullptr;
    QLabel *m_asking = nullptr;
    QLabel *m_question = nullptr;
    QLabel *m_number = nullptr;
    QLabel *m_state = nullptr;
    QLabel *m_problem = nullptr;
    QPushButton *m_next = nullptr;
    QPushButton *m_cancel = nullptr;
};

} // namespace highraven
