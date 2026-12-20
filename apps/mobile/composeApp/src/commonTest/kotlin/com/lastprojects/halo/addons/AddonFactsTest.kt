package com.lastprojects.halo.addons

import com.lastprojects.halo.api.AddonEntry
import com.lastprojects.halo.api.AddonsResponse
import com.lastprojects.halo.api.CatalogExtra
import com.lastprojects.halo.api.Manifest
import com.lastprojects.halo.api.ManifestBehaviorHints
import com.lastprojects.halo.api.ManifestCatalog
import com.lastprojects.halo.api.ManifestResource
import com.lastprojects.halo.device.AddonResolver
import com.lastprojects.halo.device.DefaultAddonUrls
import com.lastprojects.halo.device.ManifestPreview
import com.lastprojects.halo.screens.AddonOwnership
import com.lastprojects.halo.screens.addons.addonCountsLine
import com.lastprojects.halo.screens.addons.addonViews
import io.ktor.client.HttpClient
import io.ktor.client.engine.mock.MockEngine
import io.ktor.client.engine.mock.respond
import io.ktor.http.HttpHeaders
import io.ktor.http.HttpStatusCode
import io.ktor.http.headersOf
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.test.runTest
import kotlinx.coroutines.withContext
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertIs
import kotlin.test.assertNull
import kotlin.test.assertTrue

/** The desktop's add-on cases (`tst_addons`), ported one for one, and the phone's own. */
class AddonFactsTest {

    private fun manifest(
        resources: List<String> = emptyList(),
        types: List<String> = emptyList(),
        catalogs: List<ManifestCatalog> = emptyList(),
        configurable: Boolean? = null,
        logo: String? = null,
    ) = Manifest(
        id = "test",
        version = "1.0.0",
        name = "Test",
        resources = resources.map { ManifestResource(it) },
        types = types,
        catalogs = catalogs,
        behaviorHints = configurable?.let { ManifestBehaviorHints(configurable = it) },
        logo = logo,
    )

    private fun catalog(type: String, name: String, needsExtra: Boolean = false) = ManifestCatalog(
        type = type,
        id = name.lowercase(),
        name = name,
        extraRequired = if (needsExtra) listOf("lastVideoIds") else emptyList(),
    )

    @Test
    fun anAddonIsSummarizedFromWhatItDeclares() {
        // Cinemeta's catalogs once per type, plus one that needs an extra and is no row.
        val meta = summarizeAddon(
            manifest(
                resources = listOf("catalog", "meta", "addon_catalog"),
                types = listOf("movie", "series"),
                catalogs = listOf(
                    catalog("movie", "Popular"),
                    catalog("series", "Popular"),
                    catalog("movie", "New"),
                    catalog("series", "Last videos", needsExtra = true),
                ),
            ),
        )
        assertEquals(listOf(AddonKind.Catalog, AddonKind.Meta), meta.kinds)
        assertEquals("Movies and series", meta.forLine)
        assertEquals(listOf("Popular", "New"), meta.catalogNames)
        assertEquals(3, meta.catalogCount)

        val streams = summarizeAddon(manifest(resources = listOf("stream"), types = listOf("movie", "series", "anime", "other")))
        assertEquals(listOf(AddonKind.Stream), streams.kinds)
        assertEquals("Movies, series, anime and more", streams.forLine)
        assertEquals(0, streams.catalogCount)

        val empty = summarizeAddon(manifest())
        assertTrue(empty.kinds.isEmpty())
        assertEquals("", empty.forLine)
    }

    @Test
    fun aCatalogWithARequiredExtraIsNoRow() {
        val searchOnly = ManifestCatalog(
            type = "movie",
            id = "search",
            name = "Search",
            extra = listOf(CatalogExtra(name = "search", isRequired = true)),
        )
        val summary = summarizeAddon(manifest(resources = listOf("catalog"), catalogs = listOf(searchOnly)))
        // A catalog resource with nothing to browse adds no rows.
        assertTrue(summary.kinds.isEmpty())
        assertEquals(0, summary.catalogCount)
    }

    @Test
    fun catalogNamesAreTidiedAndKeptOnce() {
        val summary = summarizeAddon(
            manifest(
                resources = listOf("catalog"),
                catalogs = listOf(catalog("movie", "  Top   picks "), catalog("series", "top picks"), catalog("tv", "Channels")),
                types = listOf("tv", "channel", "movie"),
            ),
        )
        assertEquals(listOf("Top picks", "Channels"), summary.catalogNames)
        assertEquals("TV and movies", summary.forLine)
    }

    @Test
    fun aConfigurableAddonNamesItsSettingsPage() {
        val configurable = manifest(configurable = true)
        // A configured address keeps its exact spelling, keys and `|` included.
        assertEquals(
            "https://a.test/providers=x|y,debrid=KEY/configure",
            configureUrl("https://a.test/providers=x|y,debrid=KEY/manifest.json", configurable),
        )
        assertEquals("http://a.test/configure", configureUrl("http://a.test/manifest.json", configurable))
        // Says nothing, or says no.
        assertNull(configureUrl("https://a.test/manifest.json", manifest()))
        assertNull(configureUrl("https://a.test/manifest.json", manifest(configurable = false)))
        // Not an http(s) manifest address.
        assertNull(configureUrl("https://a.test/addon", configurable))
        assertNull(configureUrl("file:///c:/manifest.json", configurable))
        assertNull(configureUrl("javascript:alert(1)//manifest.json", configurable))
        assertNull(configureUrl("", configurable))
        assertNull(configureUrl(null, configurable))
    }

    @Test
    fun anInstallLinkIsReadAsItsAddress() {
        assertEquals("https://a.test/x|y/manifest.json", addonLinkFromPaste("  stremio://a.test/x|y/manifest.json \n"))
        assertEquals("https://a.test/manifest.json", addonLinkFromPaste("STREMIO://a.test/manifest.json"))
        assertEquals("https://a.test/manifest.json", addonLinkFromPaste(" https://a.test/manifest.json"))
        assertEquals("http://a.test/manifest.json", addonLinkFromPaste("http://a.test/manifest.json"))
        assertFalse(isHttpUrl(addonLinkFromPaste("stremio:///discover/x")))
    }

    @Test
    fun onlyAnHttpAddressWithAHostCounts() {
        assertTrue(isHttpUrl("https://a.test/manifest.json"))
        assertTrue(isHttpUrl("http://user@a.test:8080/x"))
        assertFalse(isHttpUrl("https:///x"))
        assertFalse(isHttpUrl("ftp://a.test/manifest.json"))
        assertFalse(isHttpUrl("a.test/manifest.json"))
        assertFalse(isHttpUrl("https://a b.test/"))
    }

    @Test
    fun aChangedAddonKeepsItsPlace() {
        val cinemeta = "https://cinemeta.test/manifest.json"
        val old = "https://t.test/providers=a|b,key=OLD/manifest.json"
        val other = "https://other.test/manifest.json"
        val own = listOf(cinemeta, old, other)
        val builtIn = listOf(cinemeta)
        val global = listOf("https://shared.test/manifest.json")

        // In its own place, from a pasted install link.
        assertEquals(
            Replaced.List(listOf(cinemeta, "https://t.test/providers=a|b,key=NEW/manifest.json", other)),
            replaceAddon(own, global, builtIn, old, " stremio://t.test/providers=a|b,key=NEW/manifest.json "),
        )
        // The same address: nothing to change.
        assertEquals(Replaced.List(own), replaceAddon(own, global, builtIn, old, old))

        fun refused(from: String, pasted: String) = (replaceAddon(own, global, builtIn, from, pasted) as? Replaced.Refused)?.reason
        assertEquals(ReplaceRefusal.NotALink, refused(old, "not a link"))
        assertEquals(ReplaceRefusal.NotALink, refused(old, "file:///c:/manifest.json"))
        assertEquals(ReplaceRefusal.NotALink, refused(old, ""))
        assertEquals(ReplaceRefusal.BuiltIn, refused(cinemeta, "https://new.test/manifest.json"))
        assertEquals(ReplaceRefusal.NotInList, refused("https://gone.test/manifest.json", "https://new.test/manifest.json"))
        assertEquals(ReplaceRefusal.AlreadyInstalled, refused(old, other))
        assertEquals(ReplaceRefusal.AlreadyForEveryone, refused(old, "https://shared.test/manifest.json"))
    }

    @Test
    fun onlyAWebLogoIsLoaded() {
        assertEquals("https://a.test/logo.png", webLogoOf(manifest(logo = " https://a.test/logo.png ")))
        assertNull(webLogoOf(manifest(logo = "data:image/png;base64,AAAA")))
        assertNull(webLogoOf(manifest(logo = "/logo.png")))
        assertNull(webLogoOf(manifest()))
    }

    @Test
    fun theViewsSayWhatEachAddonIsAndWhatCanBeDoneWithIt() {
        val builtIn = AddonEntry(
            id = "1",
            transportUrl = DefaultAddonUrls.first(),
            manifest = manifest(resources = listOf("catalog"), catalogs = listOf(catalog("movie", "Popular")), configurable = true),
            position = 0,
        )
        val configurable = AddonEntry(
            id = "2",
            transportUrl = "https://t.test/key=K/manifest.json",
            manifest = manifest(resources = listOf("stream"), types = listOf("movie"), configurable = true),
            position = 1,
        )
        val shadowed = AddonEntry(
            id = "3",
            transportUrl = "https://shared.test/manifest.json",
            manifest = manifest(resources = listOf("catalog"), catalogs = listOf(catalog("movie", "Top")), configurable = true),
            position = 2,
            providedGlobally = true,
        )
        val global = AddonEntry(
            id = "4",
            manifest = manifest(resources = listOf("catalog"), catalogs = listOf(catalog("movie", "Top")), configurable = true),
            position = 0,
            hideCatalogs = true,
        )
        val addons = AddonsResponse(global = listOf(global), user = listOf(builtIn, configurable, shadowed))
        val views = addonViews(addons)

        assertEquals(listOf("1", "2", "3", "4"), views.map { it.entry.id })
        assertEquals(
            listOf(AddonOwnership.User, AddonOwnership.User, AddonOwnership.User, AddonOwnership.Global),
            views.map { it.ownership },
        )
        assertEquals(listOf("Built in", "Movies", "Not in use: also installed for everyone", "1 catalog"), views.map { it.subLine })
        // Only the viewer's own, in-use, removable add-ons open their settings page.
        assertEquals(listOf(null, "https://t.test/key=K/configure", null, null), views.map { it.configureUrl })
        assertEquals(listOf(true, false, false, false), views.map { it.showingOnHome })
        assertEquals(listOf(true, false, false, true), views.map { it.hasHomeSwitch })
        assertEquals("4 installed · 1 on Home", addonCountsLine(addons, emptySet()))
    }

    @Test
    fun theViewerTurnsAnAddonOffButNotCinemetaOrOpenSubtitles() {
        val shows = AddonEntry(
            id = "shows",
            manifest = manifest(resources = listOf("catalog"), catalogs = listOf(catalog("movie", "Top"))),
            position = 0,
        )
        val cinemeta = AddonEntry(
            id = "meta",
            manifest = manifest(resources = listOf("catalog"), catalogs = listOf(catalog("movie", "Top"))).copy(id = "com.linvo.cinemeta"),
            position = 1,
        )
        val addons = AddonsResponse(global = listOf(shows, cinemeta))
        val views = addonViews(addons, disabledAddons = setOf("shows", "meta")).associateBy { it.entry.id }

        assertTrue(views.getValue("shows").turnedOff)
        assertTrue(views.getValue("shows").canTurnOff)
        assertEquals("Turned off", views.getValue("shows").subLine)
        assertFalse(views.getValue("shows").showingOnHome)
        // Always on: listing it changes nothing, and it has no switch.
        assertFalse(views.getValue("meta").turnedOff)
        assertFalse(views.getValue("meta").canTurnOff)
        assertTrue(views.getValue("meta").showingOnHome)
        assertEquals("2 installed · 1 on Home", addonCountsLine(addons, emptySet(), setOf("shows", "meta")))
    }

    @Test
    fun theViewerTakesAnAddonForEveryoneOffTheirOwnHome() {
        fun global(id: String, hidden: Boolean = false) = AddonEntry(
            id = id,
            manifest = manifest(resources = listOf("catalog"), catalogs = listOf(catalog("movie", "Top"))),
            position = 0,
            hideCatalogs = hidden,
        )
        val own = AddonEntry(
            id = "own",
            transportUrl = "https://own.test/manifest.json",
            manifest = manifest(resources = listOf("catalog"), catalogs = listOf(catalog("movie", "Top"))),
            position = 0,
        )
        val addons = AddonsResponse(global = listOf(global("shown"), global("mine"), global("server", hidden = true)), user = listOf(own))
        // "own" in the list is ignored: the viewer's own are hidden on the entry.
        val views = addonViews(addons, setOf("mine", "own")).associateBy { it.entry.id }

        assertEquals(listOf(true, true, false, false), listOf("own", "shown", "mine", "server").map { views.getValue(it).catalogsOn })
        assertTrue(views.getValue("mine").hiddenByViewer)
        assertFalse(views.getValue("own").hiddenByViewer)
        // The viewer can move every switch but one the server hides for everyone.
        assertEquals(listOf(true, true, true, false), listOf("own", "shown", "mine", "server").map { views.getValue(it).homeSwitchMovable })
        assertEquals("4 installed · 2 on Home", addonCountsLine(addons, setOf("mine")))
    }

    @Test
    fun aPreviewTellsAnUnreachableAddressFromOneThatIsNoAddon() = runTest {
        suspend fun preview(engine: MockEngine) =
            withContext(Dispatchers.Default) { AddonResolver(HttpClient(engine)).preview("https://a.test/manifest.json") }

        val json = """{"id":"a","version":"2.0.0","name":"A","resources":["stream"],"types":["movie"],"catalogs":[]}"""
        val fetched = preview(MockEngine { respond(json, HttpStatusCode.OK, headersOf(HttpHeaders.ContentType, "application/json")) })
        assertIs<ManifestPreview.Fetched>(fetched)
        assertEquals("2.0.0", fetched.manifest.version)

        assertEquals(ManifestPreview.NotAnAddon, preview(MockEngine { respond("<html>", HttpStatusCode.OK) }))
        assertEquals(ManifestPreview.NotAnAddon, preview(MockEngine { respond("{}", HttpStatusCode.OK) }))
        assertEquals(ManifestPreview.NotAnAddon, preview(MockEngine { respond("gone", HttpStatusCode.NotFound) }))
        assertEquals(ManifestPreview.Unreachable, preview(MockEngine { throw IllegalStateException("offline") }))
    }
}
