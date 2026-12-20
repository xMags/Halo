package com.lastprojects.halo.tv.player

/*
 * What a source's own naming says about its sound, read before the file is
 * opened, so a file can start in the engine that plays its sound here
 * without being opened twice. Only a hint: the file's tracks decide once it
 * is open, and a wrong hint costs one more opening, as every such file did
 * before.
 */

/**
 * The Dolby format the source named by [texts] (its name, title and file
 * name, any of them null) carries, or null when its naming names no Dolby
 * sound, or also names a sound only mpv plays here (TrueHD, DTS): a file
 * that carries both often starts on the one the second engine cannot play.
 */
internal fun sourceSoundHint(vararg texts: String?): PassthroughFormat? {
    val text = texts.filterNotNull().joinToString(" ")
    if (text.isBlank()) return null
    if (OnlyMpv.any { it.containsMatchIn(text) }) return null
    if (DolbyPlus.any { it.containsMatchIn(text) }) return PassthroughFormat.Eac3
    if (Dolby.any { it.containsMatchIn(text) }) return PassthroughFormat.Ac3
    return null
}

private fun word(pattern: String) = Regex(pattern, RegexOption.IGNORE_CASE)

// The channel count is often glued on ("DDP5.1", "DD+7.1", "AC3.5.1"), so
// a name ends at anything that is not a letter.
private val OnlyMpv = listOf(
    word("""\btrue[ ._-]?hd(?![a-z])"""),
    word("""\bdts(?![a-z])"""),
)

// Atmos on a streaming release is carried in Dolby Digital Plus; on a disc
// it rides on TrueHD, which [OnlyMpv] has already ruled out.
private val DolbyPlus = listOf(
    word("""\bddp(?![a-z])"""),
    word("""\bdd\+"""),
    word("""\bdd[ ._-]?plus(?![a-z])"""),
    word("""\be-?ac-?3(?![a-z])"""),
    word("""\batmos(?![a-z])"""),
    word("""\bdolby[ ._-]?digital[ ._-]?plus(?![a-z])"""),
)

private val Dolby = listOf(
    word("""\bdd(?![a-z+])"""),
    word("""\bac-?3(?![a-z])"""),
    word("""\bdolby[ ._-]?digital(?![a-z])"""),
)
