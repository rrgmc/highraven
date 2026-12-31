package com.rangelreale.highraven.ui

import androidx.annotation.DrawableRes
import androidx.annotation.StringRes
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.compositionLocalOf
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.compositeOver
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.TextUnit
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.rangelreale.highraven.R
import com.rangelreale.highraven.meaning.GroupLevel
import com.rangelreale.highraven.meaning.PillLook
import com.rangelreale.highraven.meaning.PillLooks
import com.rangelreale.highraven.meaning.Texts

/** What a session belongs to, in the desktop's colors (`rowcolors` in src/ui/rows/RowDrawing.h). */
internal enum class Field(
    /** What the collector calls it. */
    val wire: String,
    val color: Color,
    @param:DrawableRes private val icon: Int,
    @param:StringRes private val spoken: Int,
) {
    Project("project", Color(0xFF3B82F6), R.drawable.ic_project, R.string.project_spoken),
    Machine("machine", Color(0xFF14A092), R.drawable.ic_machine, R.string.machine_spoken),
    Account("account", Color(0xFFA855F7), R.drawable.ic_account, R.string.account_spoken),
    Agent("agent", Color(0xFF64748B), R.drawable.ic_agent, R.string.agent_spoken),
    ;

    /** Its own one, for what has no other. Each agent that the desktop has a drawing for has it here too. */
    @DrawableRes
    fun iconOf(name: String): Int = if (this != Agent) icon else when (name) {
        "claude" -> R.drawable.ic_agent_claude
        "codex" -> R.drawable.ic_agent_codex
        "gemini" -> R.drawable.ic_agent_gemini
        "antigravity" -> R.drawable.ic_agent_antigravity
        "cursor" -> R.drawable.ic_agent_cursor
        "grok" -> R.drawable.ic_agent_grok
        else -> icon
    }

    /** Whether [iconOf] is a drawing of that agent's own, and not the one of all others. */
    fun hasLogo(name: String): Boolean = iconOf(name) != icon

    /** For what is drawn in its color. */
    val tint: Color
        @Composable get() = lerp(color, MaterialTheme.colorScheme.onSurface, if (isSystemInDarkTheme()) 0.45f else 0.25f)

    /** "shop", or "Claude" */
    fun nameOf(name: String): String = when (this) {
        Project -> Texts.project(name)
        Agent -> Texts.agent(name)
        Machine, Account -> name
    }

    /** "Project: shop", for the screen. */
    @Composable
    fun titled(name: String): String = stringResource(spoken, nameOf(name))

    /** "Project: example/shop", for TalkBack. */
    @Composable
    fun spoken(name: String): String = stringResource(spoken, if (this == Agent) Texts.agent(name) else name)

    companion object {
        /** Null for a level that has no pill. */
        fun of(level: GroupLevel): Field? = entries.find { it.wire == level.wire }
    }
}

/** How the pills below look, as the shown collector has it (docs/pills.md). */
internal val LocalPillLooks = compositionLocalOf { PillLooks() }

/**
 * Quieter than a badge: it names something, and says nothing of how it goes. Nothing for an empty
 * [text]. With [isIcon] it has no name, whatever the [look] shows. TalkBack says the full one always.
 */
@Composable
internal fun FieldPill(
    field: Field,
    text: String,
    look: PillLook = LocalPillLooks.current.of(field.wire, text),
    isIcon: Boolean = false,
    /** Without an outline, as after a title, which so still stands out. */
    isPlain: Boolean = false,
) {
    if (text.isEmpty()) return
    val isDark = isSystemInDarkTheme()
    val ink = MaterialTheme.colorScheme.onSurface
    val spoken = field.spoken(text)
    val label = if (isIcon) "" else look.labelFor(if (field == Field.Project) Texts.project(text) else text)
    val fill = field.color.copy(alpha = if (isDark) 0.16f else 0.08f)
    val shape = if (isPlain) Modifier else Modifier
        .background(fill, CircleShape)
        .border(1.dp, field.color.copy(alpha = 0.5f), CircleShape)
        .padding(horizontal = 8.dp, vertical = 2.dp)
    val surface = MaterialTheme.colorScheme.surface
    Row(
        if (label.isEmpty()) shape.clearAndSetSemantics { contentDescription = spoken } else shape,
        horizontalArrangement = Arrangement.spacedBy(if (label.isEmpty()) 0.dp else 4.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        FieldIcon(field, text, look, 12.sp, if (isPlain) surface else fill.compositeOver(surface))
        // Without a name it is as high as the others.
        Text(
            label,
            if (label.isEmpty()) Modifier else Modifier.weight(1f, fill = false).semantics { contentDescription = spoken },
            color = if (isPlain) MaterialTheme.colorScheme.onSurfaceVariant else ink,
            style = MaterialTheme.typography.labelMedium,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
        )
    }
}

/** The icon of a pill alone, to show on the [ground]. It grows with the text, and says nothing by itself. */
@Composable
internal fun FieldIcon(field: Field, text: String, look: PillLook, size: TextUnit, ground: Color) {
    val place = Modifier.size(with(LocalDensity.current) { size.toDp() })
    // Until the set is read, and for one that is not known here, the field's own.
    val picture = LocalPillLooks.current.imageOf(look.icon)?.let(::pictureOf)
    val chosen = iconLibrary(look.icon.isNotEmpty() && picture == null)?.find(look.icon)
    if (picture != null) {
        PillPicture(picture, place)
    } else if (chosen != null) {
        PillIcon(chosen, colorOf(chosen, field.tint, ground), place)
    } else {
        Icon(painterResource(field.iconOf(text)), contentDescription = null, place, tint = field.tint)
    }
}
