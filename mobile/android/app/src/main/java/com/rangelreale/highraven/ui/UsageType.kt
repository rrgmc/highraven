package com.rangelreale.highraven.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.pluralStringResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.rangelreale.highraven.R
import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.meaning.AccountUsage
import com.rangelreale.highraven.meaning.FilterField
import com.rangelreale.highraven.meaning.SessionFilter
import com.rangelreale.highraven.meaning.Texts
import com.rangelreale.highraven.meaning.UsageLimit
import com.rangelreale.highraven.meaning.UsageOrder
import com.rangelreale.highraven.meaning.UsageSettings
import com.rangelreale.highraven.meaning.View
import com.rangelreale.highraven.meaning.readAgo
import com.rangelreale.highraven.meaning.usage
import com.rangelreale.highraven.meaning.usageDetail
import com.rangelreale.highraven.meaning.usageLimit
import com.rangelreale.highraven.meaning.usageOf
import com.rangelreale.highraven.meaning.usageTrouble
import java.time.Instant
import java.time.ZoneId
import kotlinx.serialization.json.JsonObject

/** How much of each account's plan is used: the desktop's Account usage. */
internal class UsageType : ViewType {
    override val id = View.USAGE
    override val label = R.string.type_usage
    override val about = R.string.type_usage_about
    override val formTitle = R.string.form_feed

    override fun newSettings(): JsonObject = UsageSettings().toJson()

    @Composable
    override fun Content(shown: ShownView) {
        val settings = remember(shown.settings) { UsageSettings.fromJson(shown.settings) }
        UsageView(shown.state, settings, shown.search.isEmpty, shown.onEdit)
    }

    @Composable
    override fun Form(form: ShownForm) {
        val settings = remember(form.settings) { UsageSettings.fromJson(form.settings) }
        UsageForm(form.state, settings) { how -> form.onChange { how(UsageSettings.fromJson(it)).toJson() } }
    }
}

@Composable
private fun UsageView(state: BoardState, settings: UsageSettings, isNotSearching: Boolean, onEdit: () -> Unit) {
    // By the real clock, also of an old copy: a limit starts again while nothing is connected.
    val now = currentMoment()
    val zone = ZoneId.systemDefault()
    val readings = state.data.usage
    val newest = remember(readings, state.data.sessions, settings, now) { usageOf(readings.orEmpty(), state.data.sessions, settings, now) }
    val isTouched = remember { mutableStateOf(false) }
    val list = rememberLazyListState()
    val accounts = heldWhile(isTouched.value || list.isScrollInProgress, newest)
    Column(Modifier.fillMaxSize()) {
        if (!isNotSearching) {
            SmallText(stringResource(R.string.feed_no_search), Modifier.padding(horizontal = 16.dp, vertical = 8.dp), maxLines = Int.MAX_VALUE)
        }
        if (accounts.isEmpty()) {
            NothingUsed(state, onEdit)
            return@Column
        }
        LazyColumn(Modifier.fillMaxSize().watchTouch(isTouched), list, PaddingValues(bottom = 16.dp)) {
            items(accounts, { it.key }) { Account(it, now, zone) }
        }
    }
}

@Composable
private fun Account(account: AccountUsage, now: Instant, zone: ZoneId) = Column {
    Heading(account, now)
    Column(
        // The heading says why.
        Modifier.fillMaxWidth().alpha(if (account.isOld) OLD else 1f).padding(horizontal = 16.dp, vertical = 12.dp),
        Arrangement.spacedBy(14.dp),
    ) {
        account.limits.forEach { Limit(it, now, zone) }
        if (account.trouble != null) Text(Texts.usageTrouble(account.trouble, account.agent), style = MaterialTheme.typography.bodyMedium)
    }
}

@Composable
private fun Heading(account: AccountUsage, now: Instant) = Row(
    Modifier
        .fillMaxWidth()
        .headingBand()
        .semantics(mergeDescendants = true) { heading() }
        .heightIn(min = 48.dp)
        .padding(horizontal = 16.dp, vertical = 8.dp),
    Arrangement.spacedBy(12.dp),
    Alignment.CenterVertically,
) {
    val quiet = MaterialTheme.colorScheme.onSurfaceVariant
    Icon(painterResource(Field.Agent.iconOf(account.agent)), contentDescription = null, Modifier.size(20.dp), tint = quiet)
    Column(Modifier.weight(1f)) {
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
            Text(
                account.title,
                Modifier.weight(1f, fill = false),
                style = MaterialTheme.typography.titleMedium,
                maxLines = 2,
                overflow = TextOverflow.Ellipsis,
            )
            SmallText(Texts.agent(account.agent))
        }
        val sessions = pluralStringResource(R.plurals.sessions, account.sessions, account.sessions)
        SmallText("$sessions · ${Texts.readAgo(account.takenAt, now)}", maxLines = 2)
    }
}

@Composable
private fun Limit(limit: UsageLimit, now: Instant, zone: ZoneId) {
    val name = Texts.usageLimit(limit)
    val spoken = "$name: ${Texts.usage(limit, now, zone)}"
    val used = limit.usedAt(now)
    Column(Modifier.fillMaxWidth().clearAndSetSemantics { contentDescription = spoken }, Arrangement.spacedBy(4.dp)) {
        Row(horizontalArrangement = Arrangement.spacedBy(12.dp), verticalAlignment = Alignment.CenterVertically) {
            Text(name, Modifier.weight(1f), style = MaterialTheme.typography.bodyMedium)
            if (used != null) {
                val weight = if (used >= HIGH) FontWeight.Bold else null
                Text("$used%", fontWeight = weight, style = MaterialTheme.typography.bodyMedium)
            }
        }
        if (used != null) Meter(used / 100f, toneOfUse(used))
        val detail = Texts.usageDetail(limit, now, zone)
        if (detail.isNotEmpty()) SmallText(detail, maxLines = 2)
    }
}

/** As the desktop's bars (src/ui/rows/ShareMeter). */
internal fun toneOfUse(percent: Int): Tone = when {
    percent >= FULL -> Tone.Bad
    percent >= HIGH -> Tone.Attention
    else -> Tone.Busy
}

private const val HIGH = 80
private const val FULL = 95
private const val OLD = 0.6f

@Composable
private fun NothingUsed(state: BoardState, onEdit: () -> Unit) =
    Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp), Arrangement.spacedBy(4.dp)) {
        val name = state.collector?.name.orEmpty()
        val readings = state.data.usage
        val (title, text) = when {
            readings == null && state.isLive -> stringResource(R.string.usage_failed) to null
            readings == null -> stringResource(R.string.feed_offline, name) to null
            readings.isEmpty() -> stringResource(R.string.usage_empty) to stringResource(R.string.usage_empty_text)
            else -> stringResource(R.string.feed_filtered) to stringResource(R.string.feed_filtered_text)
        }
        Text(title, style = MaterialTheme.typography.titleLarge)
        if (text != null) Text(text, color = MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodyMedium)
        if (!readings.isNullOrEmpty()) QuietButton(stringResource(R.string.view_change_filter), onEdit)
    }

/** On one page, as it has so few. */
@Composable
private fun UsageForm(state: BoardState, settings: UsageSettings, onChange: ((UsageSettings) -> UsageSettings) -> Unit) = Reading {
    fun filter(how: (SessionFilter) -> SessionFilter) = onChange { it.copy(filter = how(it.filter)) }
    val choices = rememberFilterChoices(state, settings.filter)
    Column {
        SmallText(stringResource(R.string.usage_filter_hint), maxLines = Int.MAX_VALUE)
        FilterFields(listOf(FilterField.Account, FilterField.Agent), choices, state, settings.filter, ::filter)
        TextButton({ filter { SessionFilter() } }, enabled = settings.filter != SessionFilter()) { Text(stringResource(R.string.form_clear)) }
    }
    Column {
        ChoiceRow(
            stringResource(R.string.form_order),
            UsageOrder.entries,
            settings.order,
            { stringResource(if (it == UsageOrder.Fullest) R.string.usage_fullest_first else R.string.usage_by_name) },
        ) { order -> onChange { it.copy(order = order) } }
        SwitchRow(stringResource(R.string.usage_model_limits), settings.modelLimits, stringResource(R.string.usage_model_limits_hint)) { isOn ->
            onChange { it.copy(modelLimits = isOn) }
        }
    }
}
