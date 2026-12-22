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
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.rangelreale.highraven.R

/** What a session belongs to, in the desktop's colours (`rowcolours` in src/ui/rows/RowDrawing.h). */
internal enum class Field(val colour: Color, @param:DrawableRes val icon: Int, @param:StringRes val spoken: Int) {
    Project(Color(0xFF3B82F6), R.drawable.ic_project, R.string.project_spoken),
    Machine(Color(0xFF14A092), R.drawable.ic_machine, R.string.machine_spoken),
    Account(Color(0xFFA855F7), R.drawable.ic_account, R.string.account_spoken),
}

/** Quieter than a badge: it names something, and says nothing of how it goes. Nothing for an empty [text]. */
@Composable
internal fun FieldPill(field: Field, text: String) {
    if (text.isEmpty()) return
    val isDark = isSystemInDarkTheme()
    val ink = MaterialTheme.colorScheme.onSurface
    val spoken = stringResource(field.spoken, text)
    Row(
        Modifier
            .background(field.colour.copy(alpha = if (isDark) 0.16f else 0.08f), CircleShape)
            .border(1.dp, field.colour.copy(alpha = 0.5f), CircleShape)
            .padding(horizontal = 8.dp, vertical = 2.dp),
        horizontalArrangement = Arrangement.spacedBy(4.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Icon(
            painterResource(field.icon),
            contentDescription = null,
            // It grows with the text.
            Modifier.size(with(LocalDensity.current) { 12.sp.toDp() }),
            tint = lerp(field.colour, ink, if (isDark) 0.45f else 0.25f),
        )
        Text(
            text,
            Modifier.weight(1f, fill = false).semantics { contentDescription = spoken },
            color = ink,
            style = MaterialTheme.typography.labelMedium,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
        )
    }
}
