package com.rangelreale.highraven.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedCard
import androidx.compose.material3.RadioButton
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.compositionLocalOf
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp
import com.rangelreale.highraven.R
import com.rangelreale.highraven.live.SampleBoard
import com.rangelreale.highraven.live.previewSessions
import com.rangelreale.highraven.meaning.ListLook
import com.rangelreale.highraven.meaning.RowsLook
import com.rangelreale.highraven.meaning.SessionLayouts
import com.rangelreale.highraven.meaning.SessionList
import com.rangelreale.highraven.meaning.SessionLook
import com.rangelreale.highraven.meaning.SessionOrder
import com.rangelreale.highraven.meaning.grounds

/** The session layouts of this device, for the lists and for what chooses one. */
internal class ShownLayouts(
    val all: SessionLayouts = SessionLayouts(),
    /** Opens the page that changes them. */
    val onEdit: () -> Unit = {},
)

internal val LocalLayouts = compositionLocalOf { ShownLayouts() }

/** What a view can choose. The empty ID is to follow the default, as one does whose layout is gone. */
private val SessionLayouts.choices: List<String> get() = listOf("") + all.map { it.id }

private fun SessionLayouts.chosen(id: String): String = if (this[id] == null) "" else id

/** "Default (Full)", or "Compact" */
@Composable
private fun SessionLayouts.nameOf(id: String): String =
    this[id]?.name ?: stringResource(R.string.layout_default_is, standard.name)

/** The layout of a view in its form, and how it looks. */
@Composable
internal fun LayoutChoice(id: String, onChoose: (String) -> Unit) {
    val layouts = LocalLayouts.current
    ChoiceRow(stringResource(R.string.layout), layouts.all.choices, layouts.all.chosen(id), { layouts.all.nameOf(it) }, onChoose = onChoose)
    PreviewTitle()
    OutlinedCard(Modifier.fillMaxWidth()) { LayoutRows(layouts.all.used(id).look, layouts.all.rows) }
    QuietButton(stringResource(R.string.layout_edit), layouts.onEdit)
}

/** The same choice from the menu of the view's tab. */
@Composable
internal fun LayoutDialog(id: String, onDismiss: () -> Unit, onChoose: (String) -> Unit) {
    val layouts = LocalLayouts.current.all
    AlertDialog(
        onDismissRequest = onDismiss,
        confirmButton = { TextButton(onDismiss) { Text(stringResource(R.string.cancel)) } },
        title = { Text(stringResource(R.string.layout_title)) },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState()).selectableGroup()) {
                for (choice in layouts.choices) {
                    val isChosen = choice == layouts.chosen(id)
                    Row(
                        Modifier
                            .fillMaxWidth()
                            .selectable(isChosen, role = Role.RadioButton) { onChoose(choice) }
                            .heightIn(min = 48.dp),
                        Arrangement.spacedBy(12.dp),
                        Alignment.CenterVertically,
                    ) {
                        RadioButton(isChosen, onClick = null)
                        Text(layouts.nameOf(choice), style = MaterialTheme.typography.bodyLarge)
                    }
                }
            }
        },
    )
}

/** So that nobody takes the sessions below it for their own. */
@Composable
internal fun PreviewTitle(modifier: Modifier = Modifier) =
    SmallText(stringResource(R.string.layout_preview), modifier.semantics { heading() }, maxLines = 2)

/**
 * [rows] of the real list with invented sessions, as a list with this [look] has them. They cannot be
 * tapped, and their times stand still. The account shows as with several. The pills of the agent have the looks that were chosen for them.
 */
@Composable
internal fun LayoutRows(look: SessionLook, rows: RowsLook, modifier: Modifier = Modifier) = Column(modifier) {
    val list = remember(look, rows) { ListLook(look, rows, hasSeveralAccounts = true) }
    // An order in which the last active one can stand out.
    val grounds = remember(rows) { previewSessions.map { SessionList.SessionRow(it, 0) }.grounds(rows, SessionOrder.Status) }
    val forNumbers = widestNumbers(previewSessions, look, SampleBoard.now)
    previewSessions.forEachIndexed { at, session ->
        if (at > 0) HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
        SessionRow(session, list, SampleBoard.now, onOpen = null, ground = grounds[session.id], forNumbers = forNumbers)
    }
}
