package com.rangelreale.highraven.ui

import android.content.res.AssetManager
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.layout.Column
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import com.rangelreale.highraven.R
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

/** Where the build puts the repository's LICENSE and licenses/android (build.gradle.kts). */
private const val FOLDER = "licenses"

/** The licenses as plain text: a list of the files, and the one that was chosen. */
@Composable
internal fun LicensesPage(onBack: () -> Unit) {
    val assets = LocalContext.current.assets
    var chosen by rememberSaveable { mutableStateOf<String?>(null) }
    BackHandler(enabled = chosen != null) { chosen = null }
    val name = chosen
    Page(name?.let(::titleOf) ?: stringResource(R.string.licenses), onBack = { if (name != null) chosen = null else onBack() }) { modifier ->
        if (name == null) {
            val files by produceState(emptyList<Pair<String, String>>()) { value = withContext(Dispatchers.IO) { filesIn(assets) } }
            Reading(modifier) {
                Column { files.forEach { (file, about) -> MoreLine(titleOf(file), about) { chosen = file } } }
            }
        } else {
            val text by produceState(emptyList<String>(), name) { value = withContext(Dispatchers.IO) { paragraphs(read(assets, name)) } }
            Reading(modifier) { text.forEach { Text(it, style = MaterialTheme.typography.bodyMedium) } }
        }
    }
}

/** Each file with its first line, and this app's own first. */
private fun filesIn(assets: AssetManager): List<Pair<String, String>> = assets.list(FOLDER).orEmpty()
    .sortedBy { if (it == OWN) "" else it }
    .map { file -> file to read(assets, file).lineSequence().first { it.isNotBlank() }.trim() }

private fun read(assets: AssetManager, file: String): String = assets.open("$FOLDER/$file").bufferedReader().use { it.readText() }

/** TalkBack reads one at a time. */
private fun paragraphs(text: String) = text.split(Regex("\\R\\s*\\R")).map { it.trim('\n', '\r') }.filter { it.isNotBlank() }

private const val OWN = "High Raven.txt"

private fun titleOf(file: String) = file.removeSuffix(".txt")
