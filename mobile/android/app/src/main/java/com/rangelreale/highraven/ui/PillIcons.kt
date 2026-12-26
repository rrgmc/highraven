package com.rangelreale.highraven.ui

import android.content.res.AssetManager
import android.graphics.BitmapFactory
import android.util.LruCache
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.Image
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.FilterQuality
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.PathFillType
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.scale
import androidx.compose.ui.graphics.luminance
import androidx.compose.ui.graphics.vector.PathParser
import androidx.compose.ui.platform.LocalContext
import com.rangelreale.highraven.meaning.IconLibrary
import com.rangelreale.highraven.meaning.LibraryIcon
import com.rangelreale.highraven.meaning.PillImage
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext

/** The icon set, read once in the process, and only when something needs it. */
private object PillIcons {
    private val reading = Mutex()

    @Volatile
    var library: IconLibrary? = null
        private set

    suspend fun read(assets: AssetManager): IconLibrary = reading.withLock {
        library ?: withContext(Dispatchers.IO) { assets.open("icons.tsv").use(IconLibrary::read) }.also { library = it }
    }
}

/** The icon set, once [isNeeded]. Null until it is read, which takes a moment. */
@Composable
internal fun iconLibrary(isNeeded: Boolean = true): IconLibrary? {
    val assets = LocalContext.current.assets
    val library by produceState(PillIcons.library, isNeeded) { if (isNeeded && value == null) value = PillIcons.read(assets) }
    return library
}

/** A line icon takes the [ink], and so does a logo that would hardly show on the [ground]. */
internal fun colorOf(icon: LibraryIcon, ink: Color, ground: Color): Color {
    val own = colorFrom("#${icon.color}") ?: return ink
    return if (contrast(own, ground) >= LEAST_CONTRAST) own else ink
}

private fun contrast(one: Color, other: Color): Float {
    val (low, high) = listOf(one.luminance(), other.luminance()).sorted()
    return (high + 0.05f) / (low + 0.05f)
}

/** As on the desktop. */
private const val LEAST_CONTRAST = 1.8f

/** Says nothing by itself: what it stands for is always beside it, or spoken by what holds it. */
@Composable
internal fun PillIcon(icon: LibraryIcon, color: Color, modifier: Modifier = Modifier) {
    val fill = remember(icon) { pathOf(icon.fill).apply { if (icon.isEvenOdd) fillType = PathFillType.EvenOdd } }
    val lines = remember(icon) { pathOf(icon.lines) }
    Canvas(modifier) {
        scale(size.minDimension / BOX, Offset.Zero) {
            drawPath(fill, color)
            drawPath(lines, color, style = Stroke(2f, cap = StrokeCap.Round, join = StrokeJoin.Round))
        }
    }
}

/** Those that showed last, ready to be drawn. An ID is always of the same image. */
private val pictures = LruCache<String, ImageBitmap>(100)

/** Null for one that cannot be read. */
internal fun pictureOf(image: PillImage): ImageBitmap? = pictures[image.id] ?: BitmapFactory.decodeByteArray(image.png, 0, image.png.size)?.let {
    it.setHasMipMap(true) // it is drawn much smaller
    it.asImageBitmap().also { picture -> pictures.put(image.id, picture) }
}

/** In its own colors. It says nothing by itself, as a [PillIcon]. */
@Composable
internal fun PillPicture(picture: ImageBitmap, modifier: Modifier = Modifier) =
    Image(picture, contentDescription = null, modifier.clip(RoundedCornerShape(percent = 20)), filterQuality = FilterQuality.Medium)

private fun pathOf(data: String): Path = if (data.isEmpty()) Path() else PathParser().parsePathString(data).toPath()

/** The side of the box that the shapes are in. */
private const val BOX = 24f
