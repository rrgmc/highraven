package com.rangelreale.highraven

import java.io.File

/** The folder `tests/cases` of the repository, whose files the C++ tests run too. Gradle says where it is. */
object SharedCases {
    val folder = File(checkNotNull(System.getProperty("highraven.cases")) { "Run the tests with Gradle." })

    /** Every case, in a fixed order; empty while the repository has no such folder. */
    fun files(): List<File> =
        folder.walkTopDown().filter { it.isFile && it.extension == "json" }.sortedBy { it.invariantSeparatorsPath }.toList()
}
