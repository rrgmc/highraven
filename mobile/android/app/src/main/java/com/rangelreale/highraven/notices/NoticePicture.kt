package com.rangelreale.highraven.notices

import android.content.res.AssetManager
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Path
import android.graphics.PorterDuff
import android.graphics.PorterDuffXfermode
import android.graphics.RectF
import android.graphics.Typeface
import androidx.core.graphics.createBitmap
import androidx.core.graphics.toColorInt
import androidx.core.graphics.withClip
import androidx.core.graphics.withTranslation
import com.rangelreale.highraven.meaning.LibraryIcon
import com.rangelreale.highraven.meaning.Needs
import com.rangelreale.highraven.meaning.Notice
import com.rangelreale.highraven.meaning.PillLooks
import com.rangelreale.highraven.ui.PillIcons
import com.rangelreale.highraven.ui.androidPathsOf

/**
 * The square picture beside the text of a notification: the notice's project, with its status as a badge at a
 * corner. The project has the icon chosen for its pill, or its initials. The same as on the desktop, with the same
 * measures (src/ui/rows/NoticePicture.cpp).
 */
class NoticePicture(private val assets: AssetManager) {
    /** What the badge of a status has: a letter, or an icon of the set. */
    private class Sign(val color: Int, val letter: String = "", val icon: String = "", val isGuess: Boolean = false)

    fun draw(notice: Notice, looks: PillLooks): Bitmap {
        val bitmap = createBitmap(SIDE, SIDE)
        val canvas = Canvas(bitmap)
        val sign = signOf(notice.kind, notice.reason)
        if (notice.project.isEmpty()) {
            canvas.sign(middle(RectF(0f, 0f, SIDE.toFloat(), SIDE.toFloat()), 0.94f), sign)
            return bitmap
        }
        canvas.project(notice.project, looks)
        // A gap between the two, through which the notification shows.
        val around = RectF(BADGE).apply { inset(-GAP, -GAP) }
        canvas.drawRoundRect(around, around.width() * ROUND, around.width() * ROUND, clear)
        canvas.sign(BADGE, sign)
        return bitmap
    }

    private fun Canvas.project(project: String, looks: PillLooks) {
        val chosen = looks.of("project", project).icon
        val image = looks.imageOf(chosen)?.let { BitmapFactory.decodeByteArray(it.png, 0, it.png.size) }
        if (image != null) {
            // It has its own shape, and only loses its corners where it fills the square.
            val shape = Path().apply { addRoundRect(PROJECT, PROJECT.width() * ROUND, PROJECT.width() * ROUND, Path.Direction.CW) }
            withClip(shape) { drawBitmap(image, null, PROJECT, Paint(Paint.FILTER_BITMAP_FLAG)) }
            return
        }
        val icon = if (chosen.isEmpty()) null else PillIcons.now(assets).find(chosen)
        // A logo has its own color for the tile, as its app's icon mostly has.
        val color = (icon?.color?.takeIf { it.length == 6 }?.let { "#$it" } ?: ProjectSign.colorOf(project)).toColorInt()
        val ink = if (isPale(color)) Color.BLACK else Color.WHITE
        tile(PROJECT, color)
        // Up and to the left, away from the badge.
        if (icon != null) {
            icon(RectF(30f, 26f, 166f, 162f), icon, ink)
        } else {
            letters(RectF(26f, 36f, 182f, 116f), ProjectSign.initialsOf(project), ink)
        }
    }

    private fun Canvas.sign(place: RectF, sign: Sign) {
        tile(place, sign.color)
        if (sign.isGuess) tile(middle(place, 0.82f), Color.WHITE)
        val ink = if (sign.isGuess) sign.color else Color.WHITE
        val icon = if (sign.icon.isEmpty()) null else PillIcons.now(assets).find(sign.icon)
        if (icon != null) icon(middle(place, 0.74f), icon, ink) else letters(middle(place, 0.56f), sign.letter, ink)
    }

    private fun Canvas.tile(place: RectF, color: Int) =
        drawRoundRect(place, place.width() * ROUND, place.width() * ROUND, filled(color))

    private fun Canvas.icon(place: RectF, icon: LibraryIcon, color: Int) {
        val (fill, lines) = androidPathsOf(icon)
        withTranslation(place.left, place.top) {
            scale(place.width() / BOX, place.width() / BOX)
            drawPath(fill, filled(color))
            val pen = filled(color).apply {
                style = Paint.Style.STROKE
                strokeWidth = 2f
                strokeCap = Paint.Cap.ROUND
                strokeJoin = Paint.Join.ROUND
            }
            drawPath(lines, pen)
        }
    }

    /** By its own outline, so that it stands in the middle whatever the font leaves around it. */
    private fun Canvas.letters(place: RectF, text: String, color: Int) {
        val paint = filled(color).apply {
            typeface = Typeface.DEFAULT_BOLD
            textSize = 100f
        }
        val path = Path().also { paint.getTextPath(text, 0, text.length, 0f, 0f, it) }
        val bounds = RectF().also { path.computeBounds(it, true) }
        if (bounds.isEmpty) return
        val scale = minOf(place.width() / bounds.width(), place.height() / bounds.height())
        withTranslation(place.centerX(), place.centerY()) {
            scale(scale, scale)
            translate(-bounds.centerX(), -bounds.centerY())
            drawPath(path, paint)
        }
    }

    companion object {
        /** In pixels. The system shows it 48 dp wide. */
        const val SIDE = 256

        private const val ROUND = 0.22f // of a tile's side
        private const val GAP = 8f
        private const val BOX = 24f // the side of what the shapes of an icon are in
        private val PROJECT = RectF(4f, 4f, 220f, 220f)

        // It covers a corner of the project.
        private val BADGE = RectF(164f, 164f, 248f, 248f)

        private val clear = Paint(Paint.ANTI_ALIAS_FLAG).apply { xfermode = PorterDuffXfermode(PorterDuff.Mode.CLEAR) }

        private fun filled(color: Int) = Paint(Paint.ANTI_ALIAS_FLAG).apply { this.color = color }

        private fun middle(place: RectF, part: Float) = RectF(place).apply {
            inset(width() * (1 - part) / 2, height() * (1 - part) / 2)
        }

        // As Qt weighs the three.
        internal fun isPale(color: Int) = (Color.red(color) * 11 + Color.green(color) * 16 + Color.blue(color) * 5) / 32 > 170

        private const val ATTENTION = 0xFFD97706.toInt()
        private const val BAD = 0xFFDC2626.toInt()
        private const val GOOD = 0xFF16A34A.toInt()
        private const val MERGED = 0xFF9333EA.toInt()
        private const val UNLANDED = 0xFFA16207.toInt()
        private const val NEUTRAL = 0xFF787880.toInt()

        private fun signOf(kind: String, reason: String): Sign = when (kind) {
            "needs_input" -> if (reason == Needs.APPROVAL) Sign(ATTENTION, icon = "lucide:lock") else Sign(ATTENTION, "?")
            "may_need_input" -> Sign(ATTENTION, "?", isGuess = true)
            "stuck" -> Sign(ATTENTION, icon = "lucide:hourglass")
            "error" -> Sign(BAD, "!")
            "ci_failed" -> Sign(BAD, icon = "lucide:x")
            "pr_blocked" -> Sign(BAD, icon = "lucide:minus")
            "ready_to_merge" -> Sign(GOOD, icon = "lucide:git-pull-request")
            "turn_finished" -> Sign(GOOD, icon = "lucide:check")
            "pr_merged" -> Sign(MERGED, icon = "lucide:git-merge")
            "all_merged" -> Sign(MERGED, icon = "lucide:check-check")
            "tag_passed" -> Sign(GOOD, icon = "lucide:tag")
            "pushed" -> Sign(MERGED, icon = "lucide:arrow-up-to-line")
            "not_landed" -> Sign(UNLANDED, icon = "lucide:arrow-up")
            else -> Sign(NEUTRAL, "i") // one that this version does not know
        }
    }
}
