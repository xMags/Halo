package com.lastprojects.halo.browse

import io.ktor.http.HttpMethod
import io.ktor.http.HttpStatusCode
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.test.runTest
import com.lastprojects.halo.addons.ReplaceRefusal
import com.lastprojects.halo.api.HaloJson
import com.lastprojects.halo.cache.QueryCache
import io.ktor.http.content.TextContent
import kotlinx.serialization.builtins.ListSerializer
import kotlinx.serialization.builtins.serializer
import com.lastprojects.halo.api.ManifestCatalog
import com.lastprojects.halo.sync.FakeClock
import com.lastprojects.halo.sync.FakeStore
import com.lastprojects.halo.sync.SettingsRepository
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNull
import kotlin.test.assertTrue

class AddonsRepositoryTest {

    @Test
    fun resolvesGlobalAddonsBeforeTheUsersOwn() = runTest {
        val api = browseApi { addonsJson(global = listOf(addon("cinemeta")), user = listOf(addon("acmecloud"))) }
        val repository = AddonsRepository(api.client, QueryCache(backgroundScope, FakeClock()))

        val effective = repository.observeEffective().first { it.value != null }.value

        assertEquals(listOf("cinemeta", "acmecloud"), effective?.map { it.id })
    }

    @Test
    fun leavesOutPersonalCopiesOfAGlobalAddon() = runTest {
        // Both copies listed would put each of the addon's catalogs on Home twice.
        val api = browseApi {
            addonsJson(
                global = listOf(addon("cinemeta-global")),
                user = listOf(addon("cinemeta-own").copy(providedGlobally = true), addon("acmecloud")),
            )
        }
        val repository = AddonsRepository(api.client, QueryCache(backgroundScope, FakeClock()))

        val effective = repository.observeEffective().first { it.value != null }.value

        assertEquals(listOf("cinemeta-global", "acmecloud"), effective?.map { it.id })
    }

    @Test
    fun homeIsToldOfTheCopiesItLeavesOut() = runTest {
        val api = browseApi {
            addonsJson(user = listOf(addon("cinemeta").copy(providedGlobally = true), addon("bundle")))
        }
        val repository = AddonsRepository(api.client, QueryCache(backgroundScope, FakeClock()))

        val home = repository.observeForHome().first { it.value != null }.value

        assertEquals(listOf("bundle"), home?.inUse?.map { it.id })
        assertEquals(listOf("cinemeta"), home?.provided?.map { it.id })
    }

    @Test
    fun leavesOutTheCatalogsOfAddonsForEveryoneTheViewerTurnedOff() = runTest {
        val top = listOf(ManifestCatalog(type = "movie", id = "top"))
        val api = browseApi { request ->
            if (request.url.encodedPath == "/settings") {
                """{"value":{"hiddenGlobalCatalogs":["cinemeta"]},"updatedAt":1}"""
            } else {
                addonsJson(global = listOf(addon("cinemeta", catalogs = top), addon("tmdb", catalogs = top)), user = listOf(addon("acmecloud", catalogs = top)))
            }
        }
        val clock = FakeClock()
        val cache = QueryCache(backgroundScope, clock)
        val repository = AddonsRepository(api.client, cache, SettingsRepository(api.client, cache, FakeStore(), clock))

        // Never the unfiltered list first: it waits for the settings.
        val first = repository.observeEffective().first { it.value != null }.value
        assertEquals(listOf(0, 1, 1), first?.map { it.manifest.catalogs.size })
        assertEquals(listOf(0, 1, 1), repository.effective().map { it.manifest.catalogs.size })
    }

    @Test
    fun readsTheAddonListOnceForCallersThatCannotWait() = runTest {
        // Search resolves the list inside its own fetch, so a cold cache must
        // not turn every query into a second round trip.
        val api = browseApi { addonsJson(user = listOf(addon("cinemeta"))) }
        val repository = AddonsRepository(api.client, QueryCache(backgroundScope, FakeClock()))

        repository.effective()
        val second = repository.effective()

        assertEquals(listOf("cinemeta"), second.map { it.id })
        assertEquals(1, api.reads("/addons").size)
    }

    @Test
    fun reusesWhatTheBrowsingScreensAlreadyFetched() = runTest {
        val api = browseApi { addonsJson(user = listOf(addon("cinemeta"))) }
        val cache = QueryCache(backgroundScope, FakeClock())
        val repository = AddonsRepository(api.client, cache)

        repository.observeEffective().first { it.value != null }
        repository.effective()

        assertEquals(1, api.reads("/addons").size)
    }

    @Test
    fun installingAnAddonSendsTheWholeListAndRefetchesWhatTheServerMadeOfIt() = runTest {
        // The server fetches and stores manifests itself, so the only way to
        // learn what a new addon can do is to read the list back.
        var generation = 0
        val api = BrowseApi { request ->
            when (request.method) {
                HttpMethod.Put -> HttpStatusCode.OK to "[]"
                else -> {
                    generation += 1
                    HttpStatusCode.OK to addonsJson(user = List(generation) { addon("addon$it") })
                }
            }
        }
        val repository = AddonsRepository(api.client, QueryCache(backgroundScope, FakeClock()))

        repository.observeEffective().first { it.value?.isNotEmpty() == true }
        repository.setUserAddons(listOf("https://a.test/manifest.json", "https://b.test/manifest.json"))
        val refetched = repository.observeEffective().first { it.value?.size == 2 }.value

        assertEquals(
            listOf("""["https://a.test/manifest.json","https://b.test/manifest.json"]"""),
            api.writtenBodies(),
        )
        assertEquals(listOf("addon0", "addon1"), refetched?.map { it.id })
    }

    @Test
    fun anEditAppliesToTheListTheServerHasNotTheCachedOne() = runTest {
        // The phone's cache predates an addon another device added.
        var server = listOf(addon("a").copy(transportUrl = "https://a.test/manifest.json"))
        val api = BrowseApi { request ->
            when (request.method) {
                HttpMethod.Put -> HttpStatusCode.OK to "[]"
                else -> HttpStatusCode.OK to addonsJson(user = server)
            }
        }
        val repository = AddonsRepository(api.client, QueryCache(backgroundScope, FakeClock()))
        repository.observe().first { it.value != null }
        server = server + addon("other").copy(transportUrl = "https://other.test/manifest.json")

        repository.editUserAddons { it + "https://new.test/manifest.json" }

        assertEquals(
            listOf("""["https://a.test/manifest.json","https://other.test/manifest.json","https://new.test/manifest.json"]"""),
            api.writtenBodies(),
        )
    }

    @Test
    fun hidingCatalogsRefetchesBecauseTheServerStripsTheManifest() = runTest {
        // A hidden addon comes back with its catalogs already removed, so the
        // cached copy is wrong the moment the toggle is written.
        var hidden = false
        val api = BrowseApi { request ->
            when (request.method) {
                HttpMethod.Patch -> {
                    hidden = true
                    HttpStatusCode.OK to "{}"
                }
                else -> HttpStatusCode.OK to addonsJson(
                    user = listOf(
                        addon(
                            "cinemeta",
                            catalogs = if (hidden) emptyList() else listOf(catalog("movie", "top", "Popular")),
                        ),
                    ),
                )
            }
        }
        val repository = AddonsRepository(api.client, QueryCache(backgroundScope, FakeClock()))

        repository.observeEffective().first { it.value != null }
        repository.setHideCatalogs("cinemeta", hidden = true)
        val refetched = repository.observeEffective().first { it.value?.single()?.manifest?.catalogs?.isEmpty() == true }

        assertTrue(refetched.value?.single()?.manifest?.catalogs.orEmpty().isEmpty())
    }

    @Test
    fun aNewAddressTakesTheOldOnesPlaceAndKeepsItsCatalogsOffHome() = runTest {
        val old = "https://t.test/key=OLD/manifest.json"
        val new = "https://t.test/key=NEW/manifest.json"
        val first = "https://first.test/manifest.json"
        var saved = listOf(first, old)
        val api = BrowseApi { request ->
            when (request.method) {
                HttpMethod.Put -> {
                    saved = HaloJson.decodeFromString(ListSerializer(String.serializer()), (request.body as TextContent).text)
                    HttpStatusCode.OK to "[]"
                }
                HttpMethod.Patch -> HttpStatusCode.OK to "{}"
                else -> HttpStatusCode.OK to addonsJson(
                    user = saved.mapIndexed { index, url ->
                        // A new address is a new row, with a new id.
                        addon(if (url == new) "row-new" else "row-$index", position = index)
                            .copy(transportUrl = url, hideCatalogs = url == old)
                    },
                )
            }
        }
        val repository = AddonsRepository(api.client, QueryCache(backgroundScope, FakeClock()))

        val refusal = repository.replaceUserAddon(old, " stremio://t.test/key=NEW/manifest.json ", builtIn = emptyList())

        assertNull(refusal)
        assertEquals(listOf(first, new), saved)
        val patch = api.requests.single { it.method == HttpMethod.Patch }
        assertEquals("/addons/row-new", patch.url.encodedPath)
        assertEquals("""{"hideCatalogs":true}""", (patch.body as TextContent).text)
    }

    @Test
    fun aRefusedAddressSavesNothing() = runTest {
        val api = BrowseApi { request ->
            when (request.method) {
                HttpMethod.Get -> HttpStatusCode.OK to addonsJson(
                    global = listOf(addon("shared").copy(transportUrl = "https://shared.test/manifest.json")),
                    user = listOf(addon("own").copy(transportUrl = "https://own.test/manifest.json")),
                )
                else -> HttpStatusCode.OK to "[]"
            }
        }
        val repository = AddonsRepository(api.client, QueryCache(backgroundScope, FakeClock()))

        assertEquals(
            ReplaceRefusal.AlreadyForEveryone,
            repository.replaceUserAddon("https://own.test/manifest.json", "https://shared.test/manifest.json", emptyList()),
        )
        assertEquals(
            ReplaceRefusal.BuiltIn,
            repository.replaceUserAddon("https://own.test/manifest.json", "https://new.test/manifest.json", listOf("https://own.test/manifest.json")),
        )
        assertTrue(api.requests.none { it.method != HttpMethod.Get })
    }
}
