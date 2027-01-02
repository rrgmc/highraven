package com.rangelreale.highraven.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextRange
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardCapitalization
import androidx.compose.ui.text.input.TextFieldValue
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.rangelreale.highraven.R
import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.live.SessionChange
import com.rangelreale.highraven.meaning.MAX_TITLE
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.newTitle

// A title of my own for a session, which only High Raven shows (docs/design.md, "Renaming a session").

/** What its agent calls a session that I renamed. */
@Composable
internal fun originalTitleOf(session: Session): String = session.originalTitle.ifEmpty { stringResource(R.string.no_title) }

/** What the pencil says. */
@Composable
internal fun renamedText(session: Session): String =
    if (session.originalTitle.isEmpty()) stringResource(R.string.renamed_without) else stringResource(R.string.renamed_was, session.originalTitle)

/** That a title is mine. It grows with the text. */
@Composable
internal fun RenamedIcon(modifier: Modifier = Modifier) = Icon(
    painterResource(R.drawable.ic_edit),
    contentDescription = null,
    modifier.size(with(LocalDensity.current) { 14.sp.toDp() }),
    tint = MaterialTheme.colorScheme.onSurfaceVariant,
)

/** In the menu of a session. */
@Composable
internal fun TitleItems(session: Session, isEnabled: Boolean, onRename: () -> Unit, onChange: (SessionChange) -> Unit) {
    MenuItem(stringResource(R.string.rename), stringResource(R.string.rename_text), isEnabled, R.drawable.ic_edit, onClick = onRename)
    if (session.isRenamed) {
        MenuItem(stringResource(R.string.restore_title), originalTitleOf(session), isEnabled, R.drawable.ic_resume) {
            onChange(SessionChange.SetTitle(null))
        }
    }
}

/** An empty title is the agent's own. */
@Composable
internal fun TitleDialog(session: Session, board: BoardState, menu: SessionMenu, onClosed: () -> Unit) {
    val before = rememberSaveable(session.id) { session.title }
    // All of it is selected, as most often another one takes its place.
    var title by rememberSaveable(session.id, stateSaver = TextFieldValue.Saver) { mutableStateOf(TextFieldValue(before, TextRange(0, before.length))) }
    val focus = remember { FocusRequester() }
    val why = whyNoChange(session, board, menu)

    fun save() {
        if (why != null) return
        session.newTitle(before, title.text)?.let { menu.change(session, SessionChange.SetTitle(it.text)) }
        onClosed()
    }
    AlertDialog(
        onDismissRequest = onClosed,
        confirmButton = { TextButton(::save, enabled = why == null) { Text(stringResource(R.string.rename_save)) } },
        dismissButton = { TextButton(onClosed) { Text(stringResource(R.string.cancel)) } },
        title = { Text(stringResource(R.string.rename_title)) },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState()), Arrangement.spacedBy(12.dp)) {
                if (why != null) SmallText(why, Modifier.semantics { liveRegion = LiveRegionMode.Polite }, maxLines = Int.MAX_VALUE)
                OutlinedTextField(
                    title,
                    { title = it.upToCharacters(MAX_TITLE) },
                    Modifier.fillMaxWidth().focusRequester(focus),
                    label = { Text(stringResource(R.string.rename_field)) },
                    // What an empty field gives.
                    placeholder = { Text(if (session.isRenamed) originalTitleOf(session) else titleOf(session)) },
                    supportingText = { Text(stringResource(R.string.characters_of, title.text.characters, MAX_TITLE)) },
                    trailingIcon = {
                        if (title.text.isNotEmpty()) {
                            IconButton({ title = TextFieldValue() }) { Icon(painterResource(R.drawable.ic_clear), stringResource(R.string.rename_clear)) }
                        }
                    },
                    singleLine = true,
                    keyboardOptions = KeyboardOptions(KeyboardCapitalization.Sentences, imeAction = ImeAction.Done),
                    keyboardActions = KeyboardActions { save() },
                )
                if (session.isRenamed) SmallText(stringResource(R.string.rename_original, originalTitleOf(session)), maxLines = Int.MAX_VALUE)
                SmallText(stringResource(R.string.rename_scope), maxLines = Int.MAX_VALUE)
            }
        },
    )
    LaunchedEffect(Unit) { focus.requestFocus() }
}

/** As the collector counts them: an emoji of two places is one. */
private val String.characters: Int get() = codePointCount(0, length)

/** Without the end of what is too long, as when one pastes a text. */
private fun TextFieldValue.upToCharacters(count: Int): TextFieldValue {
    if (text.characters <= count) return this
    val end = text.offsetByCodePoints(0, count)
    return copy(text.take(end), TextRange(selection.start.coerceAtMost(end), selection.end.coerceAtMost(end)))
}
