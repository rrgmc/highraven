import Board
import Meaning
import SwiftUI
import Testing
import UIKit

@testable import HighRaven

extension WindowTests {
    /// What a row has with each choice of a session layout, as VoiceOver says it, and how high it is.
    @MainActor
    @Suite(.serialized) struct SessionRowTests {
        private let moment = Moment(now: SampleBoard.now, zone: .gmt)

        private func session(_ id: String) throws -> Session { try #require(SampleBoard.busy.data.session(id)) }

        private func hidingAll(_ look: inout SessionLook) {
            look.status = .symbol
            (look.project, look.account, look.agent, look.machine) = (.hidden, .hidden, .hidden, .hidden)
            (look.progress, look.summary, look.branches) = (.hidden, false, .hidden)
            (look.pulls, look.context, look.lastActivity) = (.hidden, .hidden, false)
        }

        private func row(_ session: Session, _ list: ListLook, ground: RowGround? = nil) -> some View {
            SessionButton(session: session, ground: ground) {
                SessionRow(session: session, list: list, moment: moment)
            }
            .frame(width: 380)
        }

        private func listLook(_ change: (inout SessionLook) -> Void) -> ListLook {
            var look = SessionLook()
            change(&look)
            return ListLook(look, hasSeveralAccounts: true)
        }

        private func said(_ id: String, _ change: (inout SessionLook) -> Void) async throws -> String {
            try await said(try session(id), listLook(change))
        }

        private func said(_ session: Session, _ list: ListLook) async throws -> String {
            try await Spoken.text(of: row(session, list))
        }

        private func height(_ session: Session, _ change: (inout SessionLook) -> Void) throws -> Double {
            try #require(ImageRenderer(content: row(session, listLook(change))).uiImage).size.height
        }

        private func picture(_ session: Session, _ list: ListLook) throws -> Data {
            try #require(ImageRenderer(content: row(session, list)).uiImage?.pngData())
        }

        @Test func theStatusIsAWordOrASymbol() async throws {
            for look in SessionLook.Mark.allCases {
                func text(_ id: String) async throws -> String {
                    try await said(id) { $0.status = look }
                }
                let keys = try await text("claude:keys")
                #expect(keys.contains("Finished") && !keys.contains("PR blocked"), "\(keys)")
                #expect(try await text("claude:tests").contains("Working"))
                #expect(try await text("claude:search").contains("Needs you"))
            }
        }

        @Test func anApprovalHasWordsAndASymbolOfItsOwn() async throws {
            let asks = try session("claude:search")
            func waiting(_ reason: String) -> Session {
                var one = asks
                one.needs = Needs(json: ["reason": .text(reason), "message": .text("Go on?")])
                return one
            }
            for look in SessionLook.Mark.allCases {
                let text = try await said(waiting("approval"), listLook { $0.status = look })
                #expect(text.contains("Needs approval") && !text.contains("Needs you"), "\(text)")
                // The pictures differ too, not only what VoiceOver says.
                let list = listLook { $0.status = look }
                #expect(try picture(waiting("approval"), list) != picture(waiting("question"), list))
            }
        }

        /// The desktop's circle and label too. VoiceOver says a symbol as its label, so the pictures are
        /// compared.
        @Test func aStatusIsInWordsUnlessItsLayoutHasOnlyTheSymbol() throws {
            func picture(_ session: Session, _ status: SessionLook.Mark) throws -> Data {
                try self.picture(session, listLook { $0.status = status })
            }
            let both = SessionLook(json: ["status": .text("symbol_and_label")])
            let asks = try session("claude:search")
            #expect(asks.status.kind == .needsYou)
            for one in [asks, try session("claude:tests")] {
                #expect(try self.picture(one, listLook { $0 = both }) == picture(one, .label))
                #expect(try picture(one, .symbol) != picture(one, .label))
            }
        }

        @Test func aPillHasItsNameOrAnIconUnlessTheListIsGroupedByIt() async throws {
            let docs = try session("codex:docs")
            for field in SessionLook.Field.allCases {
                var list = listLook { ($0.project, $0.agent, $0.machine) = (field, field, field) }
                let text = try await said(docs, list)
                // The groups name them already.
                list.group = [.project, .agent, .machine]
                let grouped = try await said(docs, list)
                for pill in ["Project: example/docs", "Agent: Codex", "Machine: desk"] {
                    #expect(text.contains(pill) == (field != .hidden), "\(field): \(text)")
                    #expect(!grouped.contains(pill), "\(field): \(grouped)")
                }
            }
        }

        @Test func theProgressIsALineACountOrNothing() async throws {
            let line = try await said("claude:tests") { $0.progress = .line }
            #expect(line.contains("Share the database"), "\(line)")
            let count = try await said("claude:tests") { $0.progress = .count }
            #expect(count.contains("1 of 3 done"), "\(count)")
            func alone(_ progress: SessionLook.Progress) throws -> Double {
                try height(session("claude:tests")) {
                    hidingAll(&$0)
                    ($0.status, $0.progress) = (.label, progress)
                }
            }
            #expect(try alone(.count) < alone(.line))
            let left = try await said("claude:colors") { $0.progress = .count }
            #expect(left.contains("Tasks: 1 of 2 done"), "\(left)")
            for id in ["claude:tests", "claude:colors", "claude:links"] {
                #expect(!(try await said(id) { $0.progress = .hidden }.contains(" done")))
            }
        }

        /// The bar, the count and the time left. The summary then says what it does.
        @Test func theLineOfTheProgressCanGoWithoutText() async throws {
            var tests = try session("claude:tests")
            tests.summary = "All of them pass again."
            let line = try await said(tests, listLook { _ in })
            #expect(line.contains("Share the database") && !line.contains("pass again"), "\(line)")
            let numbers = try await said(tests, listLook { $0.progress = .numbers })
            #expect(numbers.contains("Progress: 1 of 3 done") && numbers.contains("pass again"), "\(numbers)")
            #expect(!numbers.contains("Share the database"), "\(numbers)")
            let less = try await said(tests, listLook { ($0.progress, $0.summary) = (.numbers, false) })
            #expect(!less.contains("pass again"), "\(less)")
            // What the time left waits for goes with the text.
            var links = try session("claude:links")
            links.progress?.after = "!123 merges"
            let shown = try #require(links.shownProgress(now: moment.now))
            #expect(shown.numbers == "~65% 13/20 · ∞ + 40 min", "\(shown.numbers)")
            #expect(!shown.spoken(moment, hasStep: false).contains("!123") && shown.spoken(moment).contains("!123"))
            // One that has only a text has no line.
            links.progress = SessionProgress(json: ["now": .text("The pages about maps")])
            #expect(try await said(links, listLook { _ in }).contains("The pages about maps"))
            #expect(!(try await said(links, listLook { $0.progress = .numbers }).contains("Progress")))
        }

        @Test func wideBarsOfAListEndAtOnePlace() throws {
            let (tests, links) = (try session("claude:tests"), try session("claude:links"))
            var rows = [SessionList.Row.session(tests, depth: 0)]
            let widest = WidestNumbers()
            func measured(_ progress: SessionLook.Progress, _ isWide: Bool = true) -> ListLook {
                widest.measured(
                    listLook {
                        // Only the bars are so wide then.
                        hidingAll(&$0)
                        ($0.progress, $0.wideBars) = (progress, isWide)
                    }, for: rows, moment: moment, size: .large)
            }
            #expect(measured(.line).numbersWidth == 0 && measured(.numbers, false).numbersWidth == 0)
            let short = measured(.numbers).numbersWidth
            #expect(short > 0)
            rows.append(.session(links, depth: 0))
            let long = measured(.numbers).numbersWidth
            #expect(long > short + 40)
            rows.removeLast()
            #expect(measured(.numbers).numbersWidth == long, "the bars do not grow back")
            let again = WidestNumbers().measured(measured(.numbers), for: rows, moment: moment, size: .large)
            #expect(again.numbersWidth == short, "in a list that opens")

            // The row is 380 wide, of which its margins take 32 and the icon 20.
            func end(_ session: Session, _ list: ListLook) throws -> Double { try barEnd(row(session, list)) }
            let both = [tests, links]
            let usual = try both.map { try end($0, measured(.line, false)) }
            #expect(usual == [96, 96], "\(usual)")
            #expect(try both.map { try end($0, measured(.line)) } == [197, 197], "half of the line")
            rows.append(.session(links, depth: 0))
            let ends = try both.map { try end($0, measured(.numbers)) }
            #expect(abs(ends[0] - (364 - 6 - long)) <= 1 && ends[0] == ends[1], "\(ends)")
        }

        /// The time left is not split between two lines beside the bar: it goes below, where there is more room.
        @Test func numbersThatDoNotFitBesideTheBarAreBelowIt() async throws {
            func promotion(_ seconds: Int) throws -> Session {
                var session = try session("claude:links")
                session.progress?.etaSeconds = seconds
                session.progressAt = moment.now
                return session
            }
            let (short, long) = (try promotion(60), try promotion(11 * 3600 + 58 * 60))
            func list(_ progress: SessionLook.Progress, isWide: Bool = false) -> ListLook {
                listLook {
                    hidingAll(&$0)
                    ($0.progress, $0.wideBars) = (progress, isWide)
                }
            }
            func large(_ session: Session, _ list: ListLook) -> some View {
                row(session, list).environment(\.dynamicTypeSize, .xxxLarge)
            }
            func height(_ view: some View) throws -> Double {
                try #require(ImageRenderer(content: view).uiImage).size.height
            }
            for progress in [SessionLook.Progress.line, .numbers] {
                let look = list(progress)
                #expect(try barEnd(row(long, look)) == 96, "with the usual text")
                let usual = try barEnd(large(short, look), from: 46)
                #expect(usual < 110, "\(progress): \(usual)")
                let over = try barEnd(large(long, look), from: 46)
                #expect(over == usual, "\(progress): as wide as the others, \(over)")
            }
            // The text beside the bar had two lines too.
            let heights = [try height(large(short, list(.line))), try height(large(long, list(.line)))]
            #expect(abs(heights[0] - heights[1]) <= 2, "\(heights)")
            // The wide bars of a list keep their half.
            let ends = try [short, long].map { try barEnd(large($0, list(.line, isWide: true)), from: 46) }
            #expect(abs(ends[0] - ends[1]) <= 1 && ends[0] < 210, "\(ends)")
            // VoiceOver says all of it once.
            let said = try await Spoken.text(of: large(long, list(.line)))
            #expect(said.contains("about 65%, 13 of 20 done") && !said.contains("~65%"), "\(said)")
        }

        /// Where the bar of a row ends, in points from the left. Nothing else there goes on for so long without a gap.
        /// `start` is on the bar, which begins further right beside a larger icon.
        private func barEnd(_ view: some View, from start: Int = 36) throws -> Double {
            let renderer = ImageRenderer(content: view.background(.white))
            renderer.scale = 1
            let image = try #require(renderer.cgImage)
            let (width, height) = (image.width, image.height)
            var pixels = [UInt8](repeating: 0, count: width * height * 4)
            let context = try #require(
                CGContext(
                    data: &pixels, width: width, height: height, bitsPerComponent: 8, bytesPerRow: width * 4,
                    space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue))
            context.draw(image, in: CGRect(x: 0, y: 0, width: width, height: height))
            var (longest, end) = (0, 0)
            for y in 0..<height {
                var run = 0
                for x in start..<width {
                    let at = (y * width + x) * 4
                    // The gaps between the steps are thinner than those between letters and words.
                    let isPlain = pixels[at..<(at + 3)].allSatisfy { $0 > 250 }
                    let isNextPlain = x + 2 >= width || pixels[(at + 8)..<(at + 11)].allSatisfy { $0 > 250 }
                    if isPlain && isNextPlain { break }
                    run = x - start + 1
                }
                if run > longest { (longest, end) = (run, start + run) }
            }
            return Double(end)
        }

        /// On the page of a session the two bars are apart, and a step that is done has not the color of the whole one.
        @Test func theBarsOfTheProgressAreToldApartOnThePage() throws {
            var shown = try #require(try session("claude:tests").shownProgress(now: moment.now))
            (shown.percent, shown.isGuess) = (70, true)
            func picture(_ look: ProgressBars.Look) throws -> UIImage {
                let bars = ProgressBars(progress: shown, look: look).frame(width: 300)
                return try #require(ImageRenderer(content: bars).uiImage)
            }
            #expect(try picture(.row).size.height == 11)
            #expect(try picture(.page).size.height == 24)
            let look = ProgressBars.Look.page
            let blue = ProgressBars.Look(height: look.height, stepsUnder: look.stepsUnder, gap: look.gap, done: .busy)
            #expect(try picture(look).pngData() != picture(blue).pngData())
        }

        /// A session with neither a list nor a report.
        private func followingChecks(_ shares: [Int]) -> ShownProgress {
            var shown = ShownProgress(secondsLeft: nil)
            (shown.source, shown.percent, shown.done, shown.total) = (.checks, 50, 2, 4)
            (shown.steps, shown.shares) = ([.completed, .failed, .inProgress, .pending], shares)
            return shown
        }

        /// One job that runs is orange, and fuller the further it is.
        @Test func aJobOfTheChecksIsFilled() throws {
            func picture(_ progress: ShownProgress) throws -> UIImage {
                try #require(ImageRenderer(content: ProgressBars(progress: progress, look: .row).frame(width: 300)).uiImage)
            }
            var tasks = followingChecks([])
            tasks.source = .tasks
            let pictures = try [
                picture(followingChecks([100, 100, 0, 0])), picture(followingChecks([100, 100, 50, 0])),
                picture(followingChecks([100, 100, 100, 0])), picture(tasks),
            ]
            #expect(Set(pictures.compactMap { $0.pngData() }).count == 4)
            #expect(pictures.allSatisfy { $0.size == pictures[0].size })
        }

        @Test func aSessionThatFollowsItsChecksHasTheirJobs() async throws {
            var session = try session("claude:tests")
            (session.state, session.tasks, session.progress) = (.finished, [], nil)
            var job = Checks.Job()
            (job.name, job.state, job.steps, job.stepsDone) = ("test", "running", 4, 2)
            var checks = Checks()
            (checks.state, checks.total, checks.running, checks.jobs) = ("running", 1, 1, [job])
            var tag = TagStatus()
            (tag.name, tag.checks, tag.polledAt) = ("v1.0.0", checks, moment.now)
            var repo = RepoStatus()
            (repo.repo, repo.tags) = ("github.com/owner/project", [tag])
            session.forge = [repo]
            #expect(session.shownProgress(now: moment.now)?.shares == [50])
            for progress in [SessionLook.Progress.line, .numbers, .count] {
                let said = try await said(session, listLook { $0.progress = progress })
                #expect(said.contains("CI: 0 of 1 jobs done"), "\(said)")
            }
        }

        /// As on the desktop, only where the bar and the numbers are without a text. Else it has a badge.
        @Test func aSessionThatStoppedBeforeItsListWasDoneHasAGrayBar() async throws {
            var stopped = try session("claude:colors")
            var checks = Checks()
            (checks.running, checks.etaSeconds) = (1, 1700)
            var pull = PullStatus()
            (pull.state, pull.checks, pull.polledAt) = ("open", checks, moment.now)
            var repo = RepoStatus()
            repo.pulls = [pull]
            stopped.forge = [repo]
            let numbers = try await said(stopped, listLook { $0.progress = .numbers })
            #expect(numbers.contains("Tasks: 1 of 2 done, at least 28 min left"), "\(numbers)")
            #expect(numbers.components(separatedBy: "1 of 2").count == 2, "the count shows once: \(numbers)")
            let line = try await said(stopped, listLook { $0.progress = .line })
            #expect(line.contains("Tasks: 1 of 2 done") && !line.contains("at least 28 min left, "), "\(line)")
            // What it asks has the place of the line, so the badge stays.
            stopped.state = .needsInput
            stopped.needs = Needs(json: ["message": .text("Which one?")])
            let asks = try await said(stopped, listLook { $0.progress = .numbers })
            #expect(asks.contains("Which one?") && asks.contains("Tasks: 1 of 2 done"), "\(asks)")
        }

        /// The list changed after the report, so both count. The badge shows only what the line does not say.
        @Test func aCountThatItsLineHasIsNotInABadgeToo() async throws {
            func reported(_ done: Int) throws -> Session {
                var session = try session("claude:colors")
                session.tasksAt = moment.now
                session.progress = SessionProgress(
                    json: ["percent": .integer(97), "guess": .bool(true), "done": .integer(done), "total": .integer(2)])
                session.progressAt = moment.now.adding(seconds: -600)
                return session
            }
            for progress in [SessionLook.Progress.line, .numbers] {
                let look = listLook { $0.progress = progress }
                let same = try await said(reported(1), look)
                #expect(same.contains("97%") && !same.contains("Tasks:"), "\(same)")
                let other = try await said(reported(0), look)
                #expect(other.contains("97%") && other.contains("Tasks: 1 of 2 done"), "\(other)")
            }
            // There is no line.
            let count = try await said(reported(1), listLook { $0.progress = .count })
            #expect(count.contains("Tasks: 1 of 2 done"), "\(count)")
        }

        @Test func theSummaryTheContextAndTheAgeCanGo() async throws {
            let full = try await said("claude:keys") { _ in }
            for part in ["Seven apps use", "118k", "48 min ago"] { #expect(full.contains(part), "\(full)") }
            let less = try await said("claude:keys") {
                ($0.summary, $0.context, $0.lastActivity) = (false, .hidden, false)
            }
            for part in ["Seven apps use", "118k", "48 min ago"] { #expect(!less.contains(part), "\(less)") }
            #expect(!(try await said("claude:keys") { $0.context = .from80 }.contains("118k")))
            #expect(try await said("claude:login") { $0.context = .from80 }.contains("171k"))
            // It then looks as it always does.
            let login = try session("claude:login")
            #expect(try picture(login, listLook { $0.context = .from80 }) == picture(login, listLook { _ in }))
        }

        @Test func eachBranchHasALineUpToANumber() async throws {
            let five = try await said("claude:keys") { $0.branches = .upTo5 }
            // Those with a problem come first, and say which.
            for part in ["#21 conflict", "#12 changes requested", "2 failed", "and 2 more"] {
                #expect(five.contains(part), "\(five)")
            }
            #expect(!five.contains("with a problem"))
            let two = try await said("claude:keys") { $0.branches = .upTo2 }
            #expect(two.contains("and 5 more, 2 with a problem"), "\(two)")
            let one = try await said("claude:keys") { _ in }
            // The one whose checks run.
            #expect(one.contains("#64 open") && !one.contains("conflict") && !one.contains("#21"), "\(one)")
            let keys = try session("claude:keys")
            #expect(
                try height(keys) { $0.branches = .upTo5 } > height(keys) { $0.branches = .upTo2 } + 40)
        }

        @Test func pullRequestsAndChecksCanBeOnlyWhatNeedsALook() async throws {
            let problem = try await said("claude:search") { $0.pulls = .problems }
            #expect(problem.contains("#42 changes requested") && !problem.contains("#40"), "\(problem)")
            #expect(!(try await said("claude:invoice") { $0.pulls = .problems }.contains("#38")))
            #expect(try await said("claude:invoice") { _ in }.contains("9 passed"))
            #expect(!(try await said("claude:invoice") { $0.pulls = .checksUnlessPassed }.contains("9 passed")))
            let running = try await said("claude:style") { $0.pulls = .checksUnlessPassed }
            #expect(running.contains("#7 open") && running.contains("2 running"), "\(running)")
            let places = try await said("claude:style") { $0.pulls = .hidden }
            #expect(places.contains("same-words") && !places.contains("#7"), "\(places)")
        }

        /// Whatever the branches show, which then have only their names.
        @Test func allPullRequestsCanBeOneLine() async throws {
            for branches in SessionLook.BranchesShown.allCases {
                let text = try await said("claude:keys") { ($0.pulls, $0.branches) = (.summary, branches) }
                for part in ["of the checks are done", "3 failed", "~3 min left", "1 in conflict"] {
                    #expect(text.contains(part), "\(branches): \(text)")
                }
                #expect(!text.contains("#21") && !text.contains("2 running"), "\(branches): \(text)")
            }
            func alone(_ session: Session, _ pulls: SessionLook.Pulls) throws -> Double {
                try height(session) {
                    hidingAll(&$0)
                    $0.pulls = pulls
                }
            }
            func lineOf(_ session: Session) throws -> Double { try alone(session, .summary) - alone(session, .hidden) }
            let keys = try session("claude:keys")
            // What has no room is said, and takes no second line.
            #expect(try lineOf(keys) > 0)
            #expect(try abs(lineOf(keys) - lineOf(session("claude:style"))) < 1)
            var none = keys
            (none.pulls, none.forge) = ([], [])
            #expect(try alone(none, .summary) == alone(none, .hidden))
        }

        @Test func aRowHasOneOfThreeSpacings() throws {
            let map = try session("claude:map")
            let heights = try RowsLook.Spacing.allCases.map { spacing in
                var list = ListLook()
                list.rows.spacing = spacing
                return try #require(ImageRenderer(content: row(map, list)).uiImage).size.height
            }
            #expect(heights[1] == heights[0] + 8 && heights[2] == heights[1] + 8)
        }

        /// The pills stand in the first line while they fit there, and else have a line of their own.
        @Test func theFirstLineAlwaysHasTheStatus() throws {
            var plain = Session(id: "claude:1")
            (plain.title, plain.machine, plain.state) = ("One", "laptop", .idle)
            plain.lastEventAt = SampleBoard.now
            let bare = try height(plain, hidingAll)
            let withPill = try height(plain) {
                hidingAll(&$0)
                $0.machine = .name
            }
            #expect(withPill < bare + 12)
            plain.machine = "a computer with a name that needs a line of its own"
            #expect(try height(plain) { _ in } > withPill + 12)
        }

        private func plain(_ title: String = "One") -> Session {
            var plain = Session(id: "claude:1")
            (plain.title, plain.project, plain.machine, plain.state) = (title, "example/shop", "laptop", .idle)
            plain.lastEventAt = SampleBoard.now
            return plain
        }

        private func hidingAllBeside(_ look: inout SessionLook) {
            hidingAll(&look)
            look.title = .beside
        }

        /// The circle, the title and the age. What else the first line has otherwise is below them, with the pills.
        @Test func aTitleBesideTheCircleSavesALine() async throws {
            let one = try height(plain()) {
                hidingAllBeside(&$0)
                $0.lastActivity = true
            }
            #expect(try one < height(plain(), hidingAll))
            #expect(one <= 42, "it has an empty line: \(one)")
            let withPill = try height(plain()) {
                hidingAllBeside(&$0)
                $0.machine = .name
            }
            #expect(withPill > one + 12)
            // Next to a label it stays on a line of its own.
            #expect(try height(plain()) { $0.title = .beside } == height(plain()) { _ in })
            // What needs a look is there in any case.
            let asking = try await said("claude:search", hidingAllBeside)
            for part in ["Needs you", "Add a search field", "Should the search also look"] {
                #expect(asking.contains(part), "\(asking)")
            }
            #expect(try await said("claude:export", hidingAllBeside).contains("5-hour limit, resets at 13:30"))
            #expect(try await said("claude:map", hidingAllBeside).localizedCaseInsensitiveContains("possibly stuck"))
        }

        private func count(_ part: String, in text: String) -> Int { text.components(separatedBy: part).count - 1 }

        /// No row is higher for it, and one without a project has the same place. The pill says the project, or else
        /// the picture.
        @Test func aProjectCanBeAPictureAtTheLeft() async throws {
            for change in [{ (_: inout SessionLook) in }, hidingAll, hidingAllBeside] {
                let without = listLook(change)
                var with = without
                with.look.projectPlace = .picture
                func height(_ list: ListLook, _ size: DynamicTypeSize) throws -> Double {
                    let content = row(plain(), list).dynamicTypeSize(size)
                    return try #require(ImageRenderer(content: content).uiImage).size.height
                }
                // Pills in large text need another line sooner, as the picture leaves them less width.
                let sizes: [DynamicTypeSize] =
                    without.look.machine == .hidden ? [.xSmall, .large, .xxxLarge, .accessibility3] : [.large]
                for size in sizes {
                    let heights = (try height(with, size), try height(without, size))
                    #expect(heights.0 == heights.1, "\(heights), \(size)")
                }
                #expect(try picture(plain(), with) != picture(plain(), without))
                let text = try await said(plain(), with)
                #expect(count("Project: example/shop", in: text) == 1, "\(text)")
                // The heading has it.
                with.group = [.project]
                #expect(!(try await said(plain(), with).contains("Project:")))
                var grouped = without
                grouped.group = [.project]
                #expect(try picture(plain(), with) == picture(plain(), grouped))
            }
        }

        /// The picture is only beside the status and the title, and the others have the whole width.
        @Test func theLinesBelowTheTitleBeginUnderThePicture() throws {
            let links = try session("claude:links")
            func end(_ isBeside: Bool, _ place: SessionLook.ProjectPlace) throws -> Double {
                let list = listLook {
                    hidingAll(&$0)
                    ($0.progress, $0.projectPlace) = (.numbers, place)
                    if isBeside { ($0.status, $0.title) = (.symbol, .beside) }
                }
                return try barEnd(row(links, list))
            }
            for isBeside in [true, false] { #expect(try end(isBeside, .picture) == end(isBeside, .pills)) }
        }

        /// Between the title and its badge. The row is no higher once it is seen.
        @Test func aProjectCanBeAfterTheTitle() async throws {
            for field in [SessionLook.Field.name, .icon] {
                for isBeside in [false, true] {
                    let list = listLook {
                        ($0.projectPlace, $0.project) = (.afterTitle, field)
                        if isBeside { ($0.status, $0.title) = (.symbol, .beside) }
                    }
                    var unseen = plain()
                    unseen.unseenSince = SampleBoard.now
                    let text = try await said(unseen, list)
                    #expect(text.contains("One, New since you last looked, Project: example/shop"), "\(text)")
                    #expect(count("Project: example/shop", in: text) == 1, "\(text)")
                    for length in stride(from: 10, through: 160, by: 6) {
                        var seen = plain(String(String(repeating: "Move words ", count: 20).prefix(length)))
                        seen.project = "example/a-long-name-of-a-project"
                        var news = seen
                        news.unseenSince = SampleBoard.now
                        let heights = try [seen, news].map {
                            try #require(ImageRenderer(content: row($0, list)).uiImage).size.height
                        }
                        #expect(heights[0] == heights[1], "\(length) letters")
                    }
                }
            }
            let hidden = try await said(plain(), listLook { ($0.projectPlace, $0.project) = (.afterTitle, .hidden) })
            #expect(!hidden.contains("Project:"), "\(hidden)")
        }

        @Test func aRowThatHidesAllStillSaysWhatNeedsALook() async throws {
            let asking = try await said("claude:search", hidingAll)
            #expect(asking.contains("Should the search also look"), "\(asking)")
            #expect(asking.contains("Add a search field") && !asking.contains("#42"), "\(asking)")
            #expect(try await said("claude:export", hidingAll).contains("5-hour limit, resets at 13:30"))
            #expect(try await said("claude:map", hidingAll).localizedCaseInsensitiveContains("possibly stuck"))
        }

        @Test func oneThatIsReadyToMergeSaysSo() async throws {
            var session = try session("claude:invoice")
            let ready = try await said(session, listLook(hidingAll))
            #expect(ready.contains("Finished") && ready.contains("Ready to merge"), "\(ready)")
            // It may still merge it.
            session.work?.isLeft = false
            #expect(try await !said(session, listLook(hidingAll)).contains("Ready to merge"))
        }

        @Test func oneThatFinishedWithAllMergedSaysSo() async throws {
            var session = try session("claude:start")
            let merged = try await said(session, listLook(hidingAll))
            #expect(merged.contains("Finished") && merged.contains("Merged"), "\(merged)")
            session.work = nil
            #expect(try await !said(session, listLook(hidingAll)).contains("Merged"))
        }

        @Test func oneWhoseTagPassedOrThatPushedSaysSo() async throws {
            var session = try session("claude:start")
            session.work = WorkStatus(.tagPassed, isLeft: true, tag: "cli/v1.4.0")
            let tagged = try await said(session, listLook(hidingAll))
            #expect(tagged.contains("Finished") && tagged.contains("v1.4.0 passed"), "\(tagged)")
            session.work = WorkStatus(.pushed, branch: "main", isLeft: true)
            #expect(try await said(session, listLook(hidingAll)).contains("Pushed to main"))
        }

        @Test func oneThatIsSetAsideSaysSo() async throws {
            var aside = try session("claude:search")
            aside.status = SessionStatus(.setAside)
            #expect(try await said(aside, ListLook()).contains("Set aside"))
            // It has no edge.
            #expect(try colors(row(aside, listLook(hidingAll)), [1]) == [[255, 255, 255]])
        }

        // MARK: Levels and switches

        /// Of names that no app knows.
        private let levels = AttentionChoices(
            levels: [
                AttentionChoice(id: "usual", name: "Usual", icon: "lucide:bell", isDefault: true),
                AttentionChoice(id: "asleep", name: "Asleep", about: "Tells of nothing.", icon: "lucide:bell-off"),
            ], switches: [AttentionChoice(id: "starred", name: "Starred", about: "I like it.", icon: "lucide:none")])

        private func marked(
            _ id: String, _ level: String = "asleep", note: String = "", counts: Bool = false, dimmed: Bool = false
        ) throws -> Session {
            var session = try session(id)
            session.attention = SessionAttention(
                level: level, note: note, since: SampleBoard.now.adding(seconds: -12 * 86_400), counts: counts,
                isDimmed: dimmed)
            return session
        }

        private func saidWithLevels(_ session: Session, _ change: (inout SessionLook) -> Void = { _ in }) async throws
            -> String
        {
            try await Spoken.text(of: row(session, listLook(change)).environment(\.attention, levels))
        }

        @Test func voiceOverSaysTheLevelTheNoteAndTheSwitches() async throws {
            var session = try marked("claude:keys", note: "waits for the bank")
            session.switches = ["starred", "for_the_team"]
            for hidesAll in [false, true] {
                let text = try await saidWithLevels(session) { if hidesAll { hidingAll(&$0) } }
                #expect(
                    text.contains(
                        "Attention: Asleep for 12 days: waits for the bank, Marked as Starred, Marked as For the team"),
                    "\(text)")
                #expect(text.components(separatedBy: "waits for the bank").count == 2, "once: \(text)")
            }
            #expect(!(try await saidWithLevels(try self.session("claude:keys")).contains("Usual")))
            // One of a newer collector, or before the list is loaded.
            let unknown = try await saidWithLevels(try marked("claude:keys", "later_on"))
            #expect(unknown.contains("Later on for 12 days"), "\(unknown)")
        }

        /// The star of a favorite once had a line to itself. VoiceOver reads them from the left to the right.
        @Test func theIconsAreAfterTheTitle() async throws {
            for change in [{ _ in }, hidingAll, hidingAllBeside] as [(inout SessionLook) -> Void] {
                let look: (inout SessionLook) -> Void = {
                    change(&$0)
                    ($0.projectPlace, $0.project) = (.afterTitle, .icon)
                }
                var one = plain()
                let without = try height(one, look)
                one.attention = SessionAttention(
                    level: "asleep", note: "", since: SampleBoard.now, counts: false, isDimmed: false)
                one.switches = ["starred"]
                #expect(try height(one, look) == without, "they take no line")
                let text = try await saidWithLevels(one, look)
                let parts = ["One", "Project: example/shop", "Attention: Asleep", "Marked as Starred"]
                let places = try parts.map { try #require(text.range(of: $0), "\(text)").lowerBound }
                #expect(places == places.sorted(), "\(text)")
                // A long title leaves room for them, and is no higher once the session is seen.
                for length in stride(from: 10, through: 160, by: 6) {
                    var seen = one
                    seen.title = String(String(repeating: "Move words ", count: 20).prefix(length))
                    var news = seen
                    news.unseenSince = SampleBoard.now
                    #expect(try height(seen, look) == height(news, look), "\(length) letters")
                }
            }
        }

        /// No layout hides the pencil, and it is the first of them.
        @Test func aTitleOfMineHasAPencil() async throws {
            var one = plain()
            one.attention = SessionAttention(level: "asleep")
            var renamed = one
            (renamed.isRenamed, renamed.originalTitle) = (true, "Uno")
            for change in [{ _ in }, hidingAll, hidingAllBeside] as [(inout SessionLook) -> Void] {
                #expect(try height(renamed, change) == height(one, change), "it takes no line")
                let text = try await saidWithLevels(renamed, change)
                let places = try ["One", "Renamed, was “Uno”", "Attention: Asleep"].map {
                    try #require(text.range(of: $0), "\(text)").lowerBound
                }
                #expect(places == places.sorted(), "\(text)")
            }
            #expect(!(try await saidWithLevels(one).contains("Renamed")))
            // Its agent had given it none.
            renamed.originalTitle = ""
            #expect(try await saidWithLevels(renamed).contains("Renamed, had no title"))
            let page = try await Spoken.text(
                of: AttentionLines(session: renamed, moment: moment).environment(\.attention, levels))
            #expect(page == "Renamed, had no title, Asleep", "\(page)")
        }

        @Test func voiceOverCanRename() async throws {
            func actions(_ session: Session, _ change: (inout BoardState) -> Void = { _ in }) async throws -> [String] {
                var state = SampleBoard.busy
                change(&state)
                return try await Spoken.actions(
                    of: row(session, ListLook()).environment(\.parts, Sample.now.parts(SampleBoard(state)))
                        .environment(\.menuOffer, MenuOffer(state)))
            }
            let plain = try await actions(try session("claude:keys"))
            #expect(plain.contains("Rename…") && !plain.contains("Restore Original Title"), "\(plain)")
            let renamed = try session("claude:links")
            #expect(try await actions(renamed).contains("Restore Original Title"))
            #expect(!(try await actions(renamed) { $0.data.canRename = false }.contains("Rename…")))
        }

        /// With the collector's own list: said in the row and on the page, and off with one action.
        @Test func aFavoriteIsSaid() async throws {
            var session = try session("claude:keys")
            session.switches = ["favorite"]
            let choices = SampleBoard.busy.data.attention
            let text = try await Spoken.text(
                of: row(session, listLook { hidingAll(&$0) }).environment(\.attention, choices))
            #expect(text.contains("Marked as Favorite"), "\(text)")
            let page = try await Spoken.text(
                of: AttentionLines(session: session, moment: moment).environment(\.attention, choices))
            #expect(page == "Favorite", "\(page)")
            let actions = try await Spoken.actions(
                of: row(session, ListLook()).environment(\.parts, Sample.now.parts(SampleBoard(SampleBoard.busy)))
                    .environment(\.menuOffer, MenuOffer(SampleBoard.busy)))
            #expect(actions.contains("Turn off Favorite") && actions.contains("Turn on Ongoing"), "\(actions)")
        }

        @Test func theNoteHasThePlaceOfTheSummary() async throws {
            let session = try marked("claude:keys", note: "waits for the bank")
            #expect(!(try await saidWithLevels(session).contains("Seven apps use")))
            #expect(try await saidWithLevels(try marked("claude:keys")).contains("Seven apps use"))
            // A line of its own only where summaries show, and below what a session asks.
            #expect(try height(session) { $0.summary = false } < height(session) { _ in })
            let asks = try marked("claude:search", note: "waits for the bank")
            #expect(try height(asks) { _ in } > height(marked("claude:search")) { _ in } + 10)
        }

        /// Beside the title in every layout, spoken with its kind and its age.
        @Test func oneThatSentANotificationHasABell() async throws {
            let session = try session("claude:search")
            func said(at now: Instant) async throws -> String {
                let row = SessionRow(
                    session: session, list: listLook(hidingAll), moment: Moment(now: now, zone: .gmt),
                    notice: SampleBoard.busy.notices.of(session.id, now: now))
                return try await Spoken.text(of: row.frame(width: 380))
            }
            let text = try await said(at: SampleBoard.now)
            #expect(text.contains("Sent a notification: Needs input, 3 min ago"), "\(text)")
            #expect(!(try await said(at: SampleBoard.now.adding(seconds: 120)).contains("Sent a notification")))
        }

        /// The colors stand out only while it counts, whatever the level is called.
        @Test func oneThatDoesNotCountHasNoEdge() throws {
            let white: [UInt8] = [255, 255, 255]
            func edge(_ session: Session) throws -> [UInt8] {
                try #require(try colors(row(session, listLook(hidingAll)), [1]).first)
            }
            for id in ["claude:search", "claude:export"] {
                #expect(try edge(marked(id)) == white && edge(marked(id, counts: true, dimmed: true)) != white)
            }
            // A pull request does not wait for an answer, so only one that is out of the way hides it.
            #expect(try edge(marked("claude:keys")) != white && edge(marked("claude:keys", dimmed: true)) == white)
            for id in ["claude:search", "claude:export"] { #expect(Tone(try marked(id)) == .neutral, "\(id)") }
            #expect(Tone(try marked("claude:search", counts: true)) == .attention)
        }

        /// Green says that CI is done: what passed is blue while others run or wait.
        @Test func whatPassedIsGreenOnceNoCheckRuns() {
            func tone(_ change: (inout Checks) -> Void) -> Tone {
                var checks = Checks()
                checks.passed = 8
                change(&checks)
                return Tone(passedIn: checks)
            }
            #expect(tone { $0.running = 1 } == .busy)
            #expect(tone { $0.queued = 1 } == .busy)
            #expect(tone { _ in } == .good)
            #expect(tone { $0.failed = 1 } == .good)
        }

        /// The one is behind the row and the other in its text, so both show.
        @Test func aFadedSessionCanHaveTheHighlight() throws {
            func picture(_ session: Session, _ strength: Double?) throws -> Data {
                let row = SessionRow(session: session, list: listLook { _ in }, moment: moment).frame(width: 400)
                    .background { strength.map { RowGround(isLatest: true).fill($0) } }
                return try #require(ImageRenderer(content: row).uiImage?.pngData())
            }
            let (plain, dimmed) = (try marked("claude:keys"), try marked("claude:keys", dimmed: true))
            for strength in [nil, 0.5, 1] {
                #expect(try picture(plain, strength) != picture(dimmed, strength), "\(String(describing: strength))")
            }
            #expect(try picture(dimmed, 1) != picture(dimmed, 0.5) && picture(dimmed, 0) == picture(dimmed, nil))
        }

        /// What a row has as a menu for the finger.
        @Test func voiceOverHasTheChoicesAsActions() async throws {
            let board = SampleBoard(SampleBoard.busy)
            board.state.data.attention = levels
            let parts = Sample.now.parts(board)
            func actions(_ session: Session, _ state: BoardState) async throws -> [String] {
                try await Spoken.actions(
                    of: row(session, ListLook()).environment(\.parts, parts).environment(\.menuOffer, MenuOffer(state)))
            }
            let usual = try await actions(try session("claude:keys"), board.state)
            #expect(usual.contains("Attention: Asleep") && usual.contains("Turn on Starred"), "\(usual)")
            #expect(!usual.contains("Attention: Usual") && !usual.contains("Note…"), "\(usual)")
            var held = try marked("claude:keys")
            held.switches = ["starred"]
            let asleep = try await actions(held, board.state)
            for name in ["Attention: Usual", "Note…", "Turn off Starred"] {
                #expect(asleep.contains(name), "\(asleep)")
            }
            var offline = board.state
            offline.link = .closed
            #expect(!(try await actions(held, offline).contains("Attention: Usual")))
        }

        @Test func thePageSaysTheLevelAndTheSwitchesInWords() async throws {
            var session = try marked("claude:keys", note: "waits for the bank")
            session.switches = ["starred"]
            let lines = AttentionLines(session: session, moment: moment).environment(\.attention, levels)
            let text = try await Spoken.text(of: lines)
            #expect(text == "Asleep for 12 days: waits for the bank, Starred", "\(text)")
        }

        /// A flag, also until the icons are read. The ones of today are all there.
        @Test func anUnknownIconIsAFlag() async throws {
            await PillIcons.shared.read()
            #expect(PillIcons.shared.icon("lucide:no-such-icon") == nil)
            for name in ["bell-ring", "bell", "circle-pause", "bell-off", "infinity", "star"] {
                #expect(PillIcons.shared.icon("lucide:\(name)") != nil, "\(name)")
            }
            func picture(_ id: String) throws -> Data {
                try #require(ImageRenderer(content: ChoiceIcon(id, size: 40)).uiImage?.pngData())
            }
            #expect(try picture("lucide:no-such-icon") == picture(""))
            #expect(try picture("lucide:bell-off") != picture(""))
        }

        /// Of the first points from the left, in the middle of the row.
        private func colors(_ content: some View, _ points: [Int]) throws -> [[UInt8]] {
            let image = try #require(ImageRenderer(content: content.background(.white)).cgImage)
            var pixels = [UInt8](repeating: 0, count: image.width * image.height * 4)
            let context = try #require(
                CGContext(
                    data: &pixels, width: image.width, height: image.height, bitsPerComponent: 8,
                    bytesPerRow: image.width * 4, space: CGColorSpaceCreateDeviceRGB(),
                    bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue))
            context.draw(image, in: CGRect(x: 0, y: 0, width: image.width, height: image.height))
            return points.map { x in
                let at = (image.height / 2 * image.width + x) * 4
                return Array(pixels[at..<at + 3])
            }
        }

        /// Only what surely needs me has a solid badge. The words of all are the same without their colors.
        @Test func whatNeedsMeHasASolidBadge() throws {
            func hasSolid(_ session: Session, _ list: ListLook = ListLook()) throws -> Bool {
                let image = try #require(ImageRenderer(content: row(session, list).background(.white)).cgImage)
                return try pixels(of: image).contains([0xB4, 0x53, 0x09])
            }
            let asks = try session("claude:search")
            #expect(try hasSolid(asks))
            #expect(try !hasSolid(asks, listLook { $0.status = .symbol }))
            var guess = asks
            guess.stateConfidence = .inferred
            #expect(try !hasSolid(guess))
            #expect(try !hasSolid(try marked("claude:search")))
            #expect(try !hasSolid(try session("claude:tests")))
        }

        private func pixels(of image: CGImage) throws -> Set<[UInt8]> {
            var bytes = [UInt8](repeating: 0, count: image.width * image.height * 4)
            let context = try #require(
                CGContext(
                    data: &bytes, width: image.width, height: image.height, bitsPerComponent: 8,
                    bytesPerRow: image.width * 4, space: CGColorSpace(name: CGColorSpace.sRGB)!,
                    bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue))
            context.draw(image, in: CGRect(x: 0, y: 0, width: image.width, height: image.height))
            return Set(stride(from: 0, to: bytes.count, by: 4).map { Array(bytes[$0..<$0 + 3]) })
        }

        @Test func theEdgeStaysAndTheGroundIsBehindTheRow() throws {
            let asking = try session("claude:search")
            let bare = listLook(hidingAll)
            let white: [UInt8] = [255, 255, 255]
            let plain = try colors(row(asking, bare), [1, 10])
            #expect(plain[0] != white && plain[1] == white)
            let striped = try colors(row(asking, bare, ground: RowGround(isStriped: true)), [1, 10])
            let latest = try colors(row(asking, bare, ground: RowGround(isStriped: true, isLatest: true)), [1, 10])
            #expect(striped[1] != white && latest[1] != white && striped[1] != latest[1])
            let mine = try colors(row(asking, bare, ground: RowGround(needsMe: true)), [1, 10])
            #expect(mine[1] != white && mine[1] != striped[1] && mine[1] != latest[1] && mine[0] != mine[1])
            // The rows of all lists can go without the edge.
            var without = bare
            without.rows.edges = false
            #expect(try colors(row(asking, without), [1, 10]) == [white, white])
        }
    }
}
