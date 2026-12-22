package com.rangelreale.highraven

import org.junit.Assert.assertTrue
import org.junit.Assume.assumeTrue
import org.junit.Test

class SharedCasesTest {
    @Test
    fun theFolderIsTheRepositorys() {
        assertTrue("${SharedCases.folder}", SharedCases.folder.resolve("../CMakeLists.txt").isFile)
    }

    @Test
    fun theCasesCanBeRead() {
        assumeTrue("no tests/cases yet", SharedCases.folder.isDirectory)
        val files = SharedCases.files()
        assertTrue("no case in ${SharedCases.folder}", files.isNotEmpty())
        for (file in files) assertTrue("$file", file.readText().trimStart().startsWith("{") || file.readText().trimStart().startsWith("["))
    }
}
