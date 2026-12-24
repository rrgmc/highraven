#include "../paired/RunningCollector.h"
#include "collector/Board.h"
#include "collector/CollectorConfig.h"
#include "collector/StepDown.h"
#include "dialogs/CategoriesDialog.h"
#include "dialogs/CategoryDialog.h"
#include "dialogs/CollectorsDialog.h"
#include "dialogs/ConnectDialog.h"
#include "dialogs/CopyCategoriesDialog.h"
#include "dialogs/ForgeTokenDialog.h"
#include "dialogs/ForgeTokensDialog.h"
#include "dialogs/MachinesDialog.h"
#include "dialogs/PairMachineDialog.h"
#include "protocol/ProtocolVersion.h"
#include "qrcode/QrCode.h"
#include "secure/MachinePairer.h"
#include "secure/OwnerClient.h"
#include "secure/PairingLink.h"
#include "secure/Tls.h"
#include "support/ShownText.h"
#include "support/TestFolder.h"
#include "support/Wait.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QImage>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalSpy>
#include <QTreeWidget>
#include <QUrl>

#include <memory>
#include <optional>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

std::unique_ptr<PinnedClient> ownerOf(const RunningCollector &collector)
{
    QString error;
    auto client = ownerClient(collector.paths().dataFolder(App::Collector), &error);
    if (client)
        client->setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
    return client;
}

QString textOf(const QWidget &dialog, const QString &name)
{
    const auto *label = dialog.findChild<QLabel *>(name);
    return label ? label->text() : u"there is no "_s + name;
}

QAbstractButton *button(const QWidget &dialog, const QString &name)
{
    return dialog.findChild<QAbstractButton *>(name);
}

// Presses a button of the question that comes next, which exec() waits for.
void answerNext(const QString &question, QMessageBox::ButtonRole role,
                const std::shared_ptr<QString> &text = {})
{
    auto *timer = new QTimer(qApp);
    QObject::connect(timer, &QTimer::timeout, qApp, [=, tries = 0]() mutable {
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            auto *box = qobject_cast<QMessageBox *>(widget);
            if (!box || !box->isVisible() || box->objectName() != question)
                continue;
            if (text)
                *text = box->informativeText();
            for (QAbstractButton *one : box->buttons()) {
                if (box->buttonRole(one) == role)
                    one->click();
            }
            tries = 1000;
        }
        if (++tries > 500)
            timer->deleteLater();
    });
    timer->start(10);
}

} // namespace

// The dialogs about collectors and machines, over real collectors.
class CollectorDialogsTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QVERIFY(useSystemTls()); }
    void init();
    void pairsFromBothSides();
    void differentNumbers();
    void anAddress();
    void aNameIsNoMarkup();
    void refusedThere();
    void nothingPairsByEnter();
    void pairsASecondary();
    void saysThatAViewerAsks();
    void showsTheCode();
    void offersASecondary();
    void marksASecondary();
    void offersNoSecondaryOfASecondary();
    void machines();
    void leavesTheCollectorsOwnComputer();
    void allowsASecondaryLater();
    void stepsDownForASecondary();
    void closesWhileTheOwnerIsAsked();
    void categories();
    void copiesCategories();
    void tokens();
    void mistakesInAToken();
    void opensOnlyThePageOfAHost_data();
    void opensOnlyThePageOfAHost();
    void aTokensHostIsNoMarkup();
    void noPairingElsewhere();
    void whichOneIsMain();
    void addressesByHand();
    void takesOneOff();
    void goWhileTheyAsk();

public slots:
    void takeUrl(const QUrl &url) { m_opened = url; }

private:
    // A data folder of its own for each collector, whose ports no other test can have.
    QString folder(const QString &name) const { return m_folder->data(name); }
    PairedList::Content list() const
    {
        QString error;
        return PairedList(*m_paths).load(&error).value_or(PairedList::Content());
    }
    // Pairs without a dialog.
    void pairWith(RunningCollector &collector)
    {
        allowNext(collector->pairing());
        CollectorPairer pairer(*m_paths);
        connect(&pairer, &CollectorPairer::numberReady, &pairer, &CollectorPairer::confirm);
        QSignalSpy paired(&pairer, &CollectorPairer::paired);
        QVERIFY(pairer.connectTo(u"127.0.0.1:%1"_s.arg(collector.port())));
        QTRY_COMPARE(paired.size(), 1);
        disconnect(&collector->pairing(), &PairingDesk::changed, nullptr, nullptr);
    }

    std::unique_ptr<TestFolder> m_folder;
    std::unique_ptr<AppPaths> m_paths;
    QUrl m_opened;
};

void CollectorDialogsTest::init()
{
    m_folder = std::make_unique<TestFolder>(u"this"_s);
    m_paths = std::make_unique<AppPaths>(folder(u"this"_s));
    QString error;
    QVERIFY(writePrivate(m_paths->configFile(App::Watcher), R"({"machine": "laptop"})", &error));
}

void CollectorDialogsTest::pairsFromBothSides()
{
    RunningCollector collector(folder(u"this"_s), u"Home"_s);
    PairMachineDialog there(ownerOf(collector));
    QSignalSpy paired(&there, &PairMachineDialog::paired);
    there.show();
    QTRY_VERIFY(textOf(there, u"text"_s).contains("open for pairing"_L1));
    QVERIFY(collector->pairing().isOpen());
    QVERIFY(!button(there, u"allow"_s)->isVisible());

    // The one that is open is chosen by itself.
    ConnectDialog here(*m_paths);
    here.show();
    auto *next = button(here, u"next"_s);
    QTRY_VERIFY(next->isEnabled());
    const auto *found = here.findChild<QTreeWidget *>(u"collectors"_s);
    QCOMPARE(found->topLevelItemCount(), 1);
    QCOMPARE(found->topLevelItem(0)->text(0), u"Home"_s);
    QCOMPARE(found->topLevelItem(0)->text(1), u"open"_s);
    next->click();

    const auto number = [](const QWidget &dialog) { return textOf(dialog, u"number"_s); };
    QTRY_VERIFY(!number(here).isEmpty());
    QTRY_COMPARE(number(there), number(here));
    QVERIFY(textOf(there, u"text"_s).contains("laptop"_L1));
    QVERIFY(textOf(here, u"question"_s).contains("Home"_L1));
    button(there, u"allow"_s)->click();
    QTRY_VERIFY(textOf(here, u"state"_s).contains("needs your answer here"_L1));
    QTRY_VERIFY(textOf(there, u"note"_s).startsWith("Allowed"_L1));
    QVERIFY(list().collectors.isEmpty());
    next->click();

    QTRY_COMPARE(here.result(), int(QDialog::Accepted));
    QCOMPARE(here.collector().name, u"Home"_s);
    QCOMPARE(list().collectors.size(), 1);
    QTRY_COMPARE(paired.size(), 1);
    QCOMPARE(paired.first().first().toString(), u"laptop"_s);
    QVERIFY(textOf(there, u"text"_s).contains("is paired"_L1));
    QVERIFY(!collector->pairing().isOpen());
    there.close();
}

void CollectorDialogsTest::differentNumbers()
{
    RunningCollector collector(folder(u"this"_s), u"Home"_s);
    collector->pairing().open();
    ConnectDialog here(*m_paths);
    here.show();
    QTRY_VERIFY(button(here, u"next"_s)->isEnabled());
    button(here, u"next"_s)->click();
    QTRY_VERIFY(!textOf(here, u"number"_s).isEmpty());
    QCOMPARE(button(here, u"cancel"_s)->text(), u"They Differ"_s);
    button(here, u"cancel"_s)->click();
    QCOMPARE(here.result(), int(QDialog::Rejected));
    QTRY_VERIFY(collector->pairing().state().request.id.isEmpty());
    QVERIFY(list().collectors.isEmpty());
    QVERIFY(collector->machines().list().isEmpty());
}

void CollectorDialogsTest::anAddress()
{
    // In another folder, so discovery does not find it.
    RunningCollector collector(folder(u"elsewhere"_s), u"Office"_s);
    allowNext(collector->pairing());
    ConnectDialog here(*m_paths);
    here.show();
    auto *next = button(here, u"next"_s);
    QVERIFY(!next->isEnabled());
    QTRY_VERIFY(textOf(here, u"hint"_s).contains("type the address"_L1));
    auto *address = here.findChild<QLineEdit *>(u"address"_s);
    address->setText(u"not an address"_s);
    next->click();
    QVERIFY(textOf(here, u"problem"_s).contains("not an address"_L1));
    QVERIFY(here.isVisible());
    address->setText(u"127.0.0.1:%1"_s.arg(collector.port()));
    next->click();
    QTRY_VERIFY(!textOf(here, u"number"_s).isEmpty());
    next->click();
    QTRY_COMPARE(here.result(), int(QDialog::Accepted));
    QCOMPARE(list().collectors.first().byHand.size(), 1);
}

// Anybody on the network can answer the search, with any name.
void CollectorDialogsTest::aNameIsNoMarkup()
{
    const QString name = u"<img src=\"//server.invalid/x\">"_s;
    RunningCollector collector(folder(u"this"_s), name);
    ConnectDialog here(*m_paths);
    here.show();
    const auto *found = here.findChild<QTreeWidget *>(u"collectors"_s);
    QTRY_COMPARE(found->topLevelItemCount(), 1);
    QCOMPARE(found->topLevelItem(0)->text(0), name);
    QCOMPARE(shownBy(found->topLevelItem(0)->toolTip(0)), name);
}

void CollectorDialogsTest::refusedThere()
{
    RunningCollector collector(folder(u"this"_s), u"Home"_s);
    PairMachineDialog there(ownerOf(collector));
    there.show();
    QTRY_VERIFY(collector->pairing().isOpen());
    ConnectDialog here(*m_paths);
    here.show();
    QTRY_VERIFY(button(here, u"next"_s)->isEnabled());
    button(here, u"next"_s)->click();
    QTRY_VERIFY(button(there, u"refuse"_s)->isVisible());
    button(there, u"refuse"_s)->click();
    QTRY_VERIFY(!textOf(here, u"problem"_s).isEmpty());
    QVERIFY(here.isVisible()); // to choose another
    QVERIFY(here.findChild<QTreeWidget *>(u"collectors"_s)->isVisible());
    QTRY_VERIFY(!button(there, u"refuse"_s)->isVisible());

    // Nobody looks at the numbers any more.
    QVERIFY(collector->pairing().isOpen());
    there.close();
    QTRY_VERIFY(!collector->pairing().isOpen());
}

// A key that was pressed for something else must not be a yes.
void CollectorDialogsTest::nothingPairsByEnter()
{
    ConnectDialog here(*m_paths);
    here.showNumber(u"123456"_s, u"Home"_s);
    for (const auto *one : here.findChildren<QPushButton *>())
        QVERIFY(!one->isDefault());
    PairMachineDialog there(nullptr);
    PairingState state;
    state.isOpen = true;
    state.request = {u"r1"_s, u"laptop"_s, u"123456"_s, false};
    there.showState(state);
    QVERIFY(!there.findChild<QPushButton *>(u"allow"_s)->isDefault());
    QVERIFY(!there.findChild<QPushButton *>(u"allow"_s)->autoDefault());
}

void CollectorDialogsTest::pairsASecondary()
{
    RunningCollector collector(folder(u"this"_s), u"Home"_s);
    PairMachineDialog there(ownerOf(collector));
    there.show();
    QTRY_VERIFY(collector->pairing().isOpen());
    MachinePairer machine(u"laptop"_s);
    machine.setAsksSecondary(true);
    connect(&machine, &MachinePairer::numberReady, &machine, &MachinePairer::confirm);
    std::optional<PairedCollector> paired;
    connect(&machine, &MachinePairer::paired, &machine,
            [&paired](const PairedCollector &collector) { paired = collector; });
    machine.start(u"127.0.0.1"_s, collector.port(), std::nullopt);
    auto *tick = there.findChild<QCheckBox *>(u"secondary"_s);
    QTRY_VERIFY(tick->isVisible());
    QVERIFY(!tick->isChecked()); // the yes is given on purpose
    QVERIFY(tick->text().contains("GitHub"_L1));
    tick->setChecked(true);
    button(there, u"allow"_s)->click();
    QTRY_VERIFY(paired);
    QCOMPARE(kindOfToken(paired->tokens.collector), TokenKind::Collector);
    QCOMPARE(collector->machines().list().first().secondary, u"allowed"_s);

    // Without the tick, as any other machine.
    PairingState asking;
    asking.isOpen = true;
    asking.request = {u"r1"_s, u"desk"_s, u"123456"_s, false, false};
    there.showState(asking);
    QVERIFY(!tick->isVisible());
    asking.request = {u"r2"_s, u"desk"_s, u"123456"_s, false, true};
    tick->setChecked(true);
    there.showState(asking);
    QVERIFY(tick->isVisible() && !tick->isChecked()); // off again for another request
    there.close();
}

// A phone or tablet (docs/protocol.md, "A viewer's token"): the question says so, the list marks
// it, and it is removed as any other.
void CollectorDialogsTest::saysThatAViewerAsks()
{
    RunningCollector collector(folder(u"this"_s), u"Home"_s);
    PairMachineDialog there(nullptr);
    there.show();
    PairingState state;
    state.isOpen = true;
    state.request = {u"r1"_s, u"laptop"_s, u"123456"_s, false};
    there.showState(state);
    QVERIFY(!textOf(there, u"text"_s).contains("viewer"_L1));
    state.request = {u"r2"_s, u"phone"_s, u"123456"_s, false, false, true};
    there.showState(state);
    QVERIFY(textOf(there, u"text"_s).contains("\"phone\", a phone or tablet"_L1));
    QVERIFY(textOf(there, u"note"_s).contains("tokens for GitHub"_L1));
    QCOMPARE(textOf(there, u"number"_s), u"123456"_s);
    QVERIFY(button(there, u"allow"_s)->isVisible());
    QVERIFY(!there.findChild<QCheckBox *>(u"secondary"_s)->isVisible());
    there.close();

    PairedMachine phone;
    phone.name = u"phone"_s;
    phone.viewerToken = TokenHash::of("hrv_phone");
    collector->machines().add(phone);
    const auto client = ownerOf(collector);
    MachinesDialog dialog(client.get(), u"Home"_s, [&] { return ownerOf(collector); });
    dialog.setPause(200ms);
    dialog.show();
    auto *found = dialog.findChild<QTreeWidget *>(u"machines"_s);
    QTRY_COMPARE(found->topLevelItemCount(), 1);
    QCOMPARE(found->topLevelItem(0)->text(0), u"phone, a viewer"_s);
    found->setCurrentItem(found->topLevelItem(0));
    QVERIFY(!button(dialog, u"secondary"_s)->isEnabled());
    const auto question = std::make_shared<QString>();
    answerNext(u"confirmRemove"_s, QMessageBox::DestructiveRole, question);
    button(dialog, u"removeMachine"_s)->click();
    QTRY_COMPARE(found->topLevelItemCount(), 0);
    QVERIFY2(question->contains("revoke them there"_L1), qPrintable(*question));
}

// "Work without it too" (docs/one-app.md, "Becoming a secondary"), where this computer's collector
// can be a secondary.
// For the app of a phone or tablet: there while pairing is open, and gone when it is not.
void CollectorDialogsTest::showsTheCode()
{
    PairMachineDialog there(nullptr);
    there.show();
    const auto *code = there.findChild<QLabel *>(u"code"_s);
    const auto *text = there.findChild<QLabel *>(u"codeText"_s);
    QVERIFY(!code->isVisible() && !text->isVisible());
    PairingState state;
    state.isOpen = true;
    const QString link =
        PairingLink{
            {QHostAddress(u"192.0.2.10"_s)}, 47611, u"Home"_s, Fingerprint::ofPublicKey("a key")}
            .toString();
    state.link = link;
    there.showState(state);
    QVERIFY(code->isVisible() && text->isVisible());
    QVERIFY(text->text().contains("scan this code"_L1));
    QVERIFY(code->accessibleName().contains("QR code"_L1));
    QVERIFY(there.height() >= there.layout()->totalHeightForWidth(there.width()));

    // The squares of the code, each of the same whole number of pixels, black on white.
    const auto drawn = QrCode::of(link.toUtf8());
    const QImage picture = code->pixmap().toImage();
    QCOMPARE(picture.width(), picture.height());
    QCOMPARE(picture.width() % drawn->fullSize(), 0);
    const int square = picture.width() / drawn->fullSize();
    QVERIFY(square >= 3);
    for (int y = 0; y < picture.height(); ++y) {
        for (int x = 0; x < picture.width(); ++x) {
            const bool isDark =
                drawn->isDark(x / square - QrCode::kMargin, y / square - QrCode::kMargin);
            QCOMPARE(picture.pixelColor(x, y), QColor(isDark ? Qt::black : Qt::white));
        }
    }

    state.request = {u"r1"_s, u"phone"_s, u"123456"_s, false, false, true};
    there.showState(state);
    QVERIFY(!code->isVisible() && !text->isVisible());
    state.request = {};
    there.showState(state); // it has left
    QVERIFY(code->isVisible());

    state.link.clear(); // no address that another device could reach
    there.showState(state);
    QVERIFY(!code->isVisible());
    QVERIFY(text->isVisible() && text->text().contains("type it there"_L1));
    state.link = link;
    there.showState(state);
    QVERIFY(code->isVisible());
    there.showState({false, 0, u"expired"_s, {}});
    QVERIFY(!code->isVisible() && !text->isVisible());
    QVERIFY(code->pixmap().isNull());
}

void CollectorDialogsTest::offersASecondary()
{
    RunningCollector collector(folder(u"elsewhere"_s), u"Home"_s);
    ConnectDialog plain(*m_paths);
    QVERIFY(button(plain, u"secondary"_s)->isHidden());

    std::optional<KnownCollector> became;
    const auto offer = [&became](bool wasUsed) {
        return ConnectDialog::SecondaryOffer{.wasUsed = wasUsed,
                                             .become = [&became](const KnownCollector &primary) {
                                                 became = primary;
                                                 return QString();
                                             }};
    };
    // Asks with the first message, and the owner there ticks it.
    const auto pair = [&collector](ConnectDialog &here, bool tick) {
        PairMachineDialog there(ownerOf(collector));
        there.show();
        QTRY_VERIFY(collector->pairing().isOpen());
        here.findChild<QLineEdit *>(u"address"_s)->setText(u"127.0.0.1:%1"_s.arg(collector.port()));
        button(here, u"next"_s)->click();
        QTRY_VERIFY(!textOf(here, u"number"_s).isEmpty());
        QVERIFY(here.findChild<QLabel *>(u"asking"_s)->isVisible());
        auto *secondary = there.findChild<QCheckBox *>(u"secondary"_s);
        QTRY_VERIFY(secondary->isVisible());
        secondary->setChecked(tick);
        QTRY_VERIFY(button(there, u"allow"_s)->isEnabled());
        button(there, u"allow"_s)->click();
        button(here, u"next"_s)->click();
        QTRY_VERIFY(here.result() == QDialog::Accepted ||
                    textOf(here, u"state"_s).startsWith("Paired"_L1));
        there.close();
    };

    ConnectDialog here(*m_paths);
    here.offerSecondary(offer(false));
    here.show();
    auto *secondary = button(here, u"secondary"_s);
    QVERIFY(secondary->isVisible());
    QVERIFY(!secondary->isChecked());
    QVERIFY(here.findChild<QLabel *>(u"secondaryNote"_s)->isVisible());
    secondary->click();
    QVERIFY(!textOf(here, u"secondaryNote"_s).contains("replaced"_L1));
    pair(here, true);
    QCOMPARE(here.result(), int(QDialog::Accepted));
    QVERIFY(became);
    QCOMPARE(kindOfToken(became->collectorToken), TokenKind::Collector);
    QCOMPARE(list().collectors.first().collectorToken, became->collectorToken);
    QCOMPARE(collector->machines().list().first().secondary, u"allowed"_s);

    // Without the tick there it is paired all the same, and says so.
    became.reset();
    ConnectDialog refused(*m_paths);
    refused.offerSecondary(offer(true));
    refused.show();
    button(refused, u"secondary"_s)->click();
    // The collector of this computer has settings of its own, which go.
    QVERIFY(textOf(refused, u"secondaryNote"_s).contains("replaced"_L1));
    pair(refused, false);
    QVERIFY(refused.isVisible());
    QVERIFY(!became);
    QVERIFY(button(refused, u"next"_s)->isHidden());
    // It asks the collector why, which says it is a primary.
    QTRY_VERIFY2(textOf(refused, u"state"_s).contains("did not let"_L1),
                 qPrintable(textOf(refused, u"state"_s)));
    QCOMPARE(button(refused, u"cancel"_s)->text(), u"Close"_s);
    button(refused, u"cancel"_s)->click();
    QCOMPARE(refused.result(), int(QDialog::Accepted));
    QCOMPARE(list().collectors.size(), 1);
    QVERIFY(list().collectors.first().collectorToken.isEmpty());
}

// docs/one-app.md, "A secondary for other computers": in the list of collectors to pair with, it is
// marked as a secondary of its primary, and "Work without it too" is not offered for it, in
// Watcher's app as in the UI.
void CollectorDialogsTest::marksASecondary()
{
    RunningCollector collector(folder(u"this"_s), u"Laptop"_s,
                               RunningCollector::secondaryOf(u"Home"_s));
    collector->pairing().open();
    const auto offer = ConnectDialog::SecondaryOffer{
        .wasUsed = false, .become = [](const KnownCollector &) { return QString(); }};
    ConnectDialog here(*m_paths);
    here.offerSecondary(offer);
    auto *secondary = button(here, u"secondary"_s);
    secondary->click(); // before anything is found
    QVERIFY(secondary->isChecked());
    here.show();
    auto *found = here.findChild<QTreeWidget *>(u"collectors"_s);
    QTRY_COMPARE(found->topLevelItemCount(), 1);
    QCOMPARE(found->topLevelItem(0)->text(0), u"Laptop, secondary of Home"_s);
    QVERIFY(found->topLevelItem(0)->isSelected()); // open, so picked by itself
    QVERIFY(!secondary->isEnabled());
    QVERIFY(!secondary->isChecked());
    QVERIFY2(textOf(here, u"secondaryNote"_s).contains("never copied from"_L1),
             qPrintable(textOf(here, u"secondaryNote"_s)));
    QVERIFY(textOf(here, u"secondaryNote"_s).contains("\"Home\""_L1));

    // A primary beside it: the tick is as it was left.
    const HostPort place{u"192.0.2.7"_s, 47611};
    const auto key = [](char of) { return Fingerprint::ofPublicKey(QByteArray(1, of)); };
    here.showFound({{key('a'), u"Home"_s, u"1.0"_s, true, false, {place}, {}},
                    {key('b'), u"Laptop"_s, u"1.0"_s, true, false, {place}, u"Home"_s}},
                   {});
    QCOMPARE(found->topLevelItem(0)->text(0), u"Home"_s);
    QCOMPARE(found->topLevelItem(1)->text(0), u"Laptop, secondary of Home"_s);
    found->setCurrentItem(found->topLevelItem(0));
    QVERIFY(secondary->isEnabled());
    QVERIFY(secondary->isChecked());
    QVERIFY(!textOf(here, u"secondaryNote"_s).contains("never copied from"_L1));
    found->setCurrentItem(found->topLevelItem(1));
    QVERIFY(!secondary->isEnabled());
    QVERIFY(!secondary->isChecked());
    // An address that was typed is no secondary that is known.
    here.findChild<QLineEdit *>(u"address"_s)->setText(u"192.0.2.8"_s);
    QVERIFY(secondary->isEnabled());
    QVERIFY(secondary->isChecked());

    // The UI's, which offers no secondary, marks it too.
    ConnectDialog ui(*m_paths);
    QVERIFY(button(ui, u"secondary"_s)->isHidden());
    ui.show();
    const auto *listed = ui.findChild<QTreeWidget *>(u"collectors"_s);
    QTRY_COMPARE(listed->topLevelItemCount(), 1);
    QCOMPARE(listed->topLevelItem(0)->text(0), u"Laptop, secondary of Home"_s);
    QVERIFY(ui.findChild<QLabel *>(u"secondaryNote"_s)->isHidden());

    // Picked, it pairs as any collector, without asking to be copied from.
    collector->pairing().close();
    allowNext(collector->pairing());
    std::optional<KnownCollector> became;
    ConnectDialog picked(*m_paths);
    picked.offerSecondary({.wasUsed = false, .become = [&became](const KnownCollector &primary) {
                               became = primary;
                               return QString();
                           }});
    button(picked, u"secondary"_s)->click();
    picked.show();
    QTRY_VERIFY(button(picked, u"next"_s)->isEnabled());
    button(picked, u"next"_s)->click();
    QTRY_VERIFY(!textOf(picked, u"number"_s).isEmpty());
    QVERIFY(picked.findChild<QLabel *>(u"asking"_s)->isHidden());
    QVERIFY(!collector->pairing().state().request.asksSecondary);
    button(picked, u"next"_s)->click();
    QTRY_COMPARE(picked.result(), int(QDialog::Accepted));
    QVERIFY(!became);
    QCOMPARE(list().collectors.size(), 1);
    QVERIFY(list().collectors.first().collectorToken.isEmpty());
}

// An address that was typed says nothing of a secondary before pairing: then it pairs as any
// collector, its owner sees no tick, and the dialog says why it is not copied from.
void CollectorDialogsTest::offersNoSecondaryOfASecondary()
{
    RunningCollector collector(folder(u"elsewhere"_s), u"Laptop"_s,
                               RunningCollector::secondaryOf(u"Home"_s));
    std::optional<KnownCollector> became;
    ConnectDialog here(*m_paths);
    here.offerSecondary({.wasUsed = false, .become = [&became](const KnownCollector &primary) {
                             became = primary;
                             return QString();
                         }});
    here.show();
    button(here, u"secondary"_s)->click();
    PairMachineDialog there(ownerOf(collector));
    there.show();
    QTRY_VERIFY(collector->pairing().isOpen());
    here.findChild<QLineEdit *>(u"address"_s)->setText(u"127.0.0.1:%1"_s.arg(collector.port()));
    button(here, u"next"_s)->click();
    QTRY_VERIFY(!textOf(here, u"number"_s).isEmpty());
    QVERIFY(here.findChild<QLabel *>(u"asking"_s)->isVisible()); // it could not know
    QTRY_VERIFY(button(there, u"allow"_s)->isEnabled());
    QVERIFY(collector->pairing().state().request.asksSecondary);
    QVERIFY(!there.findChild<QCheckBox *>(u"secondary"_s)->isVisible());
    button(there, u"allow"_s)->click();
    button(here, u"next"_s)->click();
    QTRY_VERIFY2(textOf(here, u"state"_s).contains("secondary itself"_L1),
                 qPrintable(textOf(here, u"state"_s)));
    QVERIFY(textOf(here, u"state"_s).contains("\"Laptop\""_L1));
    QVERIFY(!became);
    QCOMPARE(button(here, u"cancel"_s)->text(), u"Close"_s);
    button(here, u"cancel"_s)->click();
    QCOMPARE(here.result(), int(QDialog::Accepted));
    QCOMPARE(list().collectors.size(), 1);
    QVERIFY(list().collectors.first().collectorToken.isEmpty());
    QVERIFY(collector->machines().list().first().secondary.isEmpty());
    there.close();

    // Its owner has no machine to allow as a secondary.
    const auto client = ownerOf(collector);
    MachinesDialog machines(client.get(), u"Laptop"_s, [&] { return ownerOf(collector); });
    machines.show();
    QTRY_COMPARE(machines.findChild<QTreeWidget *>(u"machines"_s)->topLevelItemCount(), 1);
    QTRY_VERIFY(button(machines, u"secondary"_s)->isHidden());
    QVERIFY(button(machines, u"pairMachine"_s)->isVisible());
}

void CollectorDialogsTest::machines()
{
    RunningCollector collector(folder(u"this"_s), u"Home"_s);
    pairWith(collector);
    const auto client = ownerOf(collector);
    MachinesDialog dialog(client.get(), u"Home"_s, [&] { return ownerOf(collector); });
    dialog.setPause(200ms);
    dialog.show();
    auto *found = dialog.findChild<QTreeWidget *>(u"machines"_s);
    QTRY_COMPARE(found->topLevelItemCount(), 1);
    QCOMPARE(found->topLevelItem(0)->text(0), u"laptop"_s);
    auto *remove = button(dialog, u"removeMachine"_s);
    QVERIFY(!remove->isEnabled());
    found->setCurrentItem(found->topLevelItem(0));
    QVERIFY(remove->isEnabled());

    answerNext(u"confirmRemove"_s, QMessageBox::RejectRole);
    remove->click();
    QCOMPARE(collector->machines().list().size(), 1);
    answerNext(u"confirmRemove"_s, QMessageBox::DestructiveRole);
    remove->click();
    QTRY_COMPARE(found->topLevelItemCount(), 0);
    QVERIFY(collector->machines().list().isEmpty());

    collector.stop();
    QTRY_VERIFY_WITH_TIMEOUT(textOf(dialog, u"problem"_s).contains("does not answer"_L1), 30000);
}

// No window offers to remove it, there or on another computer.
void CollectorDialogsTest::leavesTheCollectorsOwnComputer()
{
    RunningCollector collector(folder(u"this"_s), u"Home"_s);
    collector->machines().add(
        {u"home"_s, TokenHash::of("hrr_home"), TokenHash::of("hru_home"), true});
    pairWith(collector);
    const auto client = ownerOf(collector);
    for (const bool isThere : {false, true}) {
        MachinesDialog dialog(client.get(), u"Home"_s,
                              isThere
                                  ? MachinesDialog::OwnerClient([&] { return ownerOf(collector); })
                                  : MachinesDialog::OwnerClient());
        dialog.show();
        auto *found = dialog.findChild<QTreeWidget *>(u"machines"_s);
        QTRY_COMPARE(found->topLevelItemCount(), 2);
        for (int i = 0; i < 2; ++i) {
            QTreeWidgetItem *item = found->topLevelItem(i);
            found->setCurrentItem(item);
            const bool isOwn = item->text(0).contains("the collector's own"_L1);
            const auto *remove = button(dialog, u"removeMachine"_s);
            QCOMPARE(remove->isEnabled(), !isOwn);
            QCOMPARE(remove->toolTip().isEmpty(), !isOwn);
        }
    }
}

void CollectorDialogsTest::allowsASecondaryLater()
{
    RunningCollector collector(folder(u"this"_s), u"Home"_s);
    pairWith(collector);
    const auto client = ownerOf(collector);
    MachinesDialog dialog(client.get(), u"Home"_s, [&] { return ownerOf(collector); });
    dialog.setPause(200ms);
    dialog.show();
    auto *found = dialog.findChild<QTreeWidget *>(u"machines"_s);
    QTRY_COMPARE(found->topLevelItemCount(), 1);
    QVERIFY(collector->machines().askSecondary(1));
    QTRY_VERIFY(found->topLevelItem(0)->text(0).contains("asks to work as a secondary"_L1));
    auto *secondary = button(dialog, u"secondary"_s);
    QVERIFY(!secondary->isEnabled());
    found->setCurrentItem(found->topLevelItem(0));
    QVERIFY(secondary->isEnabled());

    answerNext(u"confirmSecondary"_s, QMessageBox::RejectRole);
    secondary->click();
    QCOMPARE(collector->machines().list().first().secondary, u"asked"_s);
    answerNext(u"confirmSecondary"_s, QMessageBox::AcceptRole);
    secondary->click();
    QTRY_COMPARE(collector->machines().list().first().secondary, u"allowed"_s);
    QTRY_VERIFY(found->topLevelItem(0)->text(0).contains("a secondary"_L1));
    QTRY_COMPARE(secondary->text(), u"Take Back Secondary..."_s);

    answerNext(u"confirmSecondary"_s, QMessageBox::DestructiveRole);
    secondary->click();
    QTRY_VERIFY(collector->machines().list().first().secondary.isEmpty());
    QTRY_COMPARE(secondary->text(), u"Allow as Secondary..."_s);

    // Without the owner, there is no such button.
    MachinesDialog elsewhere(client.get(), u"Home"_s, {});
    QVERIFY(!elsewhere.findChild<QPushButton *>(u"secondary"_s));
}

// docs/protocol.md, "Stepping down": the owner's answer to a secondary that asks to take the
// place of this collector.
void CollectorDialogsTest::stepsDownForASecondary()
{
    RunningCollector collector(folder(u"this"_s), u"Home"_s);
    pairWith(collector);
    Machines &machines = collector->machines();
    QVERIFY(machines.allowSecondary(1, true));
    QVERIFY(machines.askSecondary(1));
    const Successor laptop{u"Laptop"_s, Fingerprint::ofPublicKey("laptop's collector")};
    QVERIFY(machines.nameCollector(1, laptop));
    const auto client = ownerOf(collector);
    MachinesDialog dialog(client.get(), u"Home"_s, [&] { return ownerOf(collector); });
    dialog.setPause(200ms);
    dialog.show();
    auto *found = dialog.findChild<QTreeWidget *>(u"machines"_s);
    QTRY_COMPARE(found->topLevelItemCount(), 1);
    auto *stepDown = button(dialog, u"stepDown"_s);
    QVERIFY(stepDown->isHidden()); // while nobody asks

    QCOMPARE(collector->stepDown().ask(1, std::nullopt).kind, StepDown::State::Kind::Asked);
    QTRY_VERIFY(found->topLevelItem(0)->text(0).contains("asks to become the primary"_L1));
    QTRY_VERIFY(stepDown->isVisible());
    QVERIFY(found->topLevelItem(0)->isSelected()); // the one that asks, as nothing was chosen
    QVERIFY(stepDown->isEnabled());

    // Without a computer of its own, it can only be turned off; Cancel changes nothing.
    QString asked;
    QStringList answers;
    const auto look = [&](const QString &name, QMessageBox::ButtonRole role) {
        auto *timer = new QTimer(qApp);
        QObject::connect(timer, &QTimer::timeout, qApp, [=, &asked, &answers, tries = 0]() mutable {
            for (QWidget *widget : QApplication::topLevelWidgets()) {
                auto *box = qobject_cast<QMessageBox *>(widget);
                if (!box || !box->isVisible() || box->objectName() != name)
                    continue;
                asked = box->text();
                answers.clear();
                QAbstractButton *chosen = nullptr;
                for (QAbstractButton *one : box->buttons()) {
                    answers << one->objectName();
                    if (box->buttonRole(one) == role)
                        chosen = one;
                }
                if (chosen)
                    chosen->click();
                tries = 1000;
            }
            if (++tries > 500)
                timer->deleteLater();
        });
        timer->start(10);
    };
    look(u"confirmStepDown"_s, QMessageBox::RejectRole);
    stepDown->click();
    QVERIFY2(asked.contains("asks to become the primary in place of this one"_L1),
             qPrintable(asked));
    QVERIFY2(asked.contains("turned off"_L1), qPrintable(asked));
    QVERIFY(!answers.contains(u"stepDownSecondary"_s));
    QVERIFY(answers.contains(u"stepDownOff"_s));
    QVERIFY(answers.contains(u"stepDownRefuse"_s));
    // The Refuse button: the secondary is told no, and the question goes.
    QTRY_VERIFY(!collector->stepDown().isSteppedDown());
    QTRY_VERIFY(!found->topLevelItem(0)->text(0).contains("asks to become"_L1));
    QTRY_VERIFY(stepDown->isHidden());

    // Its own computer reports to it too: so it may become the secondary.
    machines.add({u"home"_s, TokenHash::of("hrr_home"), TokenHash::of("hru_home"), true});
    QCOMPARE(collector->stepDown().ask(1, std::nullopt).kind, StepDown::State::Kind::Refused);
    QCOMPARE(collector->stepDown().ask(1, std::nullopt).kind, StepDown::State::Kind::Asked);
    QTRY_VERIFY(stepDown->isVisible() && stepDown->isEnabled());
    look(u"confirmStepDown"_s, QMessageBox::AcceptRole);
    stepDown->click();
    QVERIFY2(asked.contains("This one then becomes its secondary"_L1), qPrintable(asked));
    QVERIFY(answers.contains(u"stepDownSecondary"_s));
    QTRY_VERIFY(collector->stepDown().isSteppedDown());
    QCOMPARE(collector->stepDown().status()["then"_L1].toString(), u"secondary"_s);
    // The list says so once the answer is back.
    QTRY_VERIFY(stepDown->isHidden());
}

// Closed while the answer to the owner's request is on its way: nothing is told of it.
void CollectorDialogsTest::closesWhileTheOwnerIsAsked()
{
    RunningCollector collector(folder(u"this"_s), u"Home"_s);
    pairWith(collector);
    const auto client = ownerOf(collector);
    auto dialog = std::make_unique<MachinesDialog>(client.get(), u"Home"_s,
                                                   [&] { return ownerOf(collector); });
    dialog->show();
    auto *found = dialog->findChild<QTreeWidget *>(u"machines"_s);
    QTRY_COMPARE(found->topLevelItemCount(), 1);
    found->setCurrentItem(found->topLevelItem(0));
    answerNext(u"confirmSecondary"_s, QMessageBox::AcceptRole);
    button(*dialog, u"secondary"_s)->click();
    // The request has gone, and nothing has answered it yet.
    QVERIFY(dialog->findChild<PinnedClient *>(QString(), Qt::FindDirectChildrenOnly));
    dialog.reset(); // which ends the request too
    // Another one goes on as before.
    MachinesDialog again(client.get(), u"Home"_s, [&] { return ownerOf(collector); });
    again.show();
    auto *listed = again.findChild<QTreeWidget *>(u"machines"_s);
    QTRY_COMPARE(listed->topLevelItemCount(), 1);
}

void CollectorDialogsTest::categories()
{
    RunningCollector collector(folder(u"this"_s), u"Home"_s);
    const auto client = ownerOf(collector);
    CategoriesDialog dialog(client.get(), *m_paths, u"Home"_s);
    dialog.show();
    auto *names = dialog.findChild<QListWidget *>(u"categories"_s);
    const auto all = [names] {
        QStringList texts;
        for (int i = 0; i < names->count(); ++i)
            texts << names->item(i)->text();
        return texts;
    };
    QVERIFY(!button(dialog, u"newCategory"_s)->isEnabled());
    QTRY_VERIFY(button(dialog, u"newCategory"_s)->isEnabled());
    QVERIFY(!button(dialog, u"editCategory"_s)->isEnabled());
    QVERIFY(!button(dialog, u"copyCategories"_s)->isVisible()); // there is no other collector
    const auto form = [&dialog] {
        return QPointer<CategoryDialog>(dialog.findChild<CategoryDialog *>());
    };
    const auto enter = [&form](const QString &name) {
        form()->findChild<QLineEdit *>()->setText(name);
        form()->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
    };
    for (const QString &name : {u"Work"_s, u"Home"_s}) {
        button(dialog, u"newCategory"_s)->click();
        QVERIFY(form());
        enter(name);
        QTRY_VERIFY(!form());
    }
    QTRY_COMPARE(all(), (QStringList{u"Work"_s, u"Home"_s}));

    // A name that is taken: the form stays, and says so.
    names->setCurrentRow(1);
    button(dialog, u"editCategory"_s)->click();
    QVERIFY(form());
    enter(u"work"_s);
    const auto *problem = form()->findChild<QLabel *>(u"problem"_s);
    QTRY_VERIFY(problem->isVisible());
    QVERIFY(!problem->text().isEmpty());
    enter(u"Garden"_s);
    QTRY_VERIFY(!form());
    QTRY_COMPARE(all(), (QStringList{u"Work"_s, u"Garden"_s}));

    QVERIFY(!button(dialog, u"moveDown"_s)->isEnabled());
    button(dialog, u"moveUp"_s)->click();
    QTRY_COMPARE(collector->board().categories().categories.first().name, u"Garden"_s);
    QCOMPARE(all(), (QStringList{u"Garden"_s, u"Work"_s}));
    QCOMPARE(names->currentItem()->text(), u"Garden"_s);
    QVERIFY(!button(dialog, u"moveUp"_s)->isEnabled());

    // Asked first.
    answerNext(u"confirmDelete"_s, QMessageBox::RejectRole);
    button(dialog, u"deleteCategory"_s)->click();
    QTRY_VERIFY(!dialog.findChild<QMessageBox *>(u"confirmDelete"_s));
    QCOMPARE(all().size(), 2);
    answerNext(u"confirmDelete"_s, QMessageBox::DestructiveRole);
    button(dialog, u"deleteCategory"_s)->click();
    QTRY_COMPARE(all(), QStringList{u"Work"_s});

    // Those of a secondary are the primary's.
    dialog.showCopiedFrom(u"Office"_s);
    QVERIFY(textOf(dialog, u"copied"_s).contains("\"Office\""_L1));
    for (const QString &name : {u"newCategory"_s, u"editCategory"_s, u"deleteCategory"_s,
                                u"moveUp"_s, u"moveDown"_s, u"copyCategories"_s})
        QVERIFY2(!button(dialog, name)->isEnabled(), qPrintable(name));
}

void CollectorDialogsTest::copiesCategories()
{
    RunningCollector collector(folder(u"this"_s), u"Home"_s);
    RunningCollector other(folder(u"elsewhere"_s), u"The office"_s);
    collector->board().addCategory(u"Client work"_s, u"#3b82f6"_s);
    other->board().addCategory(u"client WORK"_s, u"#ef4444"_s);
    other->board().addCategory(u"Side projects"_s, u"#22c55e"_s);
    other->board().addCategory(u"Music"_s, u"#a855f7"_s);
    QVERIFY(!CopyCategoriesDialog::isPossible(*m_paths));
    pairWith(other);
    if (QTest::currentTestFailed())
        return;
    QVERIFY(CopyCategoriesDialog::isPossible(*m_paths));

    const auto client = ownerOf(collector);
    CopyCategoriesDialog dialog(client.get(), *m_paths, u"Home"_s,
                                collector->board().categories().categories);
    dialog.show();
    QCOMPARE(dialog.findChild<QComboBox *>(u"collectors"_s)->count(), 1);
    const auto *list = dialog.findChild<QListWidget *>(u"categories"_s);
    QTRY_COMPARE(list->count(), 3);
    QVERIFY(list->item(0)->text().contains("already here"_L1));
    QTRY_VERIFY(button(dialog, u"copy"_s)->isEnabled());
    button(dialog, u"copy"_s)->click();
    QTRY_COMPARE(dialog.result(), int(QDialog::Accepted));
    const QList<Category> now = collector->board().categories().categories;
    QCOMPARE(now.size(), 3);
    QCOMPARE(now[0].colour, u"#3b82f6"_s); // as it was
    QCOMPARE(now[1].name, u"Side projects"_s);
    QCOMPARE(now[1].colour, u"#22c55e"_s);
    QCOMPARE(now[2].name, u"Music"_s);
    QCOMPARE(other->board().categories().categories.size(), 3); // nothing went there
}

void CollectorDialogsTest::tokens()
{
    RunningCollector collector(folder(u"this"_s), u"Home"_s);
    const auto client = ownerOf(collector);
    ForgeTokensDialog dialog(client.get(), u"Home"_s);
    dialog.show();
    auto *found = dialog.findChild<QTreeWidget *>(u"tokens"_s);
    auto *add = button(dialog, u"addToken"_s);
    QVERIFY(!add->isEnabled());
    QTRY_VERIFY(add->isEnabled());
    QCOMPARE(found->topLevelItemCount(), 0);
    const auto editor = [&] {
        return QPointer<ForgeTokenDialog>(dialog.findChild<ForgeTokenDialog *>());
    };
    const auto enter = [&](const QString &name, const QString &text) {
        editor()->findChild<QLineEdit *>(name)->setText(text);
    };

    add->click();
    QVERIFY(editor());
    QCOMPARE(editor()->findChild<QLineEdit *>(u"host"_s)->text(), u"github.com"_s);
    QCOMPARE(editor()->findChild<QLineEdit *>(u"token"_s)->echoMode(), QLineEdit::Password);
    enter(u"token"_s, u" SECRET-1 "_s);
    button(*editor(), u"save"_s)->click();
    QTRY_VERIFY(!editor());
    QCOMPARE(found->topLevelItemCount(), 1);
    QCOMPARE(found->topLevelItem(0)->text(0), u"github.com: all repositories"_s);
    QCOMPARE(found->topLevelItem(0)->text(1), u"not used yet"_s);
    const auto stored = [&] {
        QString error;
        return CollectorConfig::load(collector.paths(), error)->forges.entries();
    };
    QCOMPARE(stored().first().token, QByteArray("SECRET-1"));

    // For some owners only, with the token as it is.
    found->setCurrentItem(found->topLevelItem(0));
    button(dialog, u"editToken"_s)->click();
    QCOMPARE(editor()->findChild<QLineEdit *>(u"token"_s)->text(), QString());
    enter(u"owners"_s, u"example-org,  example-work"_s);
    button(*editor(), u"save"_s)->click();
    QTRY_VERIFY(!editor());
    QCOMPARE(found->topLevelItem(0)->text(0), u"github.com: example-org, example-work"_s);
    QCOMPARE(stored().first().owners, (QStringList{u"example-org"_s, u"example-work"_s}));
    QCOMPARE(stored().first().token, QByteArray("SECRET-1"));

    found->setCurrentItem(found->topLevelItem(0));
    auto *remove = button(dialog, u"removeToken"_s);
    answerNext(u"confirmRemove"_s, QMessageBox::RejectRole);
    remove->click();
    QTRY_VERIFY(!dialog.findChild<QMessageBox *>());
    QCOMPARE(stored().size(), 1);
    answerNext(u"confirmRemove"_s, QMessageBox::DestructiveRole);
    remove->click();
    QTRY_COMPARE(found->topLevelItemCount(), 0);
    QVERIFY(stored().isEmpty());

    // One that another computer has removed meanwhile goes at once, not at the next look, 5 s on.
    dialog.showTokens({{u"gone"_s, u"github.com"_s, u"github"_s, {}, {}, u"works"_s, {}}});
    found->setCurrentItem(found->topLevelItem(0));
    answerNext(u"confirmRemove"_s, QMessageBox::DestructiveRole);
    QElapsedTimer took;
    took.start();
    remove->click();
    QTRY_COMPARE(found->topLevelItemCount(), 0);
    QCOMPARE_LT(took.elapsed(), 3000);
}

void CollectorDialogsTest::mistakesInAToken()
{
    const ForgeToken all{u"1"_s, u"github.com"_s, u"github"_s, {}, {}, u"works"_s, {}};
    const ForgeToken some{u"2"_s, u"github.com"_s, u"github"_s, {}, {u"Example"_s}, u"works"_s, {}};
    const auto problem = [](const QWidget &dialog) {
        button(dialog, u"save"_s)->click();
        return textOf(dialog, u"problem"_s);
    };
    ForgeTokenDialog adding(nullptr, {}, {all, some});
    auto *host = adding.findChild<QLineEdit *>(u"host"_s);
    auto *owners = adding.findChild<QLineEdit *>(u"owners"_s);
    QVERIFY(problem(adding).contains("token is missing"_L1));
    adding.findChild<QLineEdit *>(u"token"_s)->setText(u"SECRET"_s);
    QVERIFY(problem(adding).contains("already a token for all"_L1));
    owners->setText(u"example"_s);
    QVERIFY(problem(adding).contains("already a token for example"_L1));
    host->clear();
    QVERIFY(problem(adding).contains("host is missing"_L1));
    // The host follows the service until somebody types one.
    auto *kind = adding.findChild<QComboBox *>(u"kind"_s);
    kind->setCurrentIndex(1);
    QCOMPARE(host->text(), u"gitlab.com"_s);
    host->setText(u"https://gitlab.example/"_s);
    kind->setCurrentIndex(0);
    QCOMPARE(host->text(), u"https://gitlab.example/"_s);

    ForgeTokenDialog editing(nullptr, some, {all, some});
    editing.findChild<QLineEdit *>(u"host"_s)->setText(u"forge.example"_s);
    QVERIFY(problem(editing).contains("enter the token again"_L1));
}

void CollectorDialogsTest::opensOnlyThePageOfAHost_data()
{
    QTest::addColumn<QString>("host");
    QTest::addColumn<QString>("page"); // none when it is refused
    const QString path = u"/settings/personal-access-tokens/new"_s;
    QTest::newRow("host") << u"github.com"_s << u"https://github.com"_s + path;
    QTest::newRow("port") << u"forge.example:8443"_s << u"https://forge.example:8443"_s + path;
    QTest::newRow("pasted") << u"https://forge.example/a?b#c"_s
                            << u"https://forge.example"_s + path;
    QTest::newRow("IPv6") << u"[2001:db8::7]:8443"_s << u"https://[2001:db8::7]:8443"_s + path;
    QTest::newRow("user") << u"github.com@evil.example"_s << QString();
    QTest::newRow("pasted user") << u"https://github.com@evil.example/"_s << QString();
    QTest::newRow("path") << u"evil.example/github.com"_s << QString();
    QTest::newRow("query") << u"evil.example?github.com"_s << QString();
    QTest::newRow("fragment") << u"evil.example#github.com"_s << QString();
    QTest::newRow("backslash") << u"evil.example\\github.com"_s << QString();
}

void CollectorDialogsTest::opensOnlyThePageOfAHost()
{
    QFETCH(const QString, host);
    QFETCH(const QString, page);
    m_opened.clear();
    QDesktopServices::setUrlHandler(u"https"_s, this, "takeUrl");
    const auto restore = qScopeGuard([] { QDesktopServices::unsetUrlHandler(u"https"_s); });
    ForgeTokenDialog dialog(nullptr, {}, {});
    dialog.findChild<QLineEdit *>(u"host"_s)->setText(host);
    button(dialog, u"createToken"_s)->click();
    QCOMPARE(m_opened.toString(), page);
    QCOMPARE(textOf(dialog, u"problem"_s).contains("is not a host"_L1), page.isEmpty());
}

void CollectorDialogsTest::aTokensHostIsNoMarkup()
{
    const QString host = u"<img src=\"//server.invalid/x\">"_s;
    ForgeTokensDialog dialog(nullptr, u"Home"_s);
    dialog.show();
    dialog.showTokens({{u"1"_s, host, u"github"_s, {}, {}, u"works"_s, {}}});
    auto *found = dialog.findChild<QTreeWidget *>(u"tokens"_s);
    QVERIFY(shownBy(found->topLevelItem(0)->toolTip(0)).startsWith(host));
    found->setCurrentItem(found->topLevelItem(0));
    button(dialog, u"removeToken"_s)->click();
    auto *question = dialog.findChild<QMessageBox *>(u"confirmRemove"_s);
    QVERIFY(question);
    QVERIFY(question->informativeText().contains(host));
    for (const QLabel *label : question->findChildren<QLabel *>()) {
        if (!label->text().isEmpty())
            QCOMPARE(label->textFormat(), Qt::PlainText);
    }
    question->reject();
}

void CollectorDialogsTest::noPairingElsewhere()
{
    MachinesDialog own(nullptr, u"Home"_s, [] { return nullptr; });
    QVERIFY(button(own, u"pairMachine"_s));
    MachinesDialog other(nullptr, u"Office"_s, {});
    QVERIFY(!button(other, u"pairMachine"_s));
}

void CollectorDialogsTest::whichOneIsMain()
{
    RunningCollector home(folder(u"home"_s), u"Home"_s);
    RunningCollector office(folder(u"office"_s), u"Office"_s);
    pairWith(home);
    pairWith(office);
    const CollectorLink::Timing quick{
        .lookEvery = 50ms, .firstPause = 50ms, .lastPause = 200ms, .searchFor = 100ms};
    CollectorWatch watch(*m_paths, TokenKind::Ui, quick);
    QString error;
    QVERIFY2(watch.start(&error), qPrintable(error));
    CollectorsDialog dialog(watch, *m_paths);
    dialog.show();
    auto *found = dialog.findChild<QTreeWidget *>(u"collectors"_s);
    QCOMPARE(found->topLevelItemCount(), 2);
    QTRY_COMPARE(found->topLevelItem(0)->text(2), u"main, in use"_s);
    QTRY_COMPARE(found->topLevelItem(1)->text(2), u"answers"_s);
    QCOMPARE(found->topLevelItem(0)->text(0), u"Home"_s);
    QVERIFY(!button(dialog, u"makeMain"_s)->isEnabled());

    found->setCurrentItem(found->topLevelItem(1));
    button(dialog, u"makeMain"_s)->click();
    QCOMPARE(found->topLevelItem(0)->text(0), u"Office"_s);
    QVERIFY(found->topLevelItem(0)->isSelected()); // it stays the one that is meant
    QCOMPARE(list().collectors.first().name, u"Office"_s);
    home.stop();
    QTRY_COMPARE_WITH_TIMEOUT(found->topLevelItem(1)->text(2), u"does not answer"_s, 60000);
}

void CollectorDialogsTest::addressesByHand()
{
    RunningCollector home(folder(u"home"_s), u"Home"_s);
    pairWith(home);
    CollectorWatch watch(*m_paths, TokenKind::Ui);
    QString error;
    QVERIFY2(watch.start(&error), qPrintable(error));
    CollectorsDialog dialog(watch, *m_paths);
    dialog.show();
    auto *field = dialog.findChild<QLineEdit *>(u"addresses"_s);
    QVERIFY(field->text().startsWith("127.0.0.1:"_L1)); // it was paired by its address
    field->setText(u"home.example, 127.0.0.1:%1"_s.arg(home.port()));
    emit field->editingFinished();
    QCOMPARE(list().collectors.first().byHand.size(), 2);
    QCOMPARE(list().collectors.first().byHand.first().host, u"home.example"_s);
    field->setText(u"home example"_s);
    emit field->editingFinished();
    QVERIFY(textOf(dialog, u"problem"_s).contains("not an address"_L1));
    QCOMPARE(list().collectors.first().byHand.size(), 2);
    field->clear();
    emit field->editingFinished();
    QVERIFY(list().collectors.first().byHand.isEmpty());
    QVERIFY(textOf(dialog, u"problem"_s).isEmpty());
}

void CollectorDialogsTest::takesOneOff()
{
    RunningCollector home(folder(u"home"_s), u"Home"_s);
    pairWith(home);
    CollectorWatch watch(*m_paths, TokenKind::Ui);
    QString error;
    QVERIFY2(watch.start(&error), qPrintable(error));
    QTRY_VERIFY(watch.current() && watch.current()->isAnswering());
    CollectorsDialog dialog(watch, *m_paths);
    dialog.show();
    answerNext(u"confirmRemove"_s, QMessageBox::DestructiveRole);
    button(dialog, u"removeCollector"_s)->click();
    QCOMPARE(dialog.findChild<QTreeWidget *>(u"collectors"_s)->topLevelItemCount(), 0);
    QVERIFY(list().collectors.isEmpty());
    QTRY_VERIFY(home->machines().list().isEmpty()); // it was told
}

// A menu's dialog goes with its icon, whatever it is waiting for. What it has then is gone before
// the client, so the sanitizers see one that is still told of the end.
void CollectorDialogsTest::goWhileTheyAsk()
{
    RunningCollector collector(folder(u"this"_s), u"Home"_s);
    {
        PairMachineDialog there(ownerOf(collector));
        PairingState state;
        state.isOpen = true;
        state.request = {u"a-request"_s, u"laptop"_s, {}};
        state.request.number = QString::number(123456); // not a literal, which is never freed
        there.showState(state);
        there.show(); // asks at once
    }
    auto client = ownerOf(collector);
    PinnedClient *asked = client.get();
    auto dialog = std::make_unique<MachinesDialog>(asked, u"Home"_s, [] { return nullptr; });
    client.release()->setParent(dialog.get());
    dialog->show();
    QTRY_VERIFY(asked->findChild<PinnedReply *>());
    dialog.reset();
}

QTEST_MAIN(CollectorDialogsTest)
#include "tst_collectordialogs.moc"
