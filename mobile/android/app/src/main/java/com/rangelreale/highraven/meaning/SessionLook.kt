package com.rangelreale.highraven.meaning

import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive

/**
 * How a session looks in a list: which parts it has, and how each one shows (docs/design.md, "The choices").
 * At first it is as in the built-in layout Full. How the rows themselves look is [RowsLook], for all lists.
 *
 * The keys and values are those of the desktop (docs/design.md, "The file"). What this version does
 * not know, or does not offer, shows as in Full and is written back: the place of the pills, the working
 * time and a line for every branch are only the desktop's.
 */
data class SessionLook(
    /** The desktop can show both, and here that is a label. */
    val status: Mark = Mark.Label,
    /** Has an effect only with [Mark.Symbol]: see [isTitleBeside]. */
    val title: Title = Title.Below,
    val project: Field = Field.Name,
    val account: Field = Field.Name,
    val agent: Field = Field.Hidden,
    val machine: Field = Field.Name,
    val projectPlace: ProjectPlace = ProjectPlace.Pills,
    val progress: Progress = Progress.Line,
    /** The bars of the progress take what their line has left, and those of a list are all as wide as each other. */
    val wideBars: Boolean = false,
    val branches: Branches = Branches.OneLine,
    val pulls: Pulls = Pulls.All,
    val context: Context = Context.Pie,
    val summary: Boolean = true,
    val lastActivity: Boolean = true,
) {
    /** Whether the title is in the first line. A label leaves too little room for it there. */
    val isTitleBeside: Boolean get() = title == Title.Beside && status == Mark.Symbol

    /** Whether there is a line for the bars. */
    val hasProgressLine: Boolean get() = progress == Progress.Line || progress == Progress.Numbers

    enum class Mark(override val wire: String) : Named {
        Label("label"),

        /** Only the colored shape. */
        Symbol("symbol"),
    }

    enum class Title(override val wire: String) : Named {
        /** On a line of its own, under the status. */
        Below("below"),

        /** In the first line, after the status. */
        Beside("beside"),
    }

    enum class ProjectPlace(override val wire: String) : Named {
        /** With the other pills. */
        Pills("pills"),

        /** There, and as a picture before all lines, also when its pill is hidden. */
        Picture("picture"),

        /** In place of its pill. */
        AfterTitle("after_title"),
    }

    /** A pill of what the session belongs to. When it is left out anyway: see [pillsOf]. */
    enum class Field(override val wire: String) : Named {
        Name("name"),

        /** Without its name. */
        Icon("icon"),
        Hidden("hidden"),
    }

    enum class Progress(override val wire: String) : Named {
        /** A bar with a piece for each step, and the step. Whole where there are too many, or no count. */
        Line("line"),

        /** The same without the step: the bar, "4/6" and the time left. */
        Numbers("numbers"),

        /** "4/6" */
        Count("count"),
        Hidden("hidden"),
    }

    enum class Branches(
        override val wire: String,
        /** How many have a line of their own, or null when they have none. */
        val most: Int? = null,
    ) : Named {
        /** One repository with one pull request, and "+2" for the others. The desktop does not know it. */
        OneLine("one_line"),
        UpTo1("up_to_1", 1),
        UpTo2("up_to_2", 2),
        UpTo3("up_to_3", 3),
        UpTo5("up_to_5", 5),
        Hidden("hidden"),
    }

    /** And their checks. A problem is a conflict, a request for changes, or a failed check. */
    enum class Pulls(override val wire: String) : Named {
        All("all"),

        /** All of them, with the checks that run or failed. */
        ChecksUnlessPassed("checks_unless_passed"),

        /** Only those with one, also with the checks that run or failed. */
        Problems("problems"),

        /** All of them on one line of their own ([pullsSummary]), whatever the branches show. */
        Summary("summary"),
        Hidden("hidden"),
    }

    /** A small pie, and the percentage beside it. */
    enum class Context(override val wire: String) : Named {
        Pie("pie"),

        /** The same, only from 80%. */
        From80("from_80"),
        Hidden("hidden"),
    }

    /** Of one of the [PILL_LEVELS]. The other levels have no pill. */
    fun fieldAt(level: GroupLevel): Field = when (level) {
        GroupLevel.Project -> project
        GroupLevel.Account -> account
        GroupLevel.Agent -> agent
        GroupLevel.Machine -> machine
        GroupLevel.Category, GroupLevel.Status, GroupLevel.Attention -> Field.Hidden
    }

    /** Of the pull requests, tags and commits that show with their branch, or alone. */
    fun shows(checks: Checks?): Boolean = checks != null && when (pulls) {
        Pulls.All -> true
        Pulls.ChecksUnlessPassed, Pulls.Problems -> checks.isRunning || checks.failed > 0
        Pulls.Summary, Pulls.Hidden -> false
    }

    /** Over [stored], what was read. */
    fun toJson(stored: JsonObject = NoJson): JsonObject = stored.withOneMark().withChanged(fromJson(stored).written, written)

    private val written: Map<String, JsonPrimitive>
        get() = mapOf(
            "status" to JsonPrimitive(status.wire),
            "title" to JsonPrimitive(title.wire),
            "project" to JsonPrimitive(project.wire),
            "account" to JsonPrimitive(account.wire),
            "agent" to JsonPrimitive(agent.wire),
            "machine" to JsonPrimitive(machine.wire),
            "project_place" to JsonPrimitive(projectPlace.wire),
            "progress" to JsonPrimitive(progress.wire),
            "wide_bars" to JsonPrimitive(wideBars),
            "branches" to JsonPrimitive(branches.wire),
            "pulls" to JsonPrimitive(pulls.wire),
            "context" to JsonPrimitive(context.wire),
            "summary" to JsonPrimitive(summary),
            "last_activity" to JsonPrimitive(lastActivity),
        )

    companion object {
        fun fromJson(stored: JsonObject): SessionLook {
            val json = stored.withOneMark()
            val full = SessionLook()
            return SessionLook(
                status = named<Mark>(json.text("status")) ?: full.status,
                title = named<Title>(json.text("title")) ?: full.title,
                project = named<Field>(json.text("project")) ?: full.project,
                account = named<Field>(json.text("account")) ?: full.account,
                agent = named<Field>(json.text("agent")) ?: full.agent,
                machine = named<Field>(json.text("machine")) ?: full.machine,
                projectPlace = named<ProjectPlace>(json.text("project_place")) ?: full.projectPlace,
                progress = named<Progress>(json.text("progress")) ?: full.progress,
                wideBars = json.flagOrNull("wide_bars") ?: full.wideBars,
                branches = named<Branches>(json.text("branches")) ?: full.branches,
                pulls = named<Pulls>(json.text("pulls")) ?: full.pulls,
                context = named<Context>(json.text("context")) ?: full.context,
                summary = json.flagOrNull("summary") ?: full.summary,
                lastActivity = json.flagOrNull("last_activity") ?: full.lastActivity,
            )
        }
    }
}
