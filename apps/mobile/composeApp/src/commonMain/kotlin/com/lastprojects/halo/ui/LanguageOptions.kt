package com.lastprojects.halo.ui

data class LanguageOption(val code: String, val label: String)

private val LanguageLabels = mapOf(
    "ara" to "Arabic",
    "ben" to "Bengali",
    "bul" to "Bulgarian",
    "chi" to "Chinese",
    "zho" to "Chinese",
    "cze" to "Czech",
    "ces" to "Czech",
    "dan" to "Danish",
    "dut" to "Dutch",
    "nld" to "Dutch",
    "eng" to "English",
    "est" to "Estonian",
    "fin" to "Finnish",
    "fre" to "French",
    "fra" to "French",
    "ger" to "German",
    "deu" to "German",
    "gre" to "Greek",
    "ell" to "Greek",
    "heb" to "Hebrew",
    "hin" to "Hindi",
    "hrv" to "Croatian",
    "hun" to "Hungarian",
    "ind" to "Indonesian",
    "ita" to "Italian",
    "jpn" to "Japanese",
    "kor" to "Korean",
    "lav" to "Latvian",
    "lit" to "Lithuanian",
    "may" to "Malay",
    "msa" to "Malay",
    "nor" to "Norwegian",
    "per" to "Persian",
    "fas" to "Persian",
    "pol" to "Polish",
    "por" to "Portuguese",
    "pob" to "Portuguese (BR)",
    "rum" to "Romanian",
    "ron" to "Romanian",
    "rus" to "Russian",
    "slo" to "Slovak",
    "slk" to "Slovak",
    "slv" to "Slovenian",
    "spa" to "Spanish",
    "srp" to "Serbian",
    "swe" to "Swedish",
    "tha" to "Thai",
    "tur" to "Turkish",
    "ukr" to "Ukrainian",
    "vie" to "Vietnamese",
    "guj" to "Gujarati",
    "kan" to "Kannada",
    "mal" to "Malayalam",
    "mar" to "Marathi",
    "pan" to "Punjabi",
    "tam" to "Tamil",
    "tel" to "Telugu",
    "urd" to "Urdu",
)

/**
 * A language's name for a code. Files tag tracks with the two-letter form or
 * a region (`en`, `pt-BR`) as often as the three-letter one, so those are
 * folded onto the code the table knows before giving up on the raw tag.
 */
fun languageLabel(code: String): String {
    val key = code.trim().lowercase()
    return LanguageLabels[key] ?: LanguageLabels[languageIdentity(key)] ?: code
}

/**
 * Whether two language codes name the same language.
 *
 * Codes arrive from addons and from track metadata, and the two do not agree on
 * spelling: ISO 639-2 has both a bibliographic and a terminological code for
 * several languages, and some addons send the two-letter form.
 *
 * Beside the labels above rather than in the player, because the same question
 * is asked by anything matching a preference against what a source offers,
 * including the downloads engine choosing which subtitle to keep.
 */
internal fun languageMatches(left: String?, right: String?): Boolean {
    val a = left?.trim()?.lowercase()?.takeIf { it.isNotEmpty() } ?: return false
    val b = right?.trim()?.lowercase()?.takeIf { it.isNotEmpty() } ?: return false
    if (a == b) return true
    return languageIdentity(a) == languageIdentity(b)
}

/**
 * The language a tag names. Files also tag tracks with a region or script
 * (`en-US`, `zh_Hans`), which is the same language as far as a preference
 * goes; Brazilian Portuguese is the one region kept apart, as the settings
 * list offers it on its own.
 */
private fun languageIdentity(tag: String): String {
    val normalized = tag.replace('_', '-')
    if (normalized == "pt-br") return "pob"
    return canonicalLanguage(normalized.substringBefore('-'))
}

/** Every spelling [canonicalLanguage] folds together, by the code it folds them onto. */
private val LanguageSpellings: Map<String, List<String>> = listOf(
    "en", "eng", "es", "spa", "pt", "por", "pb", "pob", "fr", "fre", "fra", "de", "ger", "deu", "it", "ita",
    "nl", "dut", "nld", "pl", "pol", "ru", "rus", "ja", "jpn", "ko", "kor", "zh", "chi", "zho", "ar", "ara",
    "tr", "tur", "sv", "swe", "cs", "cze", "ces", "el", "gre", "ell", "he", "heb", "fa", "per", "fas",
    "ro", "rum", "ron", "hi", "hin", "bn", "ben",
    "gu", "guj", "kn", "kan", "ml", "mal", "mr", "mar", "pa", "pan", "ta", "tam", "te", "tel", "ur", "urd",
).groupBy(::canonicalLanguage)

/**
 * Every code that names the same language as [preferredCode], the given one
 * first: what the engine's own language preference (mpv's `alang`) is given,
 * so it picks the track however the file tagged it.
 */
internal fun languageCodeVariants(preferredCode: String?): List<String> {
    val given = preferredCode?.trim()?.lowercase()?.takeIf { it.isNotEmpty() } ?: return emptyList()
    val identity = languageIdentity(given)
    val regional = if (identity == "pob") listOf("pt-br") else emptyList()
    return (listOf(given) + LanguageSpellings[identity].orEmpty() + regional).distinct()
}

/**
 * Folds the spellings that mean one language onto one code. Only the pairs the
 * addons in use actually produce; an unknown code stays itself, so two unknown
 * codes still have to match exactly.
 */
private fun canonicalLanguage(code: String): String = when (code) {
    "en", "eng" -> "eng"
    "es", "spa" -> "spa"
    "pt", "por" -> "por"
    "pb", "pob" -> "pob"
    "fr", "fre", "fra" -> "fre"
    "de", "ger", "deu" -> "ger"
    "it", "ita" -> "ita"
    "nl", "dut", "nld" -> "dut"
    "pl", "pol" -> "pol"
    "ru", "rus" -> "rus"
    "ja", "jpn" -> "jpn"
    "ko", "kor" -> "kor"
    "zh", "chi", "zho" -> "chi"
    "ar", "ara" -> "ara"
    "tr", "tur" -> "tur"
    "sv", "swe" -> "swe"
    "cs", "cze", "ces" -> "cze"
    "el", "gre", "ell" -> "gre"
    "he", "heb" -> "heb"
    "fa", "per", "fas" -> "per"
    "ro", "rum", "ron" -> "rum"
    "hi", "hin" -> "hin"
    "bn", "ben" -> "ben"
    "gu", "guj" -> "guj"
    "kn", "kan" -> "kan"
    "ml", "mal" -> "mal"
    "mr", "mar" -> "mar"
    "pa", "pan" -> "pan"
    "ta", "tam" -> "tam"
    "te", "tel" -> "tel"
    "ur", "urd" -> "urd"
    else -> code
}

val LanguageOptions = listOf(
    "eng", "spa", "por", "pob", "fre", "ger", "ita", "dut", "pol", "rus",
    "ukr", "swe", "nor", "dan", "fin", "cze", "slo", "slv", "hrv", "srp",
    "hun", "rum", "bul", "gre", "tur", "ara", "heb", "per", "hin", "ben", "tha",
    "vie", "ind", "may", "chi", "jpn", "kor", "est", "lav", "lit",
).map { code -> LanguageOption(code, LanguageLabels.getValue(code)) }
