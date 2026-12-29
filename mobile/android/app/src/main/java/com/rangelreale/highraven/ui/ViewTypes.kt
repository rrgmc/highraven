package com.rangelreale.highraven.ui

import androidx.annotation.StringRes
import androidx.compose.runtime.Composable
import com.rangelreale.highraven.live.Board
import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.meaning.NoJson
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionSearch
import kotlinx.serialization.json.JsonObject

/**
 * A kind of view (docs/mobile.md, "Views"): its name, its settings, their form and what it shows. To
 * add one, write its class and add it to [viewTypesOf]. Nothing around it changes: from the second
 * one on, `+` asks which.
 *
 * The settings are the ones of the desktop's panel of this type, as one JSON object that is stored as
 * it is. Only the type knows what is in it. Keep the keys that you do not know: a newer version put
 * them there.
 */
internal interface ViewType {
    /** In the stored files, as on the desktop, so it never changes. */
    val id: String

    /** Short: "Sessions". Also the name of a new view. */
    @get:StringRes
    val label: Int

    /** One line, for the choice of a type. */
    @get:StringRes
    val about: Int

    /** Of the filter's button and of the form: "Filter and groups". */
    @get:StringRes
    val formTitle: Int

    /** Those of a new view. */
    fun newSettings(): JsonObject = NoJson

    /**
     * What the tab shows. It is there only while it can be seen, so what it loads or follows in an
     * effect ends with it. `rememberSaveable` keeps the place in its list.
     */
    @Composable
    fun Content(shown: ShownView)

    /** Its settings, over the whole page. Each change counts at once. */
    @Composable
    fun Form(form: ShownForm)

    /** One choice of the [Form] that the menu of the tab offers too: "Session layout…". Null for none. */
    @get:StringRes
    val menuChoice: Int? get() = null

    /** Asks for the [menuChoice]. */
    @Composable
    fun MenuChoice(settings: JsonObject, onChange: ((JsonObject) -> JsonObject) -> Unit, onDismiss: () -> Unit) = Unit
}

/** A view on the screen. */
internal class ShownView(
    val state: BoardState,
    val settings: JsonObject,
    val search: SessionSearch,
    val onOpen: (Session) -> Unit,
    /** Takes what is stored by then, so that two quick taps both count. */
    val onChange: ((JsonObject) -> JsonObject) -> Unit,
    /** Opens the form. */
    val onEdit: () -> Unit,
)

/** The settings of a view on the screen. */
internal class ShownForm(
    val state: BoardState,
    val settings: JsonObject,
    /** Takes what is stored by then, so that two quick taps both count. */
    val onChange: ((JsonObject) -> JsonObject) -> Unit,
)

/** Every type that this version knows, in the order in which `+` offers them. */
internal class ViewTypes(vararg types: ViewType) {
    val all: List<ViewType> = types.toList()

    /** Null for one that only a newer version knows. */
    operator fun get(id: String): ViewType? = all.find { it.id == id }
}

/** A type that needs more than the sessions gets the board. */
internal fun viewTypesOf(board: Board) =
    ViewTypes(SessionsType(board), CountsType(board), ActivityType(board), NotificationsType(board), HoursType(board), UsageType())
