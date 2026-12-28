package com.lastprojects.halo.device

import com.lastprojects.halo.api.CatalogResponse
import com.lastprojects.halo.api.MetaResponse

/** Cinemeta cuts longer descriptions to 230 characters plus `...`, often inside a word. */
private const val CutLength = 233
private const val CutMark = "..."

/**
 * Ends a description that was cut off at its last whole word. The exact length
 * tells a cut one from a text that trails off on purpose. The same rule as
 * `packages/core/src/addon/descriptions.ts`, held to the same cases.
 */
internal fun endAtWord(description: String): String {
    if (description.length != CutLength || !description.endsWith(CutMark)) return description

    val lastSpace = description.lastIndexOf(' ')
    if (lastSpace <= 0) return description
    return description.take(lastSpace) + "…"
}

internal fun CatalogResponse.withWholeWords(): CatalogResponse =
    copy(metas = metas.map { it.copy(description = it.description?.let(::endAtWord)) })

internal fun MetaResponse.withWholeWords(): MetaResponse =
    copy(meta = meta.copy(description = meta.description?.let(::endAtWord)))
