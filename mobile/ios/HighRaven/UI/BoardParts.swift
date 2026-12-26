import Board
import Meaning
import SwiftUI
import UIKit

/// What the screens of the board share, whatever board it is.
@MainActor
final class BoardParts {
    let board: any SessionBoard
    let look: BoardLook
    let desk: SessionDesk
    let marks: SessionMarks
    let menu: MenuDesk
    let views: ViewList
    /// Every change of my views goes through it.
    let viewDesk: ViewDesk
    /// How the sessions look in the views.
    let layouts: LayoutDesk
    let settings: AppSettings
    /// What the views of the activity and of the notifications show.
    let feeds: FeedDesks
    let hours: HoursDesks
    let links: Links
    /// Says something once.
    let say: (String) -> Void
    /// Told of each session that the user opens, also when its details were open already, and also in its agent's
    /// app.
    private let opened: (SessionTarget) -> Void

    init(
        board: any SessionBoard, views: ViewList, layouts: LayoutList, settings: AppSettings,
        look: BoardLook = BoardLook(),
        say: @escaping (String) -> Void = { _ in }, opened: @escaping (SessionTarget) -> Void = { _ in }
    ) {
        self.board = board
        self.views = views
        self.settings = settings
        self.look = look
        self.say = say
        self.opened = opened
        feeds = FeedDesks(board)
        hours = HoursDesks(board)
        let desk = SessionDesk(board)
        self.desk = desk
        marks = SessionMarks(board) { desk.tryAgain() }
        menu = MenuDesk(board, details: desk)
        let viewDesk = ViewDesk(views, look: look) {
            say("The change to your views could not be stored on this device. It lasts until the app ends.")
        }
        self.viewDesk = viewDesk
        self.layouts = LayoutDesk(layouts, views: views, notStored: viewDesk.sayNotStored)
        links = Links(say: say)
    }

    /// The details of a session, over the list or beside it.
    func open(_ target: SessionTarget) {
        opened(target)
        show(target)
    }

    /// The same by the app's own wish, as when it comes back to where one was. That is no look at it, so the
    /// session stays unseen.
    func show(_ target: SessionTarget) {
        // A tap on a notice comes also while a page is open.
        closePages()
        if desk.open?.target == target { return }
        look.tops[SessionPage.list] = nil
        desk.open(target)
    }

    /// Of the collector that shows.
    func open(_ session: Session) {
        open(target(session))
    }

    /// It is opened in its agent's app, which is a look too: news may have come since its page was opened.
    func openedElsewhere(_ session: Session) { opened(target(session)) }

    private func target(_ session: Session) -> SessionTarget {
        SessionTarget(session.id, of: board.state.collector?.fingerprint)
    }

    /// Whether a page or a question about a session or a view is open over the board.
    var hasPage: Bool {
        menu.page != nil || viewDesk.page != nil || viewDesk.leaving != nil || look.showsScreenSettings
    }

    /// What is open over the board makes room for something else.
    func closePages() {
        menu.close()
        viewDesk.close()
        viewDesk.keep()
        look.showsScreenSettings = false
    }

    /// Each change starts from what is stored by then.
    func changeBoard(_ how: (inout BoardChoice) -> Void) {
        var board = settings.board
        how(&board)
        if board != settings.board && !settings.change(board: board) { sayNotStored() }
    }

    private func sayNotStored() {
        say("The change could not be stored on this device. It lasts until the app ends.")
    }
}

extension EnvironmentValues {
    /// Nil only in a view that is looked at alone.
    @Entry var parts: BoardParts?
}

/// Opens a link of another computer, once it was looked at.
@MainActor
final class Links {
    private let say: (String) -> Void

    init(say: @escaping (String) -> Void) {
        self.say = say
    }

    /// In the app that the link belongs to, or in the browser.
    func open(_ kind: LinkKind, _ link: String) {
        guard mayOpen(kind, link), let url = URL(string: link, encodingInvalidCharacters: false) else { return }
        UIApplication.shared.open(url) { [say] isOpen in
            if !isOpen { say("This device has no app that opens \(link)") }
        }
    }
}
