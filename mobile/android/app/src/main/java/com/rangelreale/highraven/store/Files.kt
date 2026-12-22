package com.rangelreale.highraven.store

import java.io.File
import java.io.FileOutputStream
import java.io.IOException
import java.nio.file.Files
import java.nio.file.StandardCopyOption.ATOMIC_MOVE
import java.nio.file.StandardCopyOption.REPLACE_EXISTING

/** Leaves either the old file or the whole new one, whenever it is interrupted. */
internal fun writeWhole(file: File, text: String) {
    file.parentFile?.let { Files.createDirectories(it.toPath()) }
    val part = File(file.path + ".part")
    try {
        FileOutputStream(part).use {
            it.write(text.encodeToByteArray())
            it.fd.sync()
        }
        Files.move(part.toPath(), file.toPath(), ATOMIC_MOVE, REPLACE_EXISTING)
    } finally {
        part.delete()
    }
}

/** Null when there is none, or when it cannot be read. */
internal fun readWhole(file: File): String? = try {
    if (file.exists()) file.readText() else null
} catch (_: IOException) {
    null
}
