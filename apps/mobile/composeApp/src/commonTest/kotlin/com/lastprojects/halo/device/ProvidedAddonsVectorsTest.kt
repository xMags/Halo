package com.lastprojects.halo.device

import com.lastprojects.halo.api.HaloJson
import com.lastprojects.halo.api.Manifest
import com.lastprojects.halo.vectors.RuleVectors
import kotlinx.serialization.json.booleanOrNull
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue

/**
 * The shared vectors (`packages/core/test/vectors/provided-addons.json`), the
 * cases `@halo/core`'s `provided.test.ts` and the desktop app run.
 */
class ProvidedAddonsVectorsTest {
    private val vectors = HaloJson.parseToJsonElement(RuleVectors.providedAddons).jsonObject

    @Test
    fun addressesHashToThePublishedDigests() {
        for ((url, digest) in vectors.getValue("digests").jsonObject) {
            assertEquals(digest.jsonPrimitive.content, transportUrlDigest(url), url)
        }
    }

    @Test
    fun addonsAnotherInstalledAddonProvides() {
        val cases = vectors.getValue("cases").jsonArray
        assertTrue(cases.isNotEmpty())
        for (case in cases) {
            val row = case.jsonObject
            val addons = row.getValue("addons").jsonArray.map { element ->
                val addon = element.jsonObject
                val manifest = addon.getValue("manifest").jsonObject
                ProvidingCandidate(
                    id = addon.getValue("id").jsonPrimitive.content,
                    transportUrl = addon.getValue("transportUrl").jsonPrimitive.content,
                    manifest = Manifest(
                        id = addon.getValue("id").jsonPrimitive.content,
                        version = "1.0.0",
                        name = manifest.getValue("name").jsonPrimitive.content,
                        providedAddons = manifest["providedAddons"],
                    ),
                    turnedOff = addon["turnedOff"]?.jsonPrimitive?.booleanOrNull ?: false,
                )
            }
            val expected = row.getValue("provided").jsonObject.mapValues { it.value.jsonPrimitive.content }
            assertEquals(expected, providedAddons(addons), row.getValue("name").jsonPrimitive.content)
        }
    }
}
