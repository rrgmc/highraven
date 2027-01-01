package com.rangelreale.highraven.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.selection.toggleable
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Checkbox
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.compositionLocalOf
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextRange
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardCapitalization
import androidx.compose.ui.text.input.TextFieldValue
import androidx.compose.ui.unit.TextUnit
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.rangelreale.highraven.R
import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.live.SessionChange
import com.rangelreale.highraven.meaning.AttentionChoice
import com.rangelreale.highraven.meaning.AttentionChoices
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionAttention
import com.rangelreale.highraven.meaning.SessionLook
import com.rangelreale.highraven.meaning.Texts
import com.rangelreale.highraven.meaning.cleanLine
import java.time.Instant

// How much a session may disturb me, wherever it shows and is changed. All of it is the collector's
// list, so nothing here names a level or a switch.

/** The levels and switches of the collector whose sessions show. */
internal val LocalAttention = compositionLocalOf { AttentionChoices() }

/**
 * The icon of a level or a switch, and a flag for one that this version does not have. It grows with
 * the text. It says nothing by itself.
 */
@Composable
internal fun ChoiceIcon(choice: AttentionChoice?, tint: Color, modifier: Modifier = Modifier, size: TextUnit = 14.sp) =
    ChoiceIcon(choice?.icon.orEmpty(), tint, modifier, size)

/** The same by the [id] of the icon. */
@Composable
internal fun ChoiceIcon(id: String, tint: Color, modifier: Modifier = Modifier, size: TextUnit = 14.sp) {
    val icon = iconLibrary(id.isNotEmpty())?.find(id)
    val sized = modifier.size(with(LocalDensity.current) { size.toDp() })
    if (icon == null) Icon(painterResource(R.drawable.ic_flag), contentDescription = null, sized, tint = tint) else PillIcon(icon, tint, sized)
}

/** It has [AttentionMarks]. */
internal val Session.hasMarks: Boolean get() = isRenamed || attention != null || switches.isNotEmpty()

/** In a row, after its title: a pencil when the title is mine, the icon of the level, but for the default one, and those of the switches that are on. TalkBack has their names. */
@Composable
internal fun AttentionMarks(session: Session, look: SessionLook, now: Instant) {
    val choices = LocalAttention.current
    val quiet = MaterialTheme.colorScheme.onSurfaceVariant
    if (session.isRenamed) {
        val said = renamedText(session)
        RenamedIcon(Modifier.semantics { contentDescription = said })
    }
    session.attention?.let {
        // The note has a line of its own, where the look has one.
        val said = stringResource(R.string.attention_spoken, Texts.attention(choices, if (look.summary) it.copy(note = "") else it, now))
        ChoiceIcon(choices.levelOf(it), quiet, Modifier.semantics { contentDescription = said })
    }
    for (id in session.switches) {
        val said = stringResource(R.string.marked_spoken, Texts.switchName(choices, id))
        ChoiceIcon(choices.switchOf(id), quiet, Modifier.semantics { contentDescription = said })
    }
}

/** On the page of a session: what its row has as icons, in words. What each does is under "About", and the page's menu changes it. */
@Composable
internal fun AttentionOnPage(session: Session, now: Instant) {
    val choices = LocalAttention.current
    if (!session.hasMarks) return
    FlowRow(horizontalArrangement = Arrangement.spacedBy(12.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
        if (session.isRenamed) InWords(renamedText(session)) { RenamedIcon() }
        session.attention?.let { InWords(Texts.attention(choices, it, now), choices.levelOf(it)) }
        for (id in session.switches) InWords(Texts.switchName(choices, id), choices.switchOf(id))
    }
}

@Composable
private fun InWords(text: String, choice: AttentionChoice?) =
    InWords(text) { ChoiceIcon(choice, MaterialTheme.colorScheme.onSurfaceVariant, size = 14.sp) }

@Composable
private fun InWords(text: String, icon: @Composable () -> Unit) {
    val style = MaterialTheme.typography.bodySmall
    Row(Modifier.semantics(mergeDescendants = true) {}, horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        Box(Modifier.height(with(LocalDensity.current) { style.lineHeight.toDp() }), contentAlignment = Alignment.Center) {
            icon()
        }
        SmallText(text, maxLines = Int.MAX_VALUE)
    }
}

/** The levels with the current one chosen, the note under them, and the switches. */
@Composable
internal fun AttentionPart(session: Session, isEnabled: Boolean, onSame: () -> Unit, onNote: () -> Unit, onChange: (SessionChange) -> Unit) {
    val choices = LocalAttention.current
    Text(
        stringResource(R.string.attention_scope),
        Modifier.padding(horizontal = 24.dp, vertical = 8.dp),
        color = MaterialTheme.colorScheme.onSurfaceVariant,
        style = MaterialTheme.typography.bodyMedium,
    )
    val current = choices.levelOf(session.attention)
    Column(Modifier.selectableGroup()) {
        for (level in choices.levels) {
            Choice(
                Texts.level(choices, level.id),
                level.about.ifEmpty { null },
                isChosen = level == current,
                isEnabled = isEnabled,
                mark = { ChoiceIcon(level, MaterialTheme.colorScheme.onSurfaceVariant, size = 20.sp) },
            ) {
                // The same one again would change nothing.
                if (level == current) onSame() else onChange(SessionChange.SetLevel(level))
            }
        }
    }
    if (choices.levels.isNotEmpty()) {
        // The default level has none.
        MenuItem(
            stringResource(R.string.attention_note),
            session.attention?.note.orEmpty().ifEmpty { stringResource(R.string.attention_note_text) },
            isEnabled && session.attention != null,
            onClick = onNote,
        )
    }
    if (choices.levels.isNotEmpty() && choices.switches.isNotEmpty()) {
        HorizontalDivider(Modifier.padding(horizontal = 24.dp, vertical = 4.dp), color = MaterialTheme.colorScheme.outlineVariant)
    }
    SwitchItems(session, isEnabled, onChange)
}

/** Each switch of the collector as a command of its own. */
@Composable
internal fun SwitchItems(session: Session, isEnabled: Boolean, onChange: (SessionChange) -> Unit) {
    val choices = LocalAttention.current
    for (choice in choices.switches) {
        val isOn = choice.id in session.switches
        Row(
            Modifier
                .fillMaxWidth()
                .toggleable(isOn, isEnabled, Role.Checkbox) { onChange(SessionChange.SetSwitch(choice, it)) }
                .alpha(if (isEnabled) 1f else DISABLED)
                .heightIn(min = 56.dp)
                .padding(horizontal = 24.dp, vertical = 4.dp),
            horizontalArrangement = Arrangement.spacedBy(16.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            // In line with the other entries of the menu.
            Box(Modifier.widthIn(min = 24.dp), Alignment.Center) { ChoiceIcon(choice, MaterialTheme.colorScheme.onSurfaceVariant, size = 20.sp) }
            Column(Modifier.weight(1f)) {
                Text(Texts.switchName(choices, choice.id), style = MaterialTheme.typography.bodyLarge)
                if (choice.about.isNotEmpty()) SmallText(choice.about, maxLines = Int.MAX_VALUE)
            }
            Checkbox(isOn, onCheckedChange = null)
        }
    }
}

/** One line on why a session has its level. An empty one takes the note away. */
@Composable
internal fun NoteDialog(session: Session, board: BoardState, menu: SessionMenu, onClosed: () -> Unit) {
    val before = session.attention?.note.orEmpty()
    var note by rememberSaveable(session.id, stateSaver = TextFieldValue.Saver) { mutableStateOf(TextFieldValue(before, TextRange(before.length))) }
    val focus = remember { FocusRequester() }
    // Its level can change or end while one writes.
    val attention = session.attention
    val why = whyNoChange(session, board, menu) ?: if (attention == null) stringResource(R.string.attention_no_level) else null

    fun save() {
        if (why != null || attention == null) return
        val text = cleanLine(note.text, SessionAttention.MAX_NOTE)
        if (text != attention.note) {
            val level = board.data.attention.levelOf(attention) ?: AttentionChoice(attention.level)
            menu.change(session, SessionChange.SetLevel(level, text))
        }
        onClosed()
    }
    AlertDialog(
        onDismissRequest = onClosed,
        confirmButton = { TextButton(::save, enabled = why == null) { Text(stringResource(R.string.attention_note_save)) } },
        dismissButton = { TextButton(onClosed) { Text(stringResource(R.string.cancel)) } },
        title = { Text(stringResource(R.string.attention_note_title)) },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState()), Arrangement.spacedBy(12.dp)) {
                if (why != null) SmallText(why, Modifier.semantics { liveRegion = LiveRegionMode.Polite }, maxLines = Int.MAX_VALUE)
                OutlinedTextField(
                    note,
                    { note = it.upTo(SessionAttention.MAX_NOTE) },
                    Modifier.fillMaxWidth().focusRequester(focus),
                    label = { Text(stringResource(R.string.attention_note_title)) },
                    placeholder = { Text(stringResource(R.string.attention_note_hint)) },
                    supportingText = { Text(stringResource(R.string.characters_of, note.text.length, SessionAttention.MAX_NOTE)) },
                    trailingIcon = {
                        if (note.text.isNotEmpty()) {
                            IconButton({ note = TextFieldValue() }) { Icon(painterResource(R.drawable.ic_clear), stringResource(R.string.attention_note_clear)) }
                        }
                    },
                    singleLine = true,
                    keyboardOptions = KeyboardOptions(KeyboardCapitalization.Sentences, imeAction = ImeAction.Done),
                    keyboardActions = KeyboardActions { save() },
                )
            }
        },
    )
    LaunchedEffect(Unit) { focus.requestFocus() }
}

/** Without the end of what is too long, as when one pastes a text. No character is cut in two. */
private fun TextFieldValue.upTo(count: Int): TextFieldValue {
    if (text.length <= count) return this
    val end = if (text[count - 1].isHighSurrogate()) count - 1 else count
    return copy(text.take(end), TextRange(selection.start.coerceAtMost(end), selection.end.coerceAtMost(end)))
}
