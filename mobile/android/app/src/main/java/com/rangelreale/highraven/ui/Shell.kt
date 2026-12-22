package com.rangelreale.highraven.ui

import androidx.annotation.DrawableRes
import androidx.annotation.StringRes
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.NavigationBar
import androidx.compose.material3.NavigationBarItem
import androidx.compose.material3.Scaffold
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveableStateHolder
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.tooling.preview.Preview
import androidx.compose.ui.unit.dp
import com.rangelreale.highraven.R
import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.live.Link
import com.rangelreale.highraven.live.SampleBoard
import com.rangelreale.highraven.live.Trouble
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionSearch
import com.rangelreale.highraven.meaning.Texts
import com.rangelreale.highraven.meaning.Views
import java.time.Instant
import java.time.ZoneId

/** The two places at the bottom of the phone's layout. */
enum class Place(
    @param:StringRes val label: Int,
    @param:DrawableRes val icon: Int,
    @param:StringRes val notPaired: Int,
) {
    Now(R.string.place_now, R.drawable.ic_place_now, R.string.not_paired_now),
    Views(R.string.place_views, R.drawable.ic_place_views, R.string.not_paired_views),
}

/** Where the buttons on the board lead. */
class ShellActions(
    val onCollectors: () -> Unit = {},
    val onPair: () -> Unit = {},
    val onScan: () -> Unit = {},
    /** To the permission for the local network. */
    val onAllow: () -> Unit = {},
    val onOpen: (Session) -> Unit = {},
    /** A change of the views, made from what is stored by then. */
    val onViews: ((Views) -> Views) -> Unit = {},
)

@OptIn(ExperimentalMaterial3Api::class)
@Composable
internal fun Shell(
    state: BoardState,
    actions: ShellActions,
    messages: SnackbarHostState = remember { SnackbarHostState() },
    views: Views? = null,
    look: Look = rememberLook(),
    types: ViewTypes = remember { viewTypesOf(SampleBoard()) },
) {
    val place = look.place
    val places = rememberSaveableStateHolder()
    val collector = state.collector
    val edited = look.editing?.let { views?.get(it) }
    val editedType = edited?.let { types[it.type] }
    if (edited != null && editedType != null && collector != null) {
        ViewFormPage(state, edited, editedType, messages, actions.onViews) { look.editing = null }
        return
    }
    val shownView = look.view?.let { views?.get(it) }.takeIf { place == Place.Views && state.dataAt != null }
    Scaffold(
        topBar = {
            TopAppBar(
                title = {
                    if (look.isSearching) SearchField(look) else Column {
                        Text(stringResource(place.label))
                        if (collector?.isOneOfSeveral == true) {
                            Text(collector.name, style = MaterialTheme.typography.bodySmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
                        }
                    }
                },
                actions = {
                    if (collector != null && !look.isSearching) {
                        shownView?.let { types[it.type] }?.let { type ->
                            IconButton(onClick = { look.editing = look.view }) {
                                Icon(painterResource(R.drawable.ic_filter), stringResource(type.formTitle))
                            }
                        }
                        IconButton(onClick = { look.search = "" }) {
                            Icon(painterResource(R.drawable.ic_search), stringResource(R.string.search))
                        }
                        IconButton(onClick = actions.onCollectors) {
                            Icon(painterResource(R.drawable.ic_collectors), stringResource(R.string.collectors))
                        }
                    }
                },
            )
        },
        bottomBar = {
            NavigationBar {
                Place.entries.forEach {
                    NavigationBarItem(
                        selected = it == place,
                        onClick = { look.place = it },
                        icon = { Icon(painterResource(it.icon), contentDescription = null) },
                        label = { Text(stringResource(it.label)) },
                    )
                }
            }
        },
        snackbarHost = { SnackbarHost(messages) },
    ) { padding ->
        when {
            !state.isLoaded -> Unit // for a moment, as the app starts
            collector == null -> NotPaired(stringResource(place.notPaired), actions.onPair, Modifier.padding(padding))
            else -> Column(Modifier.padding(padding).fillMaxSize()) {
                LinkBanner(state, collector.name, actions)
                if (state.dataAt == null) {
                    if (state.link !is Link.Trying) Text(stringResource(R.string.no_data), Modifier.padding(16.dp))
                    return@Column
                }
                val search = remember(look.search) { SessionSearch(look.search.orEmpty()) }
                places.SaveableStateProvider(place.name) { // by name, as in App
                    when (place) {
                        Place.Now -> NowScreen(state, search, actions.onOpen)
                        // Null for a moment, as the app starts.
                        Place.Views -> if (views != null) ViewsScreen(state, views, types, search, look, actions.onOpen, actions.onViews)
                    }
                }
            }
        }
    }
}

/** What stands between the board and the collector, and what helps. Nothing while they are connected. */
@Composable
internal fun LinkBanner(state: BoardState, name: String, actions: ShellActions) {
    val now = Instant.now()
    fun at(time: Instant) = Texts.moment(time, now, ZoneId.systemDefault())
    val words = when (val link = state.link) {
        Link.Connected, Link.Closed -> return
        is Link.Trying -> when (link.trouble) {
            null -> stringResource(R.string.link_connecting, name)
            Trouble.NoAnswer -> stringResource(R.string.link_no_answer, name, at(link.since))
            Trouble.WrongKey -> stringResource(R.string.link_wrong_key, name)
            Trouble.NoPermission -> stringResource(R.string.link_no_permission, name)
            Trouble.OthersOff -> stringResource(R.string.link_others_off, name)
            Trouble.OtherVersion -> stringResource(R.string.link_other_version, name)
            Trouble.Refused -> stringResource(R.string.link_refused, name)
        }
        Link.Removed -> stringResource(R.string.link_removed, name)
        is Link.Moved -> link.primary?.let { stringResource(R.string.link_moved, it.name, name) }
            ?: stringResource(R.string.link_moved_unnamed, name)
        Link.KeyLost -> stringResource(R.string.link_key_lost, name)
    }
    val help: Pair<Int, () -> Unit>? = when (val link = state.link) {
        Link.Removed, is Link.Moved, Link.KeyLost -> R.string.action_pair to actions.onPair
        is Link.Trying -> when (link.trouble) {
            Trouble.NoPermission -> R.string.action_allow to actions.onAllow
            Trouble.WrongKey -> R.string.action_scan to actions.onScan
            else -> null
        }
        else -> null
    }
    Surface(color = MaterialTheme.colorScheme.secondaryContainer, modifier = Modifier.fillMaxWidth()) {
        Column(Modifier.padding(horizontal = 16.dp, vertical = 12.dp)) {
            Text(words, Modifier.semantics { liveRegion = LiveRegionMode.Polite }, style = MaterialTheme.typography.bodyMedium)
            state.dataAt?.let { Text(stringResource(R.string.data_from, at(it)), style = MaterialTheme.typography.bodySmall) }
            help?.let { (text, act) -> QuietButton(stringResource(text), act) }
        }
    }
}

@Composable
private fun NotPaired(text: String, onPair: () -> Unit, modifier: Modifier = Modifier) {
    Column(
        // It scrolls for a large text size or a low window.
        modifier = modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(32.dp),
        verticalArrangement = Arrangement.spacedBy(8.dp, Alignment.CenterVertically),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        Text(
            stringResource(R.string.not_paired_title),
            modifier = Modifier.semantics { heading() },
            style = MaterialTheme.typography.headlineSmall,
        )
        Text(
            text,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
            style = MaterialTheme.typography.bodyLarge,
            textAlign = TextAlign.Center,
        )
        Button(onClick = onPair) { Text(stringResource(R.string.pair_with)) }
    }
}

@Preview
@Composable
internal fun ShellPreview() {
    HighRavenTheme { Shell(SampleBoard.connected, ShellActions()) }
}

@Preview
@Composable
internal fun ShellNotPairedPreview() {
    HighRavenTheme { Shell(SampleBoard.notPaired, ShellActions()) }
}

@Preview
@Composable
internal fun ShellNoPermissionPreview() {
    val state = SampleBoard.with(Link.Trying(SampleBoard.now, Trouble.NoPermission))
    HighRavenTheme { Shell(state, ShellActions()) }
}

@Preview
@Composable
internal fun ShellRemovedPreview() {
    HighRavenTheme { Shell(SampleBoard.with(Link.Removed), ShellActions()) }
}
