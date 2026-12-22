package com.rangelreale.highraven.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.PrimaryScrollableTabRow
import androidx.compose.material3.Tab
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.pluralStringResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.rangelreale.highraven.R
import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionList
import com.rangelreale.highraven.meaning.SessionListSettings
import com.rangelreale.highraven.meaning.SessionSearch
import com.rangelreale.highraven.meaning.View
import com.rangelreale.highraven.meaning.Views
import com.rangelreale.highraven.meaning.sessionListOf

/** The views, a tab each. The first start made one, and the user's own come later. */
@Composable
internal fun ViewsScreen(
    state: BoardState,
    views: Views,
    search: SessionSearch,
    onOpen: (Session) -> Unit,
    onFold: (View, path: String, isFolded: Boolean) -> Unit,
    modifier: Modifier = Modifier,
) {
    val view = views.views.firstOrNull() ?: return
    Column(modifier.fillMaxSize()) {
        PrimaryScrollableTabRow(selectedTabIndex = 0, edgePadding = 4.dp) {
            Tab(selected = true, onClick = {}, text = { Text(view.name, maxLines = 1, overflow = TextOverflow.Ellipsis) })
        }
        if (view.type == View.SESSIONS) {
            SessionsView(state, view, search, onOpen) { path, isFolded -> onFold(view, path, isFolded) }
        } else {
            Text(stringResource(R.string.view_unknown), Modifier.padding(16.dp))
        }
    }
}

@Composable
private fun SessionsView(
    state: BoardState,
    view: View,
    search: SessionSearch,
    onOpen: (Session) -> Unit,
    onFold: (path: String, isFolded: Boolean) -> Unit,
) {
    val now = momentOf(state)
    val settings = remember(view.settings) { SessionListSettings.fromJson(view.settings) }
    // The minute that goes by moves a session too: a filter can have an age, and an order the time left.
    val newest = remember(state.data, settings, search, now) {
        sessionListOf(state.data.sessions, state.data.categories, settings, now, search)
    }
    val list = rememberLazyListState()
    val isTouched = remember { mutableStateOf(false) }
    val shown = heldWhile(isTouched.value || list.isScrollInProgress, newest)

    if (shown.rows.isEmpty()) {
        NothingInView(state, search)
        return
    }
    LazyColumn(Modifier.fillMaxSize().watchTouch(isTouched), list, PaddingValues(bottom = 16.dp)) {
        item("top") { Spacer(Modifier.height(1.dp)) }
        items(shown.rows, { keyOf(it) }, { it::class }) { row ->
            Column(Modifier.animateItem().padding(start = INDENT * row.depth)) {
                when (row) {
                    is SessionList.GroupRow -> GroupHeader(row) { onFold(row.path, !row.isCollapsed) }
                    is SessionList.SessionRow -> SessionRow(row.session, settings, now, { onOpen(row.session) })
                }
                HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
            }
        }
    }
}

/** The groups already say where a row is, so on a phone they take little of its width. */
private val INDENT = 6.dp

/** A session's ID can be any text, so also what a group has. */
private fun keyOf(row: SessionList.Row) = when (row) {
    is SessionList.GroupRow -> "g:" + row.key
    is SessionList.SessionRow -> "s:" + row.key
}

@Composable
private fun GroupHeader(row: SessionList.GroupRow, onFold: () -> Unit) = FoldRow(!row.isCollapsed, canFold = true, onFold) {
    val count = pluralStringResource(R.plurals.sessions, row.count, row.count)
    colourFrom(row.colour)?.let { Dot(it) }
    Text(
        row.label,
        Modifier.weight(1f),
        style = MaterialTheme.typography.titleMedium,
        maxLines = 2,
        overflow = TextOverflow.Ellipsis,
    )
    Column(horizontalAlignment = Alignment.End, verticalArrangement = Arrangement.spacedBy(2.dp)) {
        if (row.needsInput > 0) Badge(pluralStringResource(R.plurals.need_input, row.needsInput, row.needsInput), Tone.Attention)
        if (row.stuck > 0) Badge(stringResource(R.string.possibly_stuck, row.stuck), Tone.Neutral)
    }
    Text(
        "${row.count}",
        Modifier.semantics { contentDescription = count },
        color = MaterialTheme.colorScheme.onSurfaceVariant,
        style = MaterialTheme.typography.titleMedium,
    )
}

@Composable
private fun NothingInView(state: BoardState, search: SessionSearch) {
    val (title, text) = when {
        state.data.sessions.isEmpty() -> R.string.view_empty to R.string.view_empty_text
        !search.isEmpty -> R.string.search_nothing to R.string.search_nothing_views
        else -> R.string.view_empty to R.string.view_empty_filter
    }
    Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
        Text(stringResource(title, search.text), style = MaterialTheme.typography.titleLarge)
        Text(stringResource(text), color = MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodyMedium)
    }
}
