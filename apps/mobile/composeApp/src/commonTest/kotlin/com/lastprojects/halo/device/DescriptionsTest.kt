package com.lastprojects.halo.device

import com.lastprojects.halo.api.CatalogResponse
import com.lastprojects.halo.api.HaloJson
import com.lastprojects.halo.api.MetaDetail
import com.lastprojects.halo.api.MetaPreview
import com.lastprojects.halo.api.MetaResponse
import com.lastprojects.halo.vectors.RuleVectors
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue

/**
 * The shared vectors (`packages/core/test/vectors/descriptions.json`), the
 * cases `@halo/core`'s `descriptions.test.ts` and the desktop app run.
 */
class DescriptionsTest {
    private val cases = HaloJson.parseToJsonElement(RuleVectors.descriptions)
        .jsonObject.getValue("descriptions").jsonArray.map { it.jsonObject }

    private fun JsonObject.text(name: String) = getValue(name).jsonPrimitive.content

    @Test
    fun onlyACutOffDescriptionIsEndedAtAWholeWord() {
        assertTrue(cases.isNotEmpty())
        for (case in cases) assertEquals(case.text("ended"), endAtWord(case.text("text")), case.text("name"))
    }

    @Test
    fun catalogsAndTitlePagesEndCutOffDescriptions() {
        val cutOff = cases.first()
        val film = MetaPreview(id = "tt1", type = "movie", name = "Film", description = cutOff.text("text"))
        val other = MetaPreview(id = "tt2", type = "movie", name = "Other")
        val catalog = CatalogResponse(metas = listOf(film, other)).withWholeWords()
        assertEquals(listOf(cutOff.text("ended"), null), catalog.metas.map { it.description })

        val detail = MetaDetail(id = "tt1", type = "movie", name = "Film", description = cutOff.text("text"))
        assertEquals(cutOff.text("ended"), MetaResponse(detail).withWholeWords().meta.description)
    }
}
