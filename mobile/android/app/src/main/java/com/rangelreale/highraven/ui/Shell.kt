package com.rangelreale.highraven.ui

import androidx.annotation.DrawableRes
import androidx.annotation.StringRes
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.NavigationBar
import androidx.compose.material3.NavigationBarItem
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.tooling.preview.Preview
import androidx.compose.ui.unit.dp
import com.rangelreale.highraven.R

/** The two places at the bottom of the phone's layout. */
enum class Place(
    @param:StringRes val label: Int,
    @param:DrawableRes val icon: Int,
    @param:StringRes val notPaired: Int,
) {
    Now(R.string.place_now, R.drawable.ic_place_now, R.string.not_paired_now),
    Views(R.string.place_views, R.drawable.ic_place_views, R.string.not_paired_views),
}

@Composable
fun Shell() {
    var place by rememberSaveable { mutableStateOf(Place.Now) }
    Scaffold(
        bottomBar = {
            NavigationBar {
                Place.entries.forEach {
                    NavigationBarItem(
                        selected = it == place,
                        onClick = { place = it },
                        icon = { Icon(painterResource(it.icon), contentDescription = null) },
                        label = { Text(stringResource(it.label)) },
                    )
                }
            }
        },
    ) { padding ->
        NotPaired(stringResource(place.notPaired), Modifier.padding(padding))
    }
}

@Composable
private fun NotPaired(text: String, modifier: Modifier = Modifier) {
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
    }
}

@Preview
@Composable
private fun ShellPreview() {
    HighRavenTheme { Shell() }
}
