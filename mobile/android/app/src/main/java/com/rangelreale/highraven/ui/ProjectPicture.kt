package com.rangelreale.highraven.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.toArgb
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import com.rangelreale.highraven.notices.NoticePicture
import com.rangelreale.highraven.notices.ProjectSign

/**
 * The picture of a [project] as its notifications have it ([NoticePicture]), without their badge: the icon that was
 * chosen for its pill, or its initials on a color. An empty project leaves the place empty. TalkBack says the
 * project where it [isSpoken], as nothing else in the row does then.
 */
@Composable
internal fun ProjectPicture(project: String, side: Dp, isSpoken: Boolean) {
    val spoken = Field.Project.spoken(project)
    val place = Modifier.size(side).clearAndSetSemantics { if (isSpoken && project.isNotEmpty()) contentDescription = spoken }
    if (project.isEmpty()) return Box(place)
    val looks = LocalPillLooks.current
    val chosen = looks.of(Field.Project.wire, project).icon
    val image = looks.imageOf(chosen)?.let(::pictureOf)
    if (image != null) return PillPicture(image, place)
    val icon = iconLibrary(chosen.isNotEmpty())?.find(chosen)
    // A logo has its own color for the tile, as its app's icon mostly has.
    val color = icon?.let { colorFrom("#${it.color}") } ?: remember(project) { colorFrom(ProjectSign.colorOf(project)) } ?: Color.Black
    val ink = if (NoticePicture.isPale(color.toArgb())) Color.Black else Color.White
    Box(place.background(color, RoundedCornerShape(percent = 22)), Alignment.Center) {
        if (icon != null) {
            PillIcon(icon, ink, Modifier.fillMaxSize(0.7f))
        } else {
            // By the tile, and not by the size of the texts again.
            val size = with(LocalDensity.current) { (side * 0.42f).toSp() }
            Text(
                ProjectSign.initialsOf(project),
                color = ink,
                style = TextStyle(fontSize = size, lineHeight = size, fontWeight = FontWeight.Bold),
                maxLines = 1,
                softWrap = false,
                overflow = TextOverflow.Visible,
            )
        }
    }
}
