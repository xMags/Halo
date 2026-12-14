package com.lastprojects.halo.screens.player

import com.lastprojects.halo.api.AddonSource
import com.lastprojects.halo.api.AddonSubtitles
import com.lastprojects.halo.api.Subtitle
import com.lastprojects.halo.player.PlayerTrack
import com.lastprojects.halo.player.PlayerTracks
import com.lastprojects.halo.storage.SubtitleChoice
import com.lastprojects.halo.storage.SubtitleChoiceKind
import com.lastprojects.halo.ui.languageMatches
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.async
import kotlinx.coroutines.test.runTest
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertFailsWith
import kotlin.test.assertNull
import kotlin.test.assertTrue

class PlayerSubtitleOptionsTest {

    private val tracks = PlayerTracks(
        subtitles = listOf(
            PlayerTrack(id = "4", label = "English, Signs & Songs", language = "eng", codec = "ass"),
            PlayerTrack(id = "5", label = "English (SDH)", language = "eng", codec = "subrip"),
            PlayerTrack(id = "6", label = "Japanese", language = "jpn", codec = "hdmv_pgs_subtitle"),
        ),
    )

    private val addons = addonSubtitleOptions(
        listOf(
            AddonSubtitles(
                addon = AddonSource("opensubtitles", "OpenSubtitles"),
                subtitles = listOf(
                    Subtitle(id = "6821194", url = "https://subs.test/6821194.srt", lang = "eng"),
                    Subtitle(id = "774120", url = "https://subs.test/774120.vtt?sig=abc", lang = "spa"),
                ),
            ),
            AddonSubtitles(
                addon = AddonSource("kitsunekko", "Kitsunekko"),
                // Same id as another addon's result: ids are only unique within
                // the addon that minted them.
                subtitles = listOf(Subtitle(id = "6821194", url = "https://subs.test/jp.ass", lang = "ja")),
            ),
        ),
    )

    /** A popular film's worth of results: several languages, uneven counts. */
    private val manyAddons = addonSubtitleOptions(
        listOf(
            AddonSubtitles(
                addon = AddonSource("opensubtitles", "OpenSubtitles"),
                subtitles = listOf(
                    Subtitle(id = "en-1", url = "https://subs.test/en-1.srt", lang = "eng"),
                    Subtitle(id = "en-2", url = "https://subs.test/en-2.srt", lang = "eng"),
                    Subtitle(id = "es-1", url = "https://subs.test/es-1.srt", lang = "spa"),
                    Subtitle(id = "jp-1", url = "https://subs.test/jp-1.ass", lang = "jpn"),
                ),
            ),
            AddonSubtitles(
                addon = AddonSource("subdl", "SubDL"),
                subtitles = listOf(Subtitle(id = "en-3", url = "https://subs.test/en-3.srt", lang = "eng")),
            ),
            AddonSubtitles(
                addon = AddonSource("kitsunekko", "Kitsunekko"),
                subtitles = listOf(Subtitle(id = "jp-2", url = "https://subs.test/jp-2.ass", lang = "jpn")),
            ),
        ),
    )

    @Test
    fun optionsAreScopedByAddonSoTwoAddonsCannotCollide() {
        assertEquals(
            listOf("opensubtitles:6821194", "opensubtitles:774120", "kitsunekko:6821194"),
            addons.map { it.id },
        )
        assertEquals("English · 6821194", addons[0].detail)
    }

    @Test
    fun formatsComeFromTheUrlWithoutItsQueryString() {
        assertEquals("SRT", addons[0].format)
        // A signed URL ends in a signature; the extension is before the query.
        assertEquals("VTT", addons[1].format)
        assertEquals("ASS", addons[2].format)
        assertNull(subtitleFileFormat("https://subs.test/download?id=12"))
    }

    @Test
    fun nothingRememberedAndNoPreferenceLeavesTheEnginesOwnChoiceAlone() {
        assertEquals(
            SubtitleSelection.Unchanged,
            resolveSubtitleSelection(null, tracks, addons, preferredLang = null),
        )
    }

    @Test
    fun aPreferredLanguagePicksTheFilesOwnTrackOverAnAddonResult() {
        // The in-file track is already timed to this exact file and costs no
        // request, so at equal language it wins.
        assertEquals(
            SubtitleSelection.Embedded("4"),
            resolveSubtitleSelection(null, tracks, addons, preferredLang = "eng"),
        )
    }

    @Test
    fun aPreferredLanguageTheFileLacksFallsToAnAddon() {
        assertEquals(
            SubtitleSelection.External(addons[1]),
            resolveSubtitleSelection(null, tracks, addons, preferredLang = "spa"),
        )
    }

    @Test
    fun theSecondLanguageStandsInOnlyWhenNothingSpeaksTheFirst() {
        // French is nowhere, so the second language decides.
        assertEquals(
            SubtitleSelection.External(addons[1]),
            resolveSubtitleSelection(null, tracks, addons, preferredLang = "fre", secondaryLang = "spa"),
        )
        // The first language from an addon beats the second in the file.
        assertEquals(
            SubtitleSelection.External(addons[1]),
            resolveSubtitleSelection(null, tracks, addons, preferredLang = "spa", secondaryLang = "eng"),
        )
        // Without a first language the second means nothing, as on the desktop.
        assertEquals(
            SubtitleSelection.Unchanged,
            resolveSubtitleSelection(null, tracks, addons, preferredLang = null, secondaryLang = "eng"),
        )
    }

    @Test
    fun onlyTheViewersLanguagesAreListedWhenTheyAskedForThat() {
        val wanted = wantedSubtitleLanguages("eng", "spa")
        assertEquals(listOf("eng", "spa"), wanted)
        assertTrue(subtitleListed("en", selected = false, wanted, preferredOnly = true, showAll = false))
        assertTrue(subtitleListed("spa", selected = false, wanted, preferredOnly = true, showAll = false))
        assertFalse(subtitleListed("jpn", selected = false, wanted, preferredOnly = true, showAll = false))
        // The one on, an untagged one, and everything once asked for, stay.
        assertTrue(subtitleListed("jpn", selected = true, wanted, preferredOnly = true, showAll = false))
        assertTrue(subtitleListed(null, selected = false, wanted, preferredOnly = true, showAll = false))
        assertTrue(subtitleListed("jpn", selected = false, wanted, preferredOnly = true, showAll = true))
        // Off, or no language chosen, lists everything.
        assertTrue(subtitleListed("jpn", selected = false, wanted, preferredOnly = false, showAll = false))
        assertTrue(subtitleListed("jpn", selected = false, emptyList(), preferredOnly = true, showAll = false))
    }

    @Test
    fun theSecondAudioLanguageFollowsTheFirstInTheEnginesList() {
        val codes = preferredAudioCodes("jpn", "eng")
        assertTrue(codes.indexOf("jpn") < codes.indexOf("eng"))
        assertTrue(preferredAudioCodes(null, "eng").isEmpty())
    }

    @Test
    fun groupsLeadWithTheFirstLanguageThenTheSecond() {
        val groups = subtitleLanguageGroups(manyAddons, preferredLang = "spa", secondaryLang = "jpn")

        assertEquals(listOf("Spanish", "Japanese", "English"), groups.map { it.language })
    }

    @Test
    fun offIsRememberedAsADecisionAndRestoredAsOne() {
        assertEquals(
            SubtitleSelection.Off,
            resolveSubtitleSelection(
                SubtitleChoice(kind = SubtitleChoiceKind.Off),
                tracks,
                addons,
                preferredLang = "eng",
            ),
        )
    }

    @Test
    fun anExactTrackNameBeatsTheLanguageItShares() {
        // Two English tracks: the remembered name is what separates them.
        assertEquals(
            SubtitleSelection.Embedded("5"),
            resolveSubtitleSelection(
                SubtitleChoice(kind = SubtitleChoiceKind.Embedded, lang = "eng", trackName = "English (SDH)"),
                tracks,
                addons,
                preferredLang = null,
            ),
        )
    }

    @Test
    fun aSharedTrackNameNeverRestoresAnotherLanguage() {
        // Both tracks are named "Full": the remembered French one must win
        // over the English one listed first.
        val sameNames = PlayerTracks(
            subtitles = listOf(
                PlayerTrack(id = "7", label = "Full", language = "eng", codec = "subrip"),
                PlayerTrack(id = "8", label = "Full", language = "fre", codec = "subrip"),
            ),
        )
        assertEquals(
            SubtitleSelection.Embedded("8"),
            resolveSubtitleSelection(
                SubtitleChoice(kind = SubtitleChoiceKind.Embedded, lang = "fre", trackName = "Full"),
                sameNames,
                addons,
                preferredLang = null,
            ),
        )
    }

    @Test
    fun aRememberedTrackMissingFromThisReleaseFallsBackToItsLanguage() {
        // The next episode is a different release with different track names,
        // which is exactly the case the language fallback exists for.
        assertEquals(
            SubtitleSelection.Embedded("4"),
            resolveSubtitleSelection(
                SubtitleChoice(kind = SubtitleChoiceKind.Embedded, lang = "eng", trackName = "Full Subtitles"),
                tracks,
                addons,
                preferredLang = null,
            ),
        )
    }

    @Test
    fun aRememberedLanguageAbsentFromTheFileIsLookedForInAddonResults() {
        assertEquals(
            SubtitleSelection.External(addons[1]),
            resolveSubtitleSelection(
                SubtitleChoice(kind = SubtitleChoiceKind.Embedded, lang = "spa", trackName = "Spanish"),
                tracks,
                addons,
                preferredLang = null,
            ),
        )
    }

    @Test
    fun groupsLeadWithThePreferredLanguageThenWithTheFullestList() {
        val groups = subtitleLanguageGroups(manyAddons, preferredLang = "spa")

        assertEquals(listOf("Spanish", "English", "Japanese"), groups.map { it.language })
        assertEquals(listOf(1, 3, 2), groups.map { it.options.size })
        // Inside a group the addon's own ranking survives.
        assertEquals(
            listOf("opensubtitles:en-1", "opensubtitles:en-2", "subdl:en-3"),
            groups[1].options.map { it.id },
        )
    }

    @Test
    fun groupsWithNoPreferenceLeadWithTheFullestListThenAlphabetically() {
        val groups = subtitleLanguageGroups(manyAddons, preferredLang = null)

        assertEquals(listOf("English", "Japanese", "Spanish"), groups.map { it.language })
    }

    @Test
    fun codesTheLabelMapCallsOneLanguageShareAGroup() {
        val options = addonSubtitleOptions(
            listOf(
                AddonSubtitles(
                    addon = AddonSource("opensubtitles", "OpenSubtitles"),
                    subtitles = listOf(
                        Subtitle(id = "a", url = "https://subs.test/a.srt", lang = "ger"),
                        Subtitle(id = "b", url = "https://subs.test/b.srt", lang = "deu"),
                        // Unknown to the map, so it stands on its own rather
                        // than being guessed into someone else's group.
                        Subtitle(id = "c", url = "https://subs.test/c.srt", lang = "xx"),
                    ),
                ),
            ),
        )

        val groups = subtitleLanguageGroups(options, preferredLang = null)

        assertEquals(listOf("German", "xx"), groups.map { it.language })
        assertEquals(2, groups[0].options.size)
    }

    @Test
    fun onlyTheGroupHoldingTheCurrentChoiceOpensItself() {
        val groups = subtitleLanguageGroups(manyAddons, preferredLang = null)

        assertEquals(
            setOf("Japanese"),
            defaultExpandedSubtitleLanguages(groups, selectedAddonId = "kitsunekko:jp-2"),
        )
        // Nothing chosen yet: the first group, which is the preferred language
        // when there is one and the fullest list when there is not.
        assertEquals(setOf("English"), defaultExpandedSubtitleLanguages(groups, selectedAddonId = null))
        assertEquals(emptySet(), defaultExpandedSubtitleLanguages(emptyList(), selectedAddonId = null))
    }

    @Test
    fun anExternalChoiceIsRefoundByItsAddonId() {
        assertEquals(
            SubtitleSelection.External(addons[0]),
            resolveSubtitleSelection(
                SubtitleChoice(kind = SubtitleChoiceKind.External, lang = "eng", subId = "6821194"),
                tracks,
                addons,
                preferredLang = null,
            ),
        )
    }

    @Test
    fun anExternalChoiceRemembersItsAddonSoAnotherAddonsSameIdIsNotTaken() {
        val chosen = externalChoice(addons[2])
        assertEquals("kitsunekko", chosen.addonId)
        assertEquals(addons[2], findRememberedAddonSubtitle(chosen, addons))
        assertEquals(addons[0], findRememberedAddonSubtitle(externalChoice(addons[0]), addons))
        // The same addon no longer offering it is not a match, whoever else does.
        assertNull(findRememberedAddonSubtitle(chosen, addons.take(2)))
    }

    @Test
    fun aChoiceRememberedWithoutItsAddonMatchesOnlyAnIdNoOtherAddonShares() {
        val shared = SubtitleChoice(kind = SubtitleChoiceKind.External, lang = "eng", subId = "6821194")
        assertNull(findRememberedAddonSubtitle(shared, addons))
        val unique = SubtitleChoice(kind = SubtitleChoiceKind.External, lang = "spa", subId = "774120")
        assertEquals(addons[1], findRememberedAddonSubtitle(unique, addons))
    }

    @Test
    fun aDownloadsSavedSubtitleIsNotReplacedByAPreferenceOrAnAddonChoice() {
        // Nothing remembered: the preferred language would take the file's track.
        assertEquals(
            SubtitleSelection.Unchanged,
            resolveSubtitleSelection(null, tracks, emptyList(), preferredLang = "eng", savedSubtitle = true),
        )
        // An addon choice the download has no results for became the saved subtitle.
        assertEquals(
            SubtitleSelection.Unchanged,
            resolveSubtitleSelection(
                SubtitleChoice(kind = SubtitleChoiceKind.External, lang = "jpn", subId = "gone"),
                tracks,
                emptyList(),
                preferredLang = null,
                savedSubtitle = true,
            ),
        )
        // What the viewer chose themselves still wins.
        assertEquals(
            SubtitleSelection.Off,
            resolveSubtitleSelection(OffChoice, tracks, emptyList(), preferredLang = "eng", savedSubtitle = true),
        )
        assertEquals(
            SubtitleSelection.Embedded("6"),
            resolveSubtitleSelection(
                SubtitleChoice(kind = SubtitleChoiceKind.Embedded, lang = "jpn", trackName = "Japanese"),
                tracks,
                emptyList(),
                preferredLang = null,
                savedSubtitle = true,
            ),
        )
    }

    @Test
    fun theSelectionWaitsForTheSavedSubtitleToBeSent() {
        fun mayRun(pending: Boolean) = subtitleSelectionMayRun(
            ownState = true,
            opened = true,
            alreadyApplied = false,
            fingerprintSettled = true,
            addonSubtitlesFetching = false,
            addonSubtitlesKnown = true,
            hasEmbeddedSubtitles = true,
            hasAddonSubtitles = false,
            savedSubtitlePending = pending,
        )
        assertFalse(mayRun(pending = true))
        assertTrue(mayRun(pending = false))
    }

    @Test
    fun anExternalChoiceWhoseResultIsGonePrefersAnotherAddonResultInThatLanguage() {
        // The viewer was offered both and chose an addon subtitle, so another
        // addon result in the same language honours that better than the
        // in-file track they passed over.
        assertEquals(
            SubtitleSelection.External(addons[0]),
            resolveSubtitleSelection(
                SubtitleChoice(kind = SubtitleChoiceKind.External, lang = "eng", subId = "no-longer-offered"),
                tracks,
                addons,
                preferredLang = null,
            ),
        )
    }

    @Test
    fun anExternalChoiceNoAddonCanSupplyFallsBackToTheFilesOwnTrack() {
        assertEquals(
            SubtitleSelection.Embedded("6"),
            resolveSubtitleSelection(
                SubtitleChoice(kind = SubtitleChoiceKind.External, lang = "jpn", subId = "gone"),
                tracks,
                addonSubtitles = emptyList(),
                preferredLang = null,
            ),
        )
    }

    @Test
    fun aDownloadedChoiceIsRestoredLikeAnExternalOne() {
        // This screen has no on-disk copies, so the addon result for the same
        // language is the closest true answer rather than nothing.
        assertEquals(
            SubtitleSelection.External(addons[1]),
            resolveSubtitleSelection(
                SubtitleChoice(kind = SubtitleChoiceKind.Downloaded, lang = "spa", fileName = "spanish.srt"),
                tracks,
                addons,
                preferredLang = null,
            ),
        )
    }

    @Test
    fun aRememberedLanguageNothingCanSupplyChangesNothing() {
        assertEquals(
            SubtitleSelection.Unchanged,
            resolveSubtitleSelection(
                SubtitleChoice(kind = SubtitleChoiceKind.External, lang = "fin", subId = "gone"),
                tracks,
                addons,
                preferredLang = null,
            ),
        )
    }

    @Test
    fun twoAndThreeLetterCodesForOneLanguageAreTheSameLanguage() {
        // Addons send both spellings, and ISO 639-2 itself has two codes for
        // several languages; treating them as different would lose the match.
        assertEquals(
            SubtitleSelection.External(addons[2]),
            resolveSubtitleSelection(
                SubtitleChoice(kind = SubtitleChoiceKind.External, lang = "jpn", subId = "gone"),
                PlayerTracks(),
                addons,
                preferredLang = null,
            ),
        )
        assertEquals(true, languageMatches("fre", "fra"))
        assertEquals(true, languageMatches("de", "ger"))
        // An unknown code still has to match exactly.
        assertEquals(false, languageMatches("xyz", "xyw"))
        assertEquals(false, languageMatches("eng", null))
    }

    @Test
    fun anOlderExternalSubtitleCannotOverwriteANewerSelection() = runTest {
        val coordinator = ExternalSubtitleSelectionCoordinator()
        val firstResolved = CompletableDeferred<String>()
        val loaded = mutableListOf<String>()
        val firstAttempt = coordinator.begin()
        val first = async {
            coordinator.load(
                attempt = firstAttempt,
                resolve = { firstResolved.await() },
                addToPlayer = { loaded += it },
            )
        }

        val secondAttempt = coordinator.begin()
        val secondLoaded = coordinator.load(
            attempt = secondAttempt,
            resolve = { "/cache/second.srt" },
            addToPlayer = { loaded += it },
        )
        firstResolved.complete("/cache/first.srt")

        assertEquals(true, secondLoaded)
        assertFalse(first.await())
        assertEquals(listOf("/cache/second.srt"), loaded)
    }

    @Test
    fun newerSelectionCommitsAfterAnOlderPlayerLoadAlreadyInProgress() = runTest {
        val coordinator = ExternalSubtitleSelectionCoordinator()
        val firstLoadStarted = CompletableDeferred<Unit>()
        val finishFirstLoad = CompletableDeferred<Unit>()
        val loaded = mutableListOf<String>()
        val firstAttempt = coordinator.begin()
        val first = async {
            coordinator.load(
                attempt = firstAttempt,
                resolve = { "/cache/first.srt" },
                addToPlayer = {
                    firstLoadStarted.complete(Unit)
                    finishFirstLoad.await()
                    loaded += it
                },
            )
        }
        firstLoadStarted.await()

        val secondAttempt = coordinator.begin()
        val second = async {
            coordinator.load(
                attempt = secondAttempt,
                resolve = { "/cache/second.srt" },
                addToPlayer = { loaded += it },
            )
        }
        finishFirstLoad.complete(Unit)

        assertFalse(first.await())
        assertEquals(true, second.await())
        assertEquals(listOf("/cache/first.srt", "/cache/second.srt"), loaded)
    }

    @Test
    fun failedExternalLoadCannotUpdateSelectionMemory() = runTest {
        val coordinator = ExternalSubtitleSelectionCoordinator()
        val attempt = coordinator.begin()
        var remembered = false

        assertFailsWith<IllegalStateException> {
            coordinator.load(
                attempt = attempt,
                resolve = { throw IllegalStateException("fixture download failed") },
                addToPlayer = {},
                onLoaded = { remembered = true },
            )
        }

        assertFalse(remembered)
    }

    /** Every input ready: this item's file open, hashing settled, the query answered. */
    private fun selectionMayRun(
        ownState: Boolean = true,
        opened: Boolean = true,
        alreadyApplied: Boolean = false,
        fingerprintSettled: Boolean = true,
        addonSubtitlesFetching: Boolean = false,
        addonSubtitlesKnown: Boolean = true,
        hasEmbeddedSubtitles: Boolean = true,
        hasAddonSubtitles: Boolean = true,
    ): Boolean = subtitleSelectionMayRun(
        ownState = ownState,
        opened = opened,
        alreadyApplied = alreadyApplied,
        fingerprintSettled = fingerprintSettled,
        addonSubtitlesFetching = addonSubtitlesFetching,
        addonSubtitlesKnown = addonSubtitlesKnown,
        hasEmbeddedSubtitles = hasEmbeddedSubtitles,
        hasAddonSubtitles = hasAddonSubtitles,
    )

    @Test
    fun selectionRunsOnceEveryInputIsIn() {
        assertTrue(selectionMayRun())
        assertTrue(selectionMayRun(hasAddonSubtitles = false))
        assertTrue(selectionMayRun(hasEmbeddedSubtitles = false))
    }

    /**
     * The name-based answer usually lands while the source is still being
     * hashed. Restoring on it would miss a remembered hash-matched subtitle and
     * settle for its language.
     */
    @Test
    fun selectionWaitsForHashingEvenWhenTheNameBasedAnswerIsIn() {
        assertFalse(selectionMayRun(fingerprintSettled = false))
    }

    @Test
    fun selectionWaitsForTheQueryToAnswer() {
        assertFalse(selectionMayRun(addonSubtitlesKnown = false))
        assertFalse(selectionMayRun(addonSubtitlesFetching = true))
    }

    @Test
    fun selectionDoesNotRunForAnotherItemOrTwice() {
        assertFalse(selectionMayRun(ownState = false))
        assertFalse(selectionMayRun(alreadyApplied = true))
    }

    /**
     * The addon results can be in before the engine has opened the file. Run
     * then, a remembered in-file track is not in the list yet and the restore
     * settles for an addon result or nothing, which it never revisits.
     */
    @Test
    fun selectionWaitsForTheFileToOpenEvenWhenTheAddonResultsAreIn() {
        assertFalse(selectionMayRun(opened = false))
        assertFalse(selectionMayRun(opened = false, hasEmbeddedSubtitles = false))
    }

    @Test
    fun selectionWaitsWhileThereIsNothingToChooseFrom() {
        assertFalse(selectionMayRun(hasEmbeddedSubtitles = false, hasAddonSubtitles = false))
    }

    /**
     * An addon subtitle once added: mpv lists it as an external track titled
     * with the option id, and reports whatever codec it detected.
     */
    private fun withAddedAddonSubtitle(option: AddonSubtitleOption): PlayerTracks = tracks.copy(
        subtitles = tracks.subtitles + PlayerTrack(
            id = "7",
            label = option.id,
            language = option.lang,
            codec = "subrip",
            external = true,
        ),
        selectedSubtitleId = "7",
    )

    @Test
    fun chipNamesASelectedAddonSubtitleByItsLanguageAndUrlFormat() {
        val option = addons.first { it.id == "opensubtitles:6821194" }

        assertEquals(
            SubtitleChipText(value = "English", badge = ".SRT"),
            subtitleChipText(withAddedAddonSubtitle(option), addons, option.id),
        )
    }

    @Test
    fun chipLeavesTheBadgeOffWhenTheAddonUrlNamesNoFormat() {
        val option = addonSubtitleOptions(
            listOf(
                AddonSubtitles(
                    addon = AddonSource("opensubtitles", "OpenSubtitles"),
                    subtitles = listOf(Subtitle(id = "9", url = "https://subs.test/download?id=9", lang = "spa")),
                ),
            ),
        )

        assertEquals(
            SubtitleChipText(value = "Spanish", badge = null),
            subtitleChipText(withAddedAddonSubtitle(option.single()), option, option.single().id),
        )
    }

    @Test
    fun chipReadsTheEngineTrackWhenAnEmbeddedOneIsSelected() {
        assertEquals(
            SubtitleChipText(value = "jpn", badge = ".PGS"),
            subtitleChipText(tracks.copy(selectedSubtitleId = "6"), addons, selectedAddonId = null),
        )
    }

    @Test
    fun chipReadsTheLanguageOfAnAddedTrackThatIsNotAnAddonResult() {
        val downloaded = tracks.copy(
            subtitles = tracks.subtitles + PlayerTrack(
                id = "8",
                label = "Downloaded subtitle",
                language = "eng",
                codec = "subrip",
                external = true,
            ),
            selectedSubtitleId = "8",
        )

        assertEquals(
            SubtitleChipText(value = "eng", badge = ".SRT"),
            subtitleChipText(downloaded, addons, selectedAddonId = null),
        )
    }

    @Test
    fun chipReadsOffWhenNothingIsSelected() {
        assertEquals(
            SubtitleChipText(value = "Off", badge = null),
            subtitleChipText(tracks, addons, selectedAddonId = null),
        )
    }

    @Test
    fun chipFallsBackToTheEngineTrackWhenTheSelectedAddonResultIsGone() {
        val option = addons.first { it.id == "opensubtitles:6821194" }

        assertEquals(
            SubtitleChipText(value = "eng", badge = ".SRT"),
            subtitleChipText(withAddedAddonSubtitle(option), emptyList(), option.id),
        )
    }

    @Test
    fun theFilesOwnListLeavesOutAddedAddonSubtitles() {
        val option = addons.first { it.id == "opensubtitles:6821194" }

        assertEquals(tracks.subtitles, inFileSubtitleTracks(withAddedAddonSubtitle(option).subtitles, addons))
    }

    @Test
    fun theFilesOwnListKeepsOtherAddedTracks() {
        val downloaded = PlayerTrack(id = "8", label = "Downloaded subtitle", external = true)

        assertEquals(
            tracks.subtitles + downloaded,
            inFileSubtitleTracks(tracks.subtitles + downloaded, addons),
        )
    }

    /** Only an added track hides: an embedded one titled like an id is the file's own. */
    @Test
    fun theFilesOwnListKeepsAnEmbeddedTrackThatHappensToShareAnId() {
        val embedded = PlayerTrack(id = "9", label = "opensubtitles:6821194")

        assertEquals(
            tracks.subtitles + embedded,
            inFileSubtitleTracks(tracks.subtitles + embedded, addons),
        )
    }
}
