package com.rangelreale.highraven.ui

import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextField
import androidx.compose.material3.TextFieldDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.listSaver
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalFocusManager
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.input.ImeAction
import com.rangelreale.highraven.R
import com.rangelreale.highraven.meaning.ForgeTrouble

/** Where one is on the board, and what one looks for there. It stays when the device is turned. */
internal class Look(
    nextView: String? = null,
    search: String? = null,
    view: String? = null,
    editing: String? = null,
    dismissed: Set<String> = emptySet(),
) {
    /** As it is typed, for every view. Null while there is no search. */
    var search by mutableStateOf(search)

    /** The ID of the view whose tab shows. Null until one does. */
    var view by mutableStateOf(view)

    /** That of a view to show next, as one that was just made, or [FIRST]. */
    var nextView by mutableStateOf(nextView)

    /** That of the view whose form is open. */
    var editing by mutableStateOf(editing)

    /** The troubles with the collector's tokens that I have read, by [ForgeTrouble.key]. */
    var dismissed by mutableStateOf(dismissed)

    val isSearching: Boolean get() = search != null

    fun showFirst() {
        // Also where no tab shows that could say so, as without a collector.
        view = null
        nextView = FIRST
    }

    /** As at a start, where the last view shows again. */
    fun reset() {
        search = null
        editing = null
    }

    companion object {
        /** The first view, whichever that is. No view has this ID. */
        const val FIRST = ""

        val Saver = listSaver<Look, String?>({ listOf(it.nextView, it.search, it.view, it.editing) + it.dismissed }) { saved ->
            val (nextView, search, view, editing) = saved
            Look(nextView, search, view, editing, saved.drop(4).filterNotNull().toSet())
        }
    }
}

@Composable
internal fun rememberLook(): Look = rememberSaveable(saver = Look.Saver) { Look() }

/** In place of the title, for as long as one searches. */
@Composable
internal fun SearchField(look: Look) {
    val focus = remember { FocusRequester() }
    val keyboard = LocalFocusManager.current
    val none = Color.Transparent
    TextField(
        look.search.orEmpty(),
        { look.search = it },
        Modifier.fillMaxWidth().focusRequester(focus),
        textStyle = MaterialTheme.typography.bodyLarge,
        placeholder = { Text(stringResource(R.string.search_hint), maxLines = 1) },
        leadingIcon = {
            IconButton({ look.search = null }) { Icon(painterResource(R.drawable.ic_back), stringResource(R.string.search_close)) }
        },
        trailingIcon = {
            if (!look.search.isNullOrEmpty()) {
                IconButton({ look.search = "" }) { Icon(painterResource(R.drawable.ic_clear), stringResource(R.string.search_clear)) }
            }
        },
        singleLine = true,
        // No learning from what is typed: it can be the title of a session.
        keyboardOptions = KeyboardOptions(autoCorrectEnabled = false, imeAction = ImeAction.Search),
        keyboardActions = KeyboardActions { keyboard.clearFocus() },
        colors = TextFieldDefaults.colors(
            focusedContainerColor = none,
            unfocusedContainerColor = none,
            focusedIndicatorColor = none,
            unfocusedIndicatorColor = none,
        ),
    )
    // Not when it comes back with something in it, as after the device was turned.
    LaunchedEffect(Unit) { if (look.search.isNullOrEmpty()) focus.requestFocus() }
}
