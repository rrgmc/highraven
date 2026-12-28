package com.rangelreale.highraven.ui

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyListState
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.rememberModalBottomSheetState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.pluralStringResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.rangelreale.highraven.R
import com.rangelreale.highraven.live.Board
import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.live.HoursAnswer
import com.rangelreale.highraven.live.HoursDesk
import com.rangelreale.highraven.live.KnownDays
import com.rangelreale.highraven.live.Link
import com.rangelreale.highraven.live.LoadedHours
import com.rangelreale.highraven.meaning.Hour
import com.rangelreale.highraven.meaning.HourSession
import com.rangelreale.highraven.meaning.HoursCount
import com.rangelreale.highraven.meaning.HoursDay
import com.rangelreale.highraven.meaning.HoursRequest
import com.rangelreale.highraven.meaning.HoursSettings
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionFilter
import com.rangelreale.highraven.meaning.Texts
import com.rangelreale.highraven.meaning.missingFrom
import com.rangelreale.highraven.meaning.span
import java.time.LocalDate
import java.time.ZoneId
import kotlin.time.Duration.Companion.milliseconds
import kotlinx.coroutines.delay
import kotlinx.serialization.json.JsonObject

/** Each hour of a day with the working time of its sessions: the desktop's Hours panel. */
internal class HoursType(board: Board) : ViewType {
    override val id = "hours"
    override val label = R.string.type_hours
    override val about = R.string.type_hours_about
    override val formTitle = R.string.form_hours

    private val desk = HoursDesk(board)

    override fun newSettings(): JsonObject = HoursSettings().toJson()

    @Composable
    override fun Content(shown: ShownView) {
        val settings = remember(shown.settings) { HoursSettings.fromJson(shown.settings) }
        HoursView(desk, shown.state, settings, shown.search.isEmpty, shown.onOpen, shown.onEdit)
    }

    @Composable
    override fun Form(form: ShownForm) {
        val settings = remember(form.settings) { HoursSettings.fromJson(form.settings) }
        HoursForm(desk, form.state, settings) { how -> form.onChange { how(HoursSettings.fromJson(it)).toJson() } }
    }
}

/** What the desk has of a request, which it goes on asking for while this is on the screen. */
@Composable
internal fun loadedHours(desk: HoursDesk, state: BoardState, request: HoursRequest, attempt: Int = 0): LoadedHours {
    val collector = state.collector?.fingerprint ?: return LoadedHours()
    val subject = remember(collector, request) { HoursDesk.Subject(collector, request) }
    val clock = LocalClock.current
    // With every load of the sessions, as what was missed before is not known.
    val loadedAt = state.dataAt.takeIf { state.isLive }
    LaunchedEffect(desk, subject, loadedAt, attempt) { if (loadedAt != null) desk.follow(subject, clock) }
    val isRemoved = state.link == Link.Removed
    LaunchedEffect(desk, collector, isRemoved) { if (isRemoved) desk.forget(collector) }
    val loaded by remember(desk, subject) { desk.state(subject) }.collectAsStateWithLifecycle()
    return loaded
}

@Composable
private fun HoursView(
    desk: HoursDesk,
    state: BoardState,
    settings: HoursSettings,
    isNotSearching: Boolean,
    onOpen: (Session) -> Unit,
    onEdit: () -> Unit,
) {
    val collector = state.collector?.fingerprint ?: return
    // Not a setting: it begins with today. Empty is today, whichever that is by then.
    var chosen by rememberSaveable(collector.text) { mutableStateOf("") }
    val day = chosen.ifEmpty { null }?.let(LocalDate::parse)
    val request = remember(day, settings.filter, settings.count) { HoursRequest(day, settings.filter, settings.count) }
    var attempt by remember { mutableIntStateOf(0) }
    val loaded = loadedHours(desk, state, request, attempt)
    val days = desk.daysOf(collector)

    fun goTo(to: LocalDate) {
        chosen = if (to == desk.daysOf(collector)?.today) "" else "$to"
    }
    Column(Modifier.fillMaxSize()) {
        DayRow(day, loaded, days, isOld = !state.isLive, onGo = ::goTo)
        HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
        // Only the day stays in place: on its side, with large text, there is no room for more.
        val answer = loaded.day
        val above: @Composable (HoursDay?) -> Unit = {
            Total(it, settings.count, isToday = day == null) { chosen = "" }
            if (!isNotSearching) Remark(stringResource(R.string.hours_no_search))
            if (it != null) WhatIsWrong(state, loaded) { attempt++ }
        }
        if (answer == null) {
            Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState())) {
                above(null)
                NotLoaded(state, loaded) { attempt++ }
            }
        } else {
            key(request) { HourList(answer, state, settings, onOpen, onEdit, above) }
        }
    }
}

/** Whether [isSo] for longer than one notices. */
@Composable
private fun isSlow(isSo: Boolean): Boolean {
    val isLate by produceState(false, isSo) {
        value = false
        if (isSo) {
            delay(300.milliseconds)
            value = true
        }
    }
    return isSo && isLate
}

/** The day, with the ones beside it, and all of them behind a tap. */
@Composable
private fun DayRow(day: LocalDate?, loaded: LoadedHours, days: KnownDays?, isOld: Boolean, onGo: (LocalDate) -> Unit) {
    var isChoosing by rememberSaveable { mutableStateOf(false) }
    val shown = day ?: loaded.day?.day ?: days?.today
    Row(Modifier.fillMaxWidth().padding(horizontal = 4.dp), verticalAlignment = Alignment.CenterVertically) {
        IconButton({ shown?.let { onGo(it.minusDays(1)) } }, enabled = shown != null && days != null && shown > days.first) {
            Icon(painterResource(R.drawable.ic_back), stringResource(R.string.day_before))
        }
        Row(
            Modifier
                .weight(1f)
                .clickable(days != null, stringResource(R.string.day_choose), Role.Button) { isChoosing = true }
                .semantics { heading() }
                .heightIn(min = 48.dp)
                .padding(horizontal = 8.dp, vertical = 4.dp),
            Arrangement.spacedBy(4.dp, Alignment.CenterHorizontally),
            Alignment.CenterVertically,
        ) {
            Text(
                dayText(day, loaded, days, isOld),
                Modifier.weight(1f, fill = false).semantics { liveRegion = LiveRegionMode.Polite },
                style = MaterialTheme.typography.titleMedium,
            )
            Icon(painterResource(R.drawable.ic_unfolded), contentDescription = null, tint = MaterialTheme.colorScheme.onSurfaceVariant)
        }
        IconButton({ shown?.let { onGo(it.plusDays(1)) } }, enabled = shown != null && days != null && shown < days.today) {
            Icon(painterResource(R.drawable.ic_forward), stringResource(R.string.day_after))
        }
    }
    if (isChoosing && days != null && shown != null) {
        DaySheet(shown, days, onDismiss = { isChoosing = false }) {
            isChoosing = false
            onGo(it)
        }
    }
}

/** An old answer that was today's names its day, once it is another day here. */
@Composable
private fun dayText(day: LocalDate?, loaded: LoadedHours, days: KnownDays?, isOld: Boolean): String {
    val shown = day ?: loaded.day?.day ?: days?.today ?: return stringResource(R.string.today)
    val today = loaded.day?.today ?: days?.today ?: return Texts.day(shown, shown.plusDays(2))
    val zone = ZoneId.systemDefault()
    val now = LocalClock.current()
    val isOver = isOld && loaded.at != null && loaded.at.atZone(zone).toLocalDate() != now.atZone(zone).toLocalDate()
    return Texts.day(shown, if (isOver) shown.plusDays(2) else today)
}

/** Every day that the collector still knows something of, the newest first. */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun DaySheet(shown: LocalDate, days: KnownDays, onDismiss: () -> Unit, onChoose: (LocalDate) -> Unit) {
    val all = remember(days) { generateSequence(days.today) { it.minusDays(1) }.takeWhile { it >= days.first }.toList() }
    ModalBottomSheet(onDismiss, sheetState = rememberModalBottomSheetState(skipPartiallyExpanded = true)) {
        LazyColumn(state = remember { LazyListState((all.indexOf(shown) - 2).coerceAtLeast(0)) }, contentPadding = PaddingValues(bottom = 16.dp)) {
            items(all, { "$it" }) { day ->
                val isChosen = day == shown
                val said = stringResource(if (isChosen) R.string.chosen else R.string.not_chosen)
                Row(
                    Modifier
                        .fillMaxWidth()
                        .clickable(role = Role.Button) { onChoose(day) }
                        .semantics { stateDescription = said }
                        .heightIn(min = 48.dp)
                        .padding(horizontal = 24.dp, vertical = 8.dp),
                    Arrangement.spacedBy(12.dp),
                    Alignment.CenterVertically,
                ) {
                    Text(Texts.day(day, days.today), Modifier.weight(1f), style = MaterialTheme.typography.bodyLarge)
                    if (isChosen) Icon(painterResource(R.drawable.ic_done), contentDescription = null)
                }
            }
        }
    }
}

/** "6 h 5 min worked": of the whole day, as the settings count. */
@Composable
internal fun totalText(day: HoursDay, count: HoursCount): String =
    stringResource(if (count.waiting) R.string.hours_worked_or_waiting else R.string.hours_worked, Texts.duration(day.counted))

@Composable
private fun Total(day: HoursDay?, count: HoursCount, isToday: Boolean, onToday: () -> Unit) = Row(
    Modifier.fillMaxWidth().padding(start = 16.dp, end = 4.dp, top = 4.dp, bottom = 4.dp),
    Arrangement.spacedBy(8.dp),
    Alignment.CenterVertically,
) {
    Column(Modifier.weight(1f).semantics(mergeDescendants = true) {}) {
        if (day != null) {
            Text(totalText(day, count), style = MaterialTheme.typography.titleSmall)
            SmallText(stringResource(R.string.hours_of_all, Texts.counted(count)), maxLines = 4)
        }
    }
    if (!isToday) {
        val spoken = stringResource(R.string.back_to_today)
        TextButton(onToday, Modifier.semantics { contentDescription = spoken }) { Text(stringResource(R.string.today)) }
    }
}

@Composable
private fun Remark(text: String, button: String? = null, onClick: () -> Unit = {}) = Column(Modifier.padding(horizontal = 16.dp, vertical = 8.dp)) {
    SmallText(text, Modifier.semantics { liveRegion = LiveRegionMode.Polite }, maxLines = Int.MAX_VALUE)
    if (button != null) QuietButton(button, onClick)
}

@Composable
private fun failureText(failure: HoursAnswer, name: String) =
    stringResource(if (failure == HoursAnswer.Refused) R.string.hours_refused else R.string.hours_no_answer, name)

/** What stands in place of the hours until there are some. */
@Composable
private fun NotLoaded(state: BoardState, loaded: LoadedHours, onTryAgain: () -> Unit) {
    val name = state.collector?.name.orEmpty()
    val failure = loaded.failure
    when {
        !state.isLive -> Remark(stringResource(R.string.hours_offline, name))
        failure != null -> Remark(failureText(failure, name), stringResource(R.string.timeline_again), onTryAgain)
        isSlow(true) -> Remark(stringResource(R.string.session_loading))
    }
}

/** Above hours that may not be true any more. */
@Composable
private fun WhatIsWrong(state: BoardState, loaded: LoadedHours, onTryAgain: () -> Unit) {
    val failure = loaded.failure
    if (state.isLive && failure == null) return
    val from = stringResource(R.string.hours_from, momentText(loaded.at, LocalClock.current()))
    // The line at the top says why there is no connection.
    if (!state.isLive || failure == null) return Remark(from)
    Remark(failureText(failure, state.collector?.name.orEmpty()) + " " + from, stringResource(R.string.timeline_again), onTryAgain)
}

@Composable
private fun HourList(
    day: HoursDay,
    state: BoardState,
    settings: HoursSettings,
    onOpen: (Session) -> Unit,
    onEdit: () -> Unit,
    above: @Composable (HoursDay) -> Unit,
) {
    val list = rememberSaveable(saver = LazyListState.Saver) { LazyListState() }
    val isTouched = remember { mutableStateOf(false) }
    val shown = heldWhile(isTouched.value || list.isScrollInProgress, day)
    val zone = ZoneId.systemDefault()
    var openHour by rememberSaveable { mutableStateOf<String?>(null) }
    val open by rememberUpdatedState(onOpen)
    LazyColumn(Modifier.fillMaxSize().watchTouch(isTouched), list, PaddingValues(bottom = 16.dp)) {
        // As it is above the first hour, a new one comes into sight.
        item("total", "total") { Column { above(shown) } }
        shown.hours.forEachIndexed { at, hour ->
            val name = "${hour.start ?: at}"
            item("h:$name", "hour") {
                HourHeading(hour, hour.span(shown.day, zone), hour.span(shown.day, zone, stringResource(R.string.hour_to))) { openHour = name }
            }
            itemsIndexed(hour.sessions, { _, one -> "s:$name ${one.id}" }, { _, _ -> "session" }) { _, one ->
                val known = state.data.find(one.id)
                HourRow(one, hour.isCurrent, settings.showsMachine, known) { open(known ?: Session(one.id, title = one.title)) }
                HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
            }
        }
        if (shown.hours.all { it.sessions.isEmpty() }) item("empty") { NothingInDay(shown, state, settings.filter, onEdit) }
    }
    openHour?.let { name -> shown.hours.withIndex().find { (at, hour) -> "${hour.start ?: at}" == name }?.value }?.let { hour ->
        TimesSheet(hour, hour.span(shown.day, zone), settings.count) { openHour = null }
    }
}

/** The filter is told of only where there is one, as on the desktop. */
@Composable
private fun NothingInDay(day: HoursDay, state: BoardState, filter: SessionFilter, onEdit: () -> Unit) {
    val isFiltered = filter != SessionFilter()
    val missing = state.data.categories.missingFrom(filter)
    Column(Modifier.fillMaxWidth().padding(16.dp), Arrangement.spacedBy(4.dp)) {
        if (day.hours.isEmpty() || isFiltered) {
            Text(
                stringResource(if (isFiltered) R.string.hours_empty_filter else R.string.hours_empty),
                style = MaterialTheme.typography.titleMedium,
            )
        }
        if (missing.isNotEmpty()) {
            SmallText(
                pluralStringResource(R.plurals.view_no_category, missing.size, state.collector?.name.orEmpty(), missing.joinToString("”, “")),
                maxLines = Int.MAX_VALUE,
            )
        }
        if (isFiltered) QuietButton(stringResource(R.string.view_change_filter), onEdit)
    }
}

/** A tap tells the times of its sessions, which the desktop has in tooltips. */
@Composable
private fun HourHeading(hour: Hour, span: String, spokenSpan: String, onTimes: () -> Unit) = Column(
    Modifier
        .fillMaxWidth()
        .headingBand()
        .clickable(onClickLabel = stringResource(R.string.hour_times), role = Role.Button, onClick = onTimes)
        .semantics { heading() }
        .heightIn(min = 48.dp)
        .padding(horizontal = 16.dp, vertical = 8.dp),
    Arrangement.spacedBy(4.dp, Alignment.CenterVertically),
) {
    Row(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
        Row(Modifier.weight(1f), Arrangement.spacedBy(8.dp), Alignment.CenterVertically) {
            Text(span, Modifier.weight(1f, fill = false).semantics { contentDescription = spokenSpan }, style = MaterialTheme.typography.titleMedium)
            if (hour.isCurrent) SmallText(stringResource(R.string.hour_now))
        }
        Text(Texts.duration(hour.counted), style = MaterialTheme.typography.titleMedium)
    }
    if (hour.needsInput > 0 || hour.stuck > 0 || hour.ended > 0) {
        BadgeLine {
            if (hour.needsInput > 0) Badge(pluralStringResource(R.plurals.need_input, hour.needsInput, hour.needsInput), Tone.Attention)
            if (hour.stuck > 0) Badge(stringResource(R.string.possibly_stuck, hour.stuck), Tone.Neutral)
            if (hour.ended > 0) SmallText(stringResource(R.string.hour_ended, hour.ended))
        }
    }
}

@Composable
private fun HourRow(one: HourSession, isCurrent: Boolean, showsMachine: Boolean, known: Session?, onOpen: () -> Unit) {
    // The menu is of what the board has, so not of one that was put away since.
    val clicks = known?.let { sessionClicks(it, onOpen) } ?: SessionClicks(onOpen, stringResource(R.string.open_details), null, "")
    Column(
        Modifier.fillMaxWidth().clicks(clicks).heightIn(min = 48.dp).padding(start = 24.dp, end = 16.dp, top = 8.dp, bottom = 8.dp),
        Arrangement.spacedBy(2.dp, Alignment.CenterVertically),
    ) {
        Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            Text(
                one.title.ifEmpty { stringResource(R.string.no_title) },
                Modifier.weight(1f).alignByBaseline(),
                style = MaterialTheme.typography.titleSmall,
                maxLines = 2,
                overflow = TextOverflow.Ellipsis,
            )
            if (one.counted > 0) SmallText(Texts.duration(one.counted), Modifier.alignByBaseline())
        }
        StateAndPlace(one, isCurrent, showsMachine)
        val summary = remember(one.summary) { one.summary.trim().replace(Whitespace, " ") }
        if (summary.isNotEmpty()) SmallText(summary, maxLines = 2)
    }
}

private val Whitespace = Regex("\\s+")

/** With how it was at the end of the hour, where its summary changed in it. */
@Composable
private fun StateAndPlace(one: HourSession, isCurrent: Boolean, showsMachine: Boolean) {
    // Who owns a project says little from line to line.
    val places = listOfNotNull(one.project.substringAfterLast('/'), one.machine.takeIf { showsMachine }).filter { it.isNotEmpty() }
    val state = one.state?.let { if (one.isStuck) stringResource(R.string.tag_stuck) else Texts.state(it) }
    val spokenState = state?.let { if (isCurrent) it else stringResource(R.string.hour_state_spoken, it) }
    val spoken = (listOfNotNull(spokenState) + places).joinToString()
    if (spoken.isEmpty()) return
    Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
        one.state?.let { Dot((if (one.isStuck) Tone.Attention else toneOf(it)).shades.mark) }
        SmallText((listOfNotNull(state) + places).joinToString(" · "), Modifier.semantics { contentDescription = spoken }, maxLines = 2)
    }
}

/** Every time of the hour's sessions, and which of them count: a setting never hides a number. */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun TimesSheet(hour: Hour, span: String, count: HoursCount, onDismiss: () -> Unit) =
    ModalBottomSheet(onDismiss, sheetState = rememberModalBottomSheetState(skipPartiallyExpanded = true)) {
        Column(
            Modifier.fillMaxWidth().verticalScroll(rememberScrollState()).padding(start = 24.dp, end = 24.dp, bottom = 24.dp),
            Arrangement.spacedBy(12.dp),
        ) {
            Column(Modifier.semantics(mergeDescendants = true) { heading() }) {
                Text("$span: ${Texts.duration(hour.counted)}", style = MaterialTheme.typography.titleLarge)
                SmallText(stringResource(R.string.hours_of_listed, Texts.counted(count)), maxLines = 4)
            }
            if (hour.sessions.isEmpty()) Text(stringResource(R.string.hour_no_sessions), style = MaterialTheme.typography.bodyMedium)
            for (one in hour.sessions) {
                Column(Modifier.fillMaxWidth().semantics(mergeDescendants = true) {}) {
                    Text(one.title.ifEmpty { stringResource(R.string.no_title) }, style = MaterialTheme.typography.titleSmall)
                    for (line in timesOf(one, count)) SmallText(line, maxLines = 4)
                }
            }
        }
    }

/** As the desktop's tooltip of a session's time. */
@Composable
private fun timesOf(one: HourSession, count: HoursCount): List<String> {
    val times = one.times
    val yes = R.string.time_counted
    val no = R.string.time_not_counted
    return buildList {
        add(stringResource(R.string.times_counted, Texts.duration(one.counted)))
        val worked = Texts.duration(times.worked)
        val background = Texts.duration(times.background)
        when {
            times.background > 0 && !count.background ->
                add(stringResource(R.string.times_working_part, worked, Texts.duration(times.worked - times.background), background))
            times.background > 0 -> add(stringResource(R.string.times_working_background, stringResource(yes, worked), background))
            else -> add(stringResource(R.string.times_working, stringResource(yes, worked)))
        }
        // A time that is not there says nothing.
        if (times.waiting > 0) {
            val waited = stringResource(R.string.times_waiting, stringResource(if (count.waiting) yes else no, Texts.duration(times.waiting)))
            val hasLimit = count.waiting && !count.longestWait.isZero
            add(if (hasLimit) stringResource(R.string.times_waiting_limit, waited, Texts.duration(count.longestWait.seconds)) else waited)
        }
        if (times.idle > 0) add(stringResource(R.string.times_idle, stringResource(no, Texts.duration(times.idle))))
    }
}
