package com.rangelreale.highraven

import com.rangelreale.highraven.meaning.BranchCasesTest
import com.rangelreale.highraven.meaning.CheckLinkCasesTest
import com.rangelreale.highraven.meaning.CountsCasesTest
import com.rangelreale.highraven.meaning.FailureCasesTest
import com.rangelreale.highraven.meaning.FeedCasesTest
import com.rangelreale.highraven.meaning.HoursCasesTest
import com.rangelreale.highraven.meaning.HoursSettingsCasesTest
import com.rangelreale.highraven.meaning.LayoutCasesTest
import com.rangelreale.highraven.meaning.LinkCasesTest
import com.rangelreale.highraven.meaning.LookCasesTest
import com.rangelreale.highraven.meaning.OldProjectsCasesTest
import com.rangelreale.highraven.meaning.OldSettingsCasesTest
import com.rangelreale.highraven.meaning.PairingCasesTest
import com.rangelreale.highraven.meaning.PairingLinkCasesTest
import com.rangelreale.highraven.meaning.PillCasesTest
import com.rangelreale.highraven.meaning.ProgressCasesTest
import com.rangelreale.highraven.meaning.PullsSummaryCasesTest
import com.rangelreale.highraven.meaning.RenameCasesTest
import com.rangelreale.highraven.meaning.RowsCasesTest
import com.rangelreale.highraven.meaning.ScheduleCasesTest
import com.rangelreale.highraven.meaning.SearchCasesTest
import com.rangelreale.highraven.meaning.SessionCasesTest
import com.rangelreale.highraven.meaning.StatusCasesTest
import com.rangelreale.highraven.meaning.SubagentCasesTest
import com.rangelreale.highraven.meaning.TaskCasesTest
import com.rangelreale.highraven.meaning.TextCasesTest
import com.rangelreale.highraven.meaning.TimelineCasesTest
import com.rangelreale.highraven.meaning.TimesCasesTest
import com.rangelreale.highraven.meaning.UnseenCasesTest
import com.rangelreale.highraven.meaning.UsageCasesTest
import com.rangelreale.highraven.meaning.ViewCasesTest
import com.rangelreale.highraven.notices.NoticeCasesTest
import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class SharedCasesTest {
    @Test
    fun theFolderIsTheRepositorys() {
        assertTrue("${SharedCases.folder}", SharedCases.folder.resolveSibling("CMakeLists.txt").isFile)
    }

    /** Which test runs a file, each with every case that it has: none is left out on a phone. */
    @Test
    fun everyFileHasItsTest() {
        val tests = mapOf(
            "attention/search.json" to SearchCasesTest.cases(),
            "attention/status.json" to StatusCasesTest.cases(),
            "attention/text.json" to TextCasesTest.cases(),
            "attention/view.json" to ViewCasesTest.cases(),
            "branches.json" to BranchCasesTest.cases(),
            "counts.json" to CountsCasesTest.cases(),
            "feed.json" to FeedCasesTest.cases(),
            "hours.json" to HoursCasesTest.cases(),
            "hours_settings.json" to HoursSettingsCasesTest.cases(),
            "link.json" to LinkCasesTest.cases(),
            "look.json" to LookCasesTest.cases(),
            "mobile/check_link.json" to CheckLinkCasesTest.cases(),
            "mobile/failure.json" to FailureCasesTest.cases(),
            "mobile/layouts.json" to LayoutCasesTest.cases(),
            "mobile/rename.json" to RenameCasesTest.cases(),
            "notice.json" to NoticeCasesTest.cases(),
            "old_projects.json" to OldProjectsCasesTest.cases(),
            "old_settings.json" to OldSettingsCasesTest.cases(),
            "pairing.json" to PairingCasesTest.cases(),
            "pairing_link.json" to PairingLinkCasesTest.cases(),
            "pills.json" to PillCasesTest.cases(),
            "pulls_summary.json" to PullsSummaryCasesTest.cases(),
            "rows.json" to RowsCasesTest.cases(),
            "schedules.json" to ScheduleCasesTest.cases(),
            "search.json" to SearchCasesTest.cases(),
            "session.json" to SessionCasesTest.cases(),
            "status.json" to StatusCasesTest.cases(),
            "progress.json" to ProgressCasesTest.cases(),
            "subagents.json" to SubagentCasesTest.cases(),
            "tasks.json" to TaskCasesTest.cases(),
            "text.json" to TextCasesTest.cases(),
            "timeline.json" to TimelineCasesTest.cases(),
            "times.json" to TimesCasesTest.cases(),
            "usage.json" to UsageCasesTest.cases(),
            "unseen.json" to UnseenCasesTest.cases(),
            "view.json" to ViewCasesTest.cases(),
        )
        val files = SharedCases.folder.walkTopDown().filter { it.extension == "json" }
            .map { it.relativeTo(SharedCases.folder).invariantSeparatorsPath }.toSet()
        assertEquals(tests.keys, files)
    }

    /** The meaning needs nothing of Android, so its tests need no device. */
    @Test
    fun theMeaningIsPlainKotlin() {
        val sources = File("src/main/java/com/rangelreale/highraven/meaning").walkTopDown().filter { it.isFile }.toList()
        assertTrue(sources.isNotEmpty())
        for (source in sources) {
            val wrong = source.readLines().filter { Regex("\\b(android|androidx)\\.").containsMatchIn(it) }
            assertEquals("$source", emptyList<String>(), wrong)
        }
    }
}
