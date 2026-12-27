package com.rangelreale.highraven.meaning

import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive

/**
 * How a session looks in a list: which parts it has, and how each one shows (docs/milestones.md, M24).
 * At first it is as in the built-in layout Full.
 *
 * The keys and values are those of the desktop (docs/design.md, "The file"). What this version does
 * not know, or does not offer, shows as in Full and is written back: the places of the title and the state, the
 * working time, the bar of the context and the place of the pills are only the desktop's.
 */
data class SessionLook(
    val state: Mark = Mark.Label,
    val status: Mark = Mark.Label,
    val project: Field = Field.UnlessGrouped,
    val account: Field = Field.UnlessGrouped,
    val agent: Field = Field.Hidden,
    val machine: Field = Field.UnlessGrouped,
    val progress: Progress = Progress.Segments,
    val summary: Boolean = true,
    val repositories: Repositories = Repositories.OneLine,
    /** Of [Repositories.AtMost]. The desktop has up to 20: see [mostBranches]. */
    val mostRepositories: Int = 3,
    val pulls: Pulls = Pulls.All,
    /** Of the pull requests and branches that show. */
    val checks: ChecksShown = ChecksShown.Always,
    val context: Context = Context.Pie,
    val lastActivity: Boolean = true,
    val spacing: Spacing = Spacing.Tight,
    /** The session of each group that was active last. */
    val highlightsLatest: Boolean = false,
    /** Some seconds after its last activity: see [Highlight]. */
    val highlightFades: Boolean = true,
    /** Every other row a little darker. */
    val stripes: Boolean = false,
) {
    enum class Mark(override val wire: String) : Named {
        Label("label"),

        /** Only the colored shape. */
        Symbol("symbol"),
        Hidden("hidden"),
    }

    /** A pill of what the session belongs to. */
    enum class Field(override val wire: String) : Named {
        Always("always"),

        /** The account: and only when the collector has several. */
        UnlessGrouped("unless_grouped"),

        /** Without its name, and unless the list is grouped by it. */
        Icon("icon"),
        Hidden("hidden"),
    }

    enum class Progress(override val wire: String) : Named {
        /** A bar with a piece for each step, and the step. Whole where there are too many, or no count. */
        Segments("segments"),

        /** A whole bar with the percentage, and the step. */
        Bar("bar"),

        /** "4/6" */
        Count("count"),
        Hidden("hidden"),
        ;

        /** The step has a line of its own. */
        val hasLine: Boolean get() = this == Segments || this == Bar
    }

    enum class Repositories(override val wire: String) : Named {
        /** One repository with one pull request, and "+2" for the others. The desktop does not know it. */
        OneLine("one_line"),
        AtMost("at_most"),
        Hidden("hidden"),

        /** Not offered here, as one session could fill the screen: see [mostBranches]. */
        All("all"),
    }

    /** A problem is a conflict, a request for changes, or a failed check. */
    enum class Pulls(override val wire: String) : Named {
        All("all"),
        Problems("problems"),
        Hidden("hidden"),
    }

    enum class ChecksShown(override val wire: String) : Named {
        Always("always"),
        UnlessPassed("unless_passed"),
        Hidden("hidden"),
    }

    enum class Context(override val wire: String) : Named {
        /** A small one, and the percentage beside it. */
        Pie("pie"),
        Number("number"),

        /** The number, from 80%. */
        From80("from_80"),
        Hidden("hidden"),
    }

    enum class Spacing(override val wire: String) : Named {
        Tight("tight"),
        Medium("medium"),
        Wide("wide"),
    }

    /** How many branches have a line of their own, or null when they have none. Never more than are offered here. */
    val mostBranches: Int?
        get() = when (repositories) {
            Repositories.AtMost -> mostRepositories.coerceAtMost(MOST_BRANCHES)
            Repositories.All -> MOST_BRANCHES
            Repositories.OneLine, Repositories.Hidden -> null
        }

    /** Of one of the [PILL_LEVELS]. The other levels have no pill. */
    fun fieldAt(level: GroupLevel): Field = when (level) {
        GroupLevel.Project -> project
        GroupLevel.Account -> account
        GroupLevel.Agent -> agent
        GroupLevel.Machine -> machine
        GroupLevel.Category, GroupLevel.Status, GroupLevel.State, GroupLevel.Attention -> Field.Hidden
    }

    fun shows(checks: Checks?): Boolean = checks != null && when (this.checks) {
        ChecksShown.Always -> true
        ChecksShown.UnlessPassed -> checks.isRunning || checks.failed > 0
        ChecksShown.Hidden -> false
    }

    /** Over [stored], what was read. A choice that is still the same stays as it was written there. */
    fun toJson(stored: JsonObject = NoJson): JsonObject {
        val before = fromJson(stored).written
        return JsonObject(stored + written.filter { (key, value) -> key !in stored || before[key] != value })
    }

    private val written: Map<String, JsonPrimitive>
        get() = mapOf(
            "state" to JsonPrimitive(state.wire),
            "status" to JsonPrimitive(status.wire),
            "project" to JsonPrimitive(project.wire),
            "account" to JsonPrimitive(account.wire),
            "agent" to JsonPrimitive(agent.wire),
            "machine" to JsonPrimitive(machine.wire),
            "progress" to JsonPrimitive(progress.wire),
            "summary" to JsonPrimitive(summary),
            "repositories" to JsonPrimitive(repositories.wire),
            "most_repositories" to JsonPrimitive(mostRepositories),
            "pulls" to JsonPrimitive(pulls.wire),
            "checks" to JsonPrimitive(checks.wire),
            "context" to JsonPrimitive(context.wire),
            "last_activity" to JsonPrimitive(lastActivity),
            "spacing" to JsonPrimitive(spacing.wire),
            "highlight_latest" to JsonPrimitive(highlightsLatest),
            "highlight_fades" to JsonPrimitive(highlightFades),
            "stripes" to JsonPrimitive(stripes),
        )

    companion object {
        /** The most branches with a line that a layout offers here. */
        const val MOST_BRANCHES = 5

        /** The same on the desktop, whose number is kept. */
        private const val MOST_ON_DESKTOP = 20L

        fun fromJson(json: JsonObject): SessionLook {
            val full = SessionLook()
            return SessionLook(
                state = named<Mark>(json.text("state")) ?: full.state,
                status = named<Mark>(json.text("status")) ?: full.status,
                project = named<Field>(json.text("project")) ?: full.project,
                account = named<Field>(json.text("account")) ?: full.account,
                agent = named<Field>(json.text("agent")) ?: full.agent,
                machine = named<Field>(json.text("machine")) ?: full.machine,
                progress = named<Progress>(json.text("progress")) ?: full.progress,
                summary = json.flagOrNull("summary") ?: full.summary,
                repositories = named<Repositories>(json.text("repositories")) ?: full.repositories,
                mostRepositories = json.longOrNull("most_repositories")?.takeIf { it in 1..MOST_ON_DESKTOP }?.toInt()
                    ?: full.mostRepositories,
                pulls = named<Pulls>(json.text("pulls")) ?: full.pulls,
                checks = named<ChecksShown>(json.text("checks")) ?: full.checks,
                context = named<Context>(json.text("context")) ?: full.context,
                lastActivity = json.flagOrNull("last_activity") ?: full.lastActivity,
                spacing = named<Spacing>(json.text("spacing")) ?: full.spacing,
                highlightsLatest = json.flagOrNull("highlight_latest") ?: full.highlightsLatest,
                highlightFades = json.flagOrNull("highlight_fades") ?: full.highlightFades,
                stripes = json.flagOrNull("stripes") ?: full.stripes,
            )
        }
    }
}
