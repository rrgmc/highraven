package com.rangelreale.highraven

import java.io.File
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.jsonObject
import org.junit.Assert.fail

/** One case of a file, whose name a test that fails shows. */
class SharedCase(val name: String, val input: JsonObject, private val expected: JsonElement) {
    /** The keys that are expected, for a case that names only some of what there is. */
    val expectedKeys: Set<String> get() = expected.jsonObject.keys

    /** The same for one part of it. */
    fun expectedAt(part: String): Set<String> = expected.jsonObject.getValue(part).jsonObject.keys

    /** The two have to be equal as a whole. */
    fun expect(actual: JsonElement) {
        val difference = differenceBetween(expected, actual)
        if (difference.isNotEmpty()) fail("the case \"$name\": ${difference.removePrefix(": ").removePrefix(".")}")
    }

    override fun toString() = name
}

/** The folder `tests/cases` of the repository, whose files the C++ tests run too. Gradle says where it is. */
object SharedCases {
    val folder = File(checkNotNull(System.getProperty("highraven.cases")) { "Run the tests with Gradle." })

    /** Every case of a file whose inputs all have [keys], and may have [optional], and nothing else. */
    fun of(file: String, keys: Set<String>, optional: Set<String> = emptySet()): List<SharedCase> =
        read(file) { check(it, keys, optional) }

    /** The same for a file whose inputs have keys that depend on what [selector] says. Of these, the [optional] can be missing. */
    fun of(file: String, selector: String, keysByValue: Map<String, Set<String>>, optional: Set<String> = emptySet()): List<SharedCase> =
        read(file) { input ->
            val value = (input[selector] as? JsonPrimitive)?.content
            val keys = checkNotNull(keysByValue[value]) { "no \"$selector\" is called \"$value\"" }
            check(input, keys - optional + selector, keys intersect optional)
        }

    private fun read(file: String, checkInput: (JsonObject) -> Unit): List<SharedCase> {
        val names = mutableSetOf<String>()
        val content = Json.parseToJsonElement(folder.resolve(file).readText()).jsonObject
        check(content, setOf("cases"), setOf("about"))
        val cases = (content.getValue("cases") as JsonArray).map { one ->
            val name = (one.jsonObject["name"] as? JsonPrimitive)?.content.orEmpty()
            try {
                check(one.jsonObject, setOf("name", "input", "expected"), setOf("why"))
                check(name.isNotEmpty() && names.add(name)) { "it needs a name of its own" }
                val input = one.jsonObject.getValue("input").jsonObject
                checkInput(input)
                SharedCase(name, input, one.jsonObject.getValue("expected"))
            } catch (wrong: RuntimeException) {
                throw IllegalStateException("$file, the case \"$name\": ${wrong.message}", wrong)
            }
        }
        check(cases.isNotEmpty()) { "$file has no case" }
        return cases
    }

    private fun check(json: JsonObject, keys: Set<String>, optional: Set<String> = emptySet()) {
        check((keys - json.keys).isEmpty()) { "${keys - json.keys} is missing" }
        check((json.keys - keys - optional).isEmpty()) { "${json.keys - keys - optional} is not known" }
    }
}

/** Where the two differ first, such as "list[1].count: 2, expected 3", or nothing. */
private fun differenceBetween(expected: JsonElement?, actual: JsonElement?): String {
    if (expected == actual) return ""
    if (expected is JsonObject && actual is JsonObject) {
        return (expected.keys + actual.keys).sorted().firstNotNullOf { key ->
            differenceBetween(expected[key], actual[key]).ifEmpty { null }?.let { ".$key$it" }
        }
    }
    if (expected is JsonArray && actual is JsonArray) {
        return (0 until maxOf(expected.size, actual.size)).firstNotNullOf { index ->
            differenceBetween(expected.getOrNull(index), actual.getOrNull(index)).ifEmpty { null }?.let { "[$index]$it" }
        }
    }
    return ": ${actual ?: "nothing"}, expected ${expected ?: "nothing"}"
}
