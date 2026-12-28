// Throwaway program for M27: a list under an icon in the menu bar, in several kinds of windows, and
// what each does to the app in front. It takes one command for each connection on the local socket
// that --socket names, and answers with its state as JSON. See README.md.
#include <QApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMainWindow>
#include <QMenu>
#include <QMessageBox>
#include <QScreen>
#include <QTimer>
#include <QVBoxLayout>

#include <functional>

#import <AppKit/AppKit.h>

using namespace Qt::StringLiterals;

namespace
{

QJsonArray events;
QElapsedTimer sinceClosed;

QFile logFile; // --log, for a try by hand

void note(const QString &text)
{
    const QString front =
        QString::fromNSString(NSWorkspace.sharedWorkspace.frontmostApplication.localizedName);
    const QString line = QDateTime::currentDateTime().toString(u"HH:mm:ss.zzz "_s) + text +
                         u"  [front: %1%2]"_s.arg(front, NSApp.active ? u", probe active"_s : QString());
    events.append(line);
    if (logFile.isOpen()) {
        logFile.write(line.toUtf8() + '\n');
        logFile.flush();
    }
}

NSWindow *native(QWidget *widget)
{
    auto *view = (__bridge NSView *)reinterpret_cast<void *>(widget->winId());
    return view.window;
}

} // namespace

@interface IconTarget : NSObject
@property(nonatomic) std::function<void(bool isRight)> clicked;
- (void)click:(id)sender;
@end
@implementation IconTarget
- (void)click:(id)sender
{
    Q_UNUSED(sender);
    const NSEventType type = NSApp.currentEvent.type;
    const bool control = NSApp.currentEvent.modifierFlags & NSEventModifierFlagControl;
    self.clicked(type == NSEventTypeRightMouseDown || control);
}
@end

// qt: a Qt::Popup as it is. popup: the same, made a panel that takes the keys without activating the
// app. tool: a Qt::Tool made so. The last two close by themselves at a click in another app.
class List : public QWidget
{
public:
    explicit List(const QString &kind)
        : QWidget(nullptr, kind == u"tool"_s ? Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint
                                  : Qt::Popup),
          m_isNative(kind != u"qt"_s)
    {
        auto *column = new QVBoxLayout(this);
        column->addWidget(new QLabel(u"Sessions"_s));
        rows = new QListWidget;
        for (int i = 1; i <= 8; ++i)
            rows->addItem(u"Session %1"_s.arg(i));
        rows->setContextMenuPolicy(Qt::CustomContextMenu);
        column->addWidget(rows);
        resize(440, 320);
        connect(rows, &QListWidget::itemClicked, this,
                [](QListWidgetItem *item) { note(u"row clicked: "_s + item->text()); });
        connect(rows, &QListWidget::itemActivated, this,
                [](QListWidgetItem *item) { note(u"row activated: "_s + item->text()); });
        connect(rows, &QWidget::customContextMenuRequested, this, [this](QPoint at) {
            QMenu menu(this);
            menu.addAction(u"Dialog"_s, this, [this] {
                close();
                QMetaObject::invokeMethod(
                    qApp, [] { (new QMessageBox(QMessageBox::Information, u"m27"_s, u"A dialog"_s))->show(); },
                    Qt::QueuedConnection);
            });
            note(u"menu opens"_s);
            menu.exec(rows->viewport()->mapToGlobal(at));
            note(u"menu closed"_s);
        });
        rows->installEventFilter(this);
        // Before it is first on the screen: the system may not notice the change later.
        if (m_isNative)
            native(this).styleMask |= NSWindowStyleMaskNonactivatingPanel;
    }

    void openAt(const QRect &icon)
    {
        const QRect area = QGuiApplication::screenAt(icon.center())->availableGeometry();
        move(qBound(area.left(), icon.center().x() - width() / 2, area.right() + 1 - width()),
             icon.bottom() + 4);
        if (m_isNative) {
            NSWindow *window = native(this);
            window.styleMask |= NSWindowStyleMaskNonactivatingPanel;
            window.level = NSPopUpMenuWindowLevel;
            window.hidesOnDeactivate = NO;
            window.collectionBehavior =
                NSWindowCollectionBehaviorMoveToActiveSpace | NSWindowCollectionBehaviorFullScreenAuxiliary;
        }
        show();
        if (m_isNative)
            [native(this) makeKeyAndOrderFront:nil];
        rows->setFocus(Qt::PopupFocusReason);
        rows->setCurrentRow(0);
    }

    QListWidget *rows = nullptr;

protected:
    void showEvent(QShowEvent *event) override
    {
        note(u"list shows"_s);
        if (m_isNative)
            m_monitor = [NSEvent
                addGlobalMonitorForEventsMatchingMask:NSEventMaskLeftMouseDown | NSEventMaskRightMouseDown
                                              handler:^(NSEvent *) {
                                                note(u"click in another app"_s);
                                                close();
                                              }];
        if (m_isNative)
            m_keyWatch = [NSNotificationCenter.defaultCenter
                addObserverForName:NSWindowDidResignKeyNotification
                            object:native(this)
                             queue:nil
                        usingBlock:^(NSNotification *) {
                          note(u"list lost the keys"_s);
                          if (!QApplication::activePopupWidget()) // its own menu
                              close();
                        }];
        QWidget::showEvent(event);
    }
    void hideEvent(QHideEvent *event) override
    {
        note(u"list hides"_s);
        sinceClosed.start();
        if (m_monitor)
            [NSEvent removeMonitor:m_monitor];
        m_monitor = nil;
        if (m_keyWatch)
            [NSNotificationCenter.defaultCenter removeObserver:m_keyWatch];
        m_keyWatch = nil;
        QWidget::hideEvent(event);
    }
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::KeyPress) {
            const int key = static_cast<QKeyEvent *>(event)->key();
            // Only these: what is typed for another program is nobody's business here.
            if (key == Qt::Key_Escape || key == Qt::Key_Up || key == Qt::Key_Down || key == Qt::Key_Return)
                note(u"key %1"_s.arg(QKeySequence(key).toString()));
            if (key == Qt::Key_Escape && isVisible()) {
                close();
                return true;
            }
        }
        return QWidget::eventFilter(watched, event);
    }

private:
    bool m_isNative;
    id m_monitor = nil;
    id m_keyWatch = nil;
};

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QApplication::setQuitOnLastWindowClosed(false);
    const QStringList arguments = QApplication::arguments();
    const auto option = [&](const QString &name) {
        return arguments.value(arguments.indexOf(name) + 1);
    };

    QMainWindow window;
    window.setWindowTitle(u"m27 main window"_s);
    window.resize(360, 200);
    window.setCentralWidget(new QLabel(u"The probe of M27. It ends by itself."_s));
    window.move(200, 500);
    window.show();
    // As desktop::followToCurrentSpace() does for High Raven's.
    native(&window).collectionBehavior |= NSWindowCollectionBehaviorMoveToActiveSpace;

    List list(option(u"--kind"_s));

    if (arguments.contains(u"--log"_s)) {
        logFile.setFileName(option(u"--log"_s));
        (void)logFile.open(QIODevice::WriteOnly);
    }

    NSStatusItem *item = [NSStatusBar.systemStatusBar statusItemWithLength:NSVariableStatusItemLength];
    item.button.title = @"M27";
    const auto iconPlace = [item] {
        const NSRect frame = item.button.window.frame;
        const CGFloat top = NSMaxY(NSScreen.screens.firstObject.frame);
        return QRectF(frame.origin.x, top - NSMaxY(frame), frame.size.width, frame.size.height).toRect();
    };
    const auto toggle = [&] {
        if (list.isVisible())
            list.close();
        // The press on the icon has closed it already, some 5 ms before it comes here.
        else if (sinceClosed.isValid() && sinceClosed.elapsed() < 200)
            note(u"the click that closed it"_s);
        else
            list.openAt(iconPlace());
    };
    auto *menu = [[NSMenu alloc] init];
    [menu addItemWithTitle:@"Quit the probe" action:@selector(terminate:) keyEquivalent:@""];
    auto *target = [[IconTarget alloc] init];
    target.clicked = [&](bool isRight) {
        note(u"icon: %1 click, list %2, closed %3 ms ago"_s.arg(
            isRight ? u"right"_s : u"left"_s, list.isVisible() ? u"open"_s : u"closed"_s,
            sinceClosed.isValid() ? QString::number(sinceClosed.elapsed()) : u"-"_s));
        if (!isRight) {
            toggle();
            return;
        }
        list.close();
        // The system places it and marks the icon. Only for this click, or a left one opens it too.
        item.menu = menu;
        [item.button performClick:nil];
        item.menu = nil;
    };
    item.button.target = target;
    item.button.action = @selector(click:);
    [item.button sendActionOn:NSEventMaskLeftMouseDown | NSEventMaskRightMouseDown];

    QObject::connect(&app, &QGuiApplication::applicationStateChanged, &app,
                     [](Qt::ApplicationState state) { note(u"app state %1"_s.arg(int(state))); });

    const auto rectOf = [](const QRect &r) { return QJsonArray{r.x(), r.y(), r.width(), r.height()}; };
    const auto state = [&] {
        NSWindow *popup = native(&list);
        return QJsonObject{
            {u"front"_s, QString::fromNSString(NSWorkspace.sharedWorkspace.frontmostApplication.bundleIdentifier)},
            {u"active"_s, bool(NSApp.active)},
            {u"policy"_s, int(NSApp.activationPolicy)},
            {u"list"_s, QJsonObject{{u"visible"_s, list.isVisible()},
                                    {u"key"_s, bool(popup.keyWindow)},
                                    {u"onSpace"_s, bool(popup.onActiveSpace)},
                                    {u"class"_s, QString::fromNSString(NSStringFromClass(popup.class))},
                                    {u"nonactivating"_s, bool(popup.styleMask & NSWindowStyleMaskNonactivatingPanel)},
                                    {u"level"_s, int(popup.level)},
                                    {u"behavior"_s, int(popup.collectionBehavior)},
                                    {u"place"_s, rectOf(list.geometry())},
                                    {u"row"_s, list.rows->currentRow()}}},
            {u"main"_s, QJsonObject{{u"visible"_s, window.isVisible()},
                                    {u"onSpace"_s, bool(native(&window).onActiveSpace)},
                                    {u"key"_s, bool(native(&window).keyWindow)}}},
            {u"icon"_s, rectOf(iconPlace())},
            {u"events"_s, std::exchange(events, {})}};
    };

    QLocalServer server;
    QLocalServer::removeServer(option(u"--socket"_s));
    if (arguments.contains(u"--socket"_s) && !server.listen(option(u"--socket"_s)))
        return 1;
    QObject::connect(&server, &QLocalServer::newConnection, &app, [&] {
        QLocalSocket *socket = server.nextPendingConnection();
        QObject::connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
        QObject::connect(socket, &QLocalSocket::readyRead, socket, [&, socket] {
            const QByteArray command = socket->readLine().trimmed();
            if (command == "toggle")
                toggle();
            else if (command == "accessory") { // as High Raven while it is hidden
                window.hide();
                [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
            } else if (command == "quit")
                QMetaObject::invokeMethod(&app, &QApplication::quit, Qt::QueuedConnection);
            socket->write(QJsonDocument(state()).toJson(QJsonDocument::Compact) + '\n');
            socket->disconnectFromServer();
        });
    });
    // However the script ends, nothing of this stays in the menu bar.
    QTimer::singleShot(std::chrono::minutes(arguments.contains(u"--log"_s) ? 60 : 1), &app, &QApplication::quit);
    return QApplication::exec();
}
