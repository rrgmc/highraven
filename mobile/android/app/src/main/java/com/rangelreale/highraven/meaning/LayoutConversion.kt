package com.rangelreale.highraven.meaning

import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive

/**
 * The look that a view had before there were layouts: that of its switches, and with the symbols
 * [inAll] views where it did not choose its own.
 */
fun lookOfSwitches(settings: SessionListSettings, inAll: SymbolLook): SessionLook {
    val symbols = settings.symbols.over(inAll)
    val full = SessionLook()
    return SessionLook(
        state = if (symbols.state) SessionLook.Mark.Symbol else full.state,
        status = if (symbols.status) SessionLook.Mark.Symbol else full.status,
        progress = if (settings.tasks) full.progress else SessionLook.Progress.Hidden,
        summary = settings.summaries,
        repositories = if (settings.repositories) full.repositories else SessionLook.Repositories.Hidden,
        pulls = if (settings.pulls) full.pulls else SessionLook.Pulls.Hidden,
        context = if (settings.context) full.context else SessionLook.Context.Hidden,
        lastActivity = settings.times,
    )
}

data class ConvertedLooks(val layouts: SessionLayouts, val views: Views)

/**
 * Gives each view of the sessions a layout that looks as it did before there were any: Full, or one
 * named after the first view that has it. The look of the whole app, [inAll], becomes the default.
 * The old switches stay in the views. A view that names a layout is left alone, and so is everything
 * once [SessionLayouts.isConverted] says that it was done.
 *
 * It does not say so itself. Write the layouts first, so that no view names one that is not there,
 * then the views, and then [SessionLayouts.converted]. An app that ends in between begins again, and
 * finds the layouts that it has made.
 */
fun convertedLooks(views: Views, inAll: SymbolLook, layouts: SessionLayouts, newId: () -> String): ConvertedLooks {
    if (layouts.isConverted) return ConvertedLooks(layouts, views)
    var all = layouts
    fun idOf(look: SessionLook, name: String): String =
        all.findByLook(look)?.id ?: newId().also { all = all.added(it, name, look) }

    val converted = views.views.map { view ->
        val settings = SessionListSettings.fromJson(view.settings)
        if (view.type != View.SESSIONS || settings.layout.isNotEmpty()) return@map view
        val id = idOf(lookOfSwitches(settings, inAll), view.name)
        // Only this key: the switches stay as they were written.
        view.copy(settings = JsonObject(view.settings + (SessionListSettings.LAYOUT to JsonPrimitive(id))))
    }
    val standard = idOf(lookOfSwitches(SessionListSettings(), inAll), "From Settings")
    return ConvertedLooks(all.withDefault(standard), views.copy(views = converted))
}
