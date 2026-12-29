package com.rangelreale.highraven.ui

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.grid.GridCells
import androidx.compose.foundation.lazy.grid.LazyVerticalGrid
import androidx.compose.foundation.lazy.grid.items
import androidx.compose.foundation.lazy.grid.rememberLazyGridState
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.RadioButton
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardCapitalization
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.rangelreale.highraven.R
import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.live.LookAnswer
import com.rangelreale.highraven.meaning.ChosenLook
import com.rangelreale.highraven.meaning.LibraryIcon
import com.rangelreale.highraven.meaning.PillImage
import com.rangelreale.highraven.meaning.PillLook
import com.rangelreale.highraven.meaning.PillLook.Shows
import com.rangelreale.highraven.meaning.cleanName
import java.io.Serializable
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/** Whose look is changed: that of the machine "laptop". */
internal data class PillOwner(val field: Field, val name: String) : Serializable

/** Gives one project, account, agent or machine another icon, and a short text or none (docs/pills.md). */
@Composable
internal fun PillPage(owner: PillOwner, board: BoardState, onSave: suspend (ChosenLook) -> LookAnswer, onBack: () -> Unit) =
    // For the images.
    CompositionLocalProvider(LocalPillLooks provides board.data.looks) { PillForm(owner, board, onSave, onBack) }

@Composable
private fun PillForm(owner: PillOwner, board: BoardState, onSave: suspend (ChosenLook) -> LookAnswer, onBack: () -> Unit) {
    val before = remember(owner) { board.data.looks.of(owner.field.wire, owner.name) }
    var icon by rememberSaveable(owner) { mutableStateOf(before.icon) }
    var shows by rememberSaveable(owner) { mutableStateOf(before.shows) }
    var text by rememberSaveable(owner) { mutableStateOf(before.text) }
    var isChoosing by rememberSaveable(owner) { mutableStateOf(false) }
    var failure by rememberSaveable(owner) { mutableStateOf<LookAnswer?>(null) }
    var isSaving by remember { mutableStateOf(false) }
    val scope = rememberCoroutineScope()
    val name = board.collector?.name.orEmpty()
    val look = PillLook(icon, shows, cleanName(text, PillLook.MOST_TEXT))

    if (isChoosing) {
        BackHandler { isChoosing = false }
        IconPage(icon, onBack = { isChoosing = false }) {
            icon = it
            isChoosing = false
        }
        return
    }
    fun save() {
        failure = null
        isSaving = true
        scope.launch {
            val answer = onSave(ChosenLook(owner.field.wire, owner.name, look))
            isSaving = false
            if (answer == LookAnswer.Done) onBack() else failure = answer
        }
    }
    BackHandler(onBack = onBack)
    // A text that says nothing would show the name.
    val canSave = board.isLive && !isSaving && (shows != Shows.Text || look.text.isNotEmpty())
    Page(
        stringResource(R.string.pill_title),
        onBack,
        actions = { TextButton(::save, enabled = canSave) { Text(stringResource(R.string.pill_save)) } },
        subject = owner.field.titled(owner.name),
    ) { modifier ->
        Reading(modifier) {
            val trouble = when {
                !board.isLive -> stringResource(R.string.change_not_connected, name)
                else -> failure?.let { stringResource(textOf(it), name) }
            }
            if (trouble != null) {
                Text(
                    trouble,
                    Modifier.semantics { liveRegion = LiveRegionMode.Polite },
                    color = MaterialTheme.colorScheme.error,
                    style = MaterialTheme.typography.bodyMedium,
                )
            }
            Row(horizontalArrangement = Arrangement.spacedBy(12.dp), verticalAlignment = Alignment.CenterVertically) {
                FieldPill(owner.field, owner.name, look)
                if (isSaving) CircularProgressIndicator(Modifier.size(14.dp), strokeWidth = 2.dp)
            }
            // Who owns it tells two of the same name apart.
            if (owner.field == Field.Project && owner.field.nameOf(owner.name) != owner.name) SmallText(owner.name, maxLines = 2)
            SmallText(stringResource(R.string.pill_scope, name), maxLines = Int.MAX_VALUE)
            IconChoice(owner, icon, onChoose = { isChoosing = true }, onOwn = { icon = "" })
            Column {
                Text(stringResource(R.string.pill_shows), Modifier.semantics { heading() }, style = MaterialTheme.typography.titleSmall)
                Column(Modifier.selectableGroup()) {
                    ShowsChoice(R.string.pill_shows_name, shows == Shows.Name) { shows = Shows.Name }
                    ShowsChoice(R.string.pill_shows_text, shows == Shows.Text) { shows = Shows.Text }
                    if (shows == Shows.Text) {
                        OutlinedTextField(
                            text,
                            { if (it.codePointCount(0, it.length) <= PillLook.MOST_TEXT) text = it },
                            Modifier.fillMaxWidth().padding(start = 36.dp, bottom = 8.dp),
                            label = { Text(stringResource(R.string.pill_text, PillLook.MOST_TEXT)) },
                            singleLine = true,
                            keyboardOptions = KeyboardOptions(KeyboardCapitalization.Sentences, imeAction = ImeAction.Done),
                        )
                    }
                    ShowsChoice(R.string.pill_shows_icon, shows == Shows.Icon) { shows = Shows.Icon }
                }
            }
        }
    }
}

private fun textOf(failure: LookAnswer): Int = when (failure) {
    LookAnswer.ReadOnly -> R.string.pill_read_only
    LookAnswer.NoAnswer -> R.string.change_no_answer
    LookAnswer.Refused, LookAnswer.Done -> R.string.change_refused
}

@Composable
private fun IconChoice(owner: PillOwner, icon: String, onChoose: () -> Unit, onOwn: () -> Unit) = Column {
    val picture = LocalPillLooks.current.imageOf(icon)?.let(::pictureOf)
    val chosen = iconLibrary(icon.isNotEmpty() && picture == null)?.find(icon)
    Row(
        Modifier
            .fillMaxWidth()
            .clickable(onClickLabel = stringResource(R.string.pill_icon_choose), role = Role.Button, onClick = onChoose)
            .heightIn(min = 56.dp)
            .padding(vertical = 8.dp),
        horizontalArrangement = Arrangement.spacedBy(16.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        val ink = MaterialTheme.colorScheme.onSurface
        if (picture != null) {
            PillPicture(picture, Modifier.size(24.dp))
        } else if (chosen != null) {
            PillIcon(chosen, colorOf(chosen, ink, MaterialTheme.colorScheme.surface), Modifier.size(24.dp))
        } else {
            Icon(painterResource(owner.field.iconOf(owner.name)), contentDescription = null, Modifier.size(24.dp), tint = ink)
        }
        Column {
            Text(stringResource(R.string.pill_icon), style = MaterialTheme.typography.bodyLarge)
            Text(
                when {
                    PillImage.isId(icon) -> stringResource(R.string.pill_icon_image)
                    icon.isEmpty() -> stringResource(R.string.pill_icon_own)
                    else -> chosen?.title ?: icon // one that only a newer version has is kept
                },
                color = MaterialTheme.colorScheme.primary,
                style = MaterialTheme.typography.bodyMedium,
            )
        }
    }
    if (icon.isNotEmpty()) QuietButton(stringResource(R.string.pill_icon_use_own), onOwn)
}

@Composable
private fun ShowsChoice(text: Int, isChosen: Boolean, onChoose: () -> Unit) = Row(
    Modifier.fillMaxWidth().selectable(isChosen, role = Role.RadioButton, onClick = onChoose).heightIn(min = 48.dp),
    horizontalArrangement = Arrangement.spacedBy(12.dp),
    verticalAlignment = Alignment.CenterVertically,
) {
    RadioButton(isChosen, onClick = null)
    Text(stringResource(text), style = MaterialTheme.typography.bodyLarge)
}

/** Every icon that there is, and a search for them. */
@Composable
private fun IconPage(chosen: String, onBack: () -> Unit, onChoose: (String) -> Unit) = Page(stringResource(R.string.pill_icon_title), onBack) { modifier ->
    var search by rememberSaveable { mutableStateOf("") }
    val library = iconLibrary()
    val found by produceState<List<LibraryIcon>?>(null, library, search) {
        if (library != null) value = withContext(Dispatchers.Default) { library.search(search) }
    }
    val grid = rememberLazyGridState()
    var searched by rememberSaveable { mutableStateOf("") }
    LaunchedEffect(found) {
        // Another search begins at its best ones, and turning the phone is none.
        if (found != null && searched != search) {
            searched = search
            grid.scrollToItem(0)
        }
    }
    Column(modifier.fillMaxSize().imePadding()) {
        OutlinedTextField(
            search,
            { search = it },
            Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 8.dp),
            label = { Text(stringResource(R.string.pill_icon_search)) },
            singleLine = true,
            keyboardOptions = KeyboardOptions(KeyboardCapitalization.None, autoCorrectEnabled = false, imeAction = ImeAction.Search),
        )
        val icons = found
        when {
            icons == null -> Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) { CircularProgressIndicator() }
            icons.isEmpty() -> Text(
                stringResource(R.string.pill_icon_none),
                Modifier.padding(16.dp).semantics { liveRegion = LiveRegionMode.Polite },
                style = MaterialTheme.typography.bodyLarge,
            )
            else -> LazyVerticalGrid(
                GridCells.Adaptive(88.dp),
                Modifier.fillMaxSize(),
                grid,
                PaddingValues(start = 8.dp, end = 8.dp, bottom = 16.dp),
            ) {
                items(icons, { it.id }) { icon -> IconCell(icon, icon.id == chosen) { onChoose(icon.id) } }
            }
        }
    }
}

@Composable
private fun IconCell(icon: LibraryIcon, isChosen: Boolean, onChoose: () -> Unit) {
    val colors = MaterialTheme.colorScheme
    Column(
        Modifier
            .clickable(role = Role.Button, onClick = onChoose)
            .semantics { selected = isChosen }
            .padding(horizontal = 4.dp, vertical = 12.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(6.dp),
    ) {
        PillIcon(icon, colorOf(icon, colors.onSurface, colors.surface), Modifier.size(28.dp))
        Text(
            icon.title,
            Modifier.fillMaxWidth(),
            color = if (isChosen) colors.primary else colors.onSurfaceVariant,
            style = MaterialTheme.typography.labelSmall,
            textAlign = TextAlign.Center,
            minLines = 2,
            maxLines = 2,
            overflow = TextOverflow.Ellipsis,
        )
    }
}
