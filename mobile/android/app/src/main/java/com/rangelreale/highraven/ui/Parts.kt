package com.rangelreale.highraven.ui

import android.content.Intent
import android.net.Uri
import android.provider.Settings
import androidx.activity.compose.LocalActivity
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilledTonalButton
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.rangelreale.highraven.R

/** A screen over the others, which its arrow leaves. */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
internal fun Page(
    title: String,
    onBack: () -> Unit,
    messages: SnackbarHostState = remember { SnackbarHostState() },
    actions: @Composable RowScope.() -> Unit = {},
    /** What the page is about. */
    subject: String? = null,
    content: @Composable (Modifier) -> Unit,
) {
    Scaffold(
        topBar = {
            TopAppBar(
                title = {
                    Column {
                        Text(title, maxLines = 1, overflow = TextOverflow.Ellipsis)
                        if (subject != null) Text(subject, style = MaterialTheme.typography.bodySmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
                    }
                },
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(painterResource(R.drawable.ic_back), contentDescription = stringResource(R.string.back))
                    }
                },
                actions = actions,
            )
        },
        snackbarHost = { SnackbarHost(messages) },
    ) { padding -> content(Modifier.padding(padding)) }
}

/** What a page says, at a width that reads well. It scrolls for a large text size or a low window. */
@Composable
internal fun Reading(modifier: Modifier = Modifier, content: @Composable ColumnScope.() -> Unit) {
    Box(modifier.fillMaxSize().imePadding().verticalScroll(rememberScrollState()), contentAlignment = Alignment.TopCenter) {
        ReadingColumn(content = content)
    }
}

/** The same without a scroll of its own. */
@Composable
internal fun ReadingColumn(modifier: Modifier = Modifier, content: @Composable ColumnScope.() -> Unit) = Column(
    modifier = modifier.widthIn(max = 560.dp).fillMaxWidth().padding(horizontal = 24.dp, vertical = 16.dp),
    verticalArrangement = Arrangement.spacedBy(16.dp),
    content = content,
)

@Composable
internal fun Heading(text: String) =
    Text(text, Modifier.semantics { heading() }, style = MaterialTheme.typography.headlineSmall)

@Composable
internal fun Explanation(text: String) =
    Text(text, color = MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodyLarge)

/** A button of words alone, whose words begin where the text above it does. */
@Composable
internal fun QuietButton(text: String, onClick: () -> Unit) =
    TextButton(onClick, Modifier.offset(x = (-12).dp)) { Text(text) }

/** While a person looks from one screen to the other, this one stays on. */
@Composable
internal fun KeepScreenOn() {
    val view = LocalView.current
    DisposableEffect(view) {
        view.keepScreenOn = true
        onDispose { view.keepScreenOn = false }
    }
}

/** Opens this app's page in the system's settings, the only way after a refusal for good. */
@Composable
internal fun rememberOpenSettings(): () -> Unit {
    val activity = LocalActivity.current
    return remember(activity) {
        {
            activity?.startActivity(
                Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, Uri.fromParts("package", activity.packageName, null)),
            )
        }
    }
}

@Composable
internal fun SectionTitle(text: String, modifier: Modifier = Modifier) = Text(
    text,
    modifier.fillMaxWidth().padding(start = 16.dp, end = 16.dp, top = 16.dp, bottom = 8.dp).semantics { heading() },
    style = MaterialTheme.typography.titleMedium,
)

@Composable
internal fun OpenButton(text: String, onClick: () -> Unit) = FilledTonalButton(onClick) { Text(text) }

/** A heading that folds what is under it. */
@Composable
internal fun FoldRow(
    isUnfolded: Boolean,
    onFold: () -> Unit,
    modifier: Modifier = Modifier,
    /** With a long press. */
    onMore: (() -> Unit)? = null,
    content: @Composable RowScope.() -> Unit,
) {
    val state = stringResource(if (isUnfolded) R.string.unfolded else R.string.folded)
    Row(
        modifier
            .fillMaxWidth()
            .combinedClickable(
                onClickLabel = stringResource(if (isUnfolded) R.string.fold else R.string.unfold),
                role = Role.Button,
                onLongClickLabel = onMore?.let { stringResource(R.string.more) },
                onLongClick = onMore,
                onClick = onFold,
            )
            .semantics {
                heading()
                stateDescription = state
            }
            .heightIn(min = 48.dp)
            .padding(horizontal = 12.dp, vertical = 8.dp),
        horizontalArrangement = Arrangement.spacedBy(8.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Icon(
            painterResource(if (isUnfolded) R.drawable.ic_unfolded else R.drawable.ic_folded),
            contentDescription = null,
            tint = MaterialTheme.colorScheme.onSurfaceVariant,
        )
        content()
    }
}
