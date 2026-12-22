package com.lastprojects.halo.browse

import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.combine
import kotlinx.coroutines.flow.map
import com.lastprojects.halo.api.AddonEntry
import com.lastprojects.halo.api.AddonsResponse
import com.lastprojects.halo.api.HaloBackend
import com.lastprojects.halo.api.UserSettings
import com.lastprojects.halo.cache.HaloKey
import com.lastprojects.halo.cache.QueryCache
import com.lastprojects.halo.cache.QueryState
import com.lastprojects.halo.addons.ReplaceRefusal
import com.lastprojects.halo.addons.Replaced
import com.lastprojects.halo.addons.replaceAddon
import com.lastprojects.halo.sync.SettingsRepository

/**
 * The installed addons: the server's list for everyone and the caller's own.
 * Only the caller's own is ever written; the list for everyone is managed on
 * the server, never from an app.
 *
 * Writes declare an entire list of transport URLs rather than adding or
 * removing one entry, because that is the server's contract — it diffs the list
 * against what it holds, fetches manifests only for URLs it has not seen, and
 * leaves existing entries' opaque ids alone. Callers build the new list from
 * the current one.
 */
class AddonsRepository(
    private val client: HaloBackend,
    private val cache: QueryCache,
    /**
     * Where the viewer's own choices about add-ons live (the add-ons they
     * turned off, and those for everyone they took off Home, in
     * [com.lastprojects.halo.api.UserSettings]); null applies none, which only
     * tests that never meet them rely on.
     */
    private val settings: SettingsRepository? = null,
) {
    /** The raw split, which only the settings screen needs; everything else browses. */
    fun observe(): Flow<QueryState<AddonsResponse>> =
        cache.query(HaloKey.Addons, HaloKey.Addons.staleMs) { client.getAddons() }

    /**
     * Resolution order: global addons first, then the caller's own, without the
     * add-ons the viewer turned off and without the catalogs of any add-on for
     * everyone they took off Home.
     *
     * It waits for the settings saying which are off rather than showing them
     * and then taking them away; settings that cannot be read at all turn none
     * off.
     */
    fun observeEffective(): Flow<QueryState<List<AddonEntry>>> = observeChosen { response, choices ->
        response.effective(choices.hiddenGlobalCatalogs, choices.disabledAddons)
    }

    /** [observeEffective] with the copies it leaves out beside it, which only Home's featured titles read. */
    fun observeForHome(): Flow<QueryState<HomeAddons>> = observeChosen { response, choices ->
        HomeAddons(
            inUse = response.effective(choices.hiddenGlobalCatalogs, choices.disabledAddons),
            provided = response.user.filter { it.providedGlobally },
        )
    }

    private fun <T> observeChosen(choose: (AddonsResponse, UserSettings) -> T): Flow<QueryState<T>> {
        val settings = settings ?: return observe().map { state ->
            QueryState(state.value?.let { choose(it, UserSettings.Empty) }, state.isFetching, state.error)
        }
        return combine(observe(), settings.observe()) { addons, preferences ->
            val response = addons.value
            val choices = when {
                preferences.value != null -> preferences.value
                preferences.error != null || (response != null && response.global.isEmpty() && response.user.isEmpty()) -> UserSettings.Empty
                else -> null
            }
            when {
                response == null -> QueryState(null, addons.isFetching, addons.error)
                choices == null -> QueryState(null, isFetching = true, error = null)
                else -> QueryState(choose(response, choices), addons.isFetching, addons.error)
            }
        }
    }

    /**
     * The effective list without a loading state, fetching once when nothing is
     * cached yet. Search needs the addon list *inside* a fetch rather than as
     * screen state — it renders results, not the addons that produced them.
     *
     * Two searches racing on a cold cache can each fetch. That is a duplicate
     * request, not a correctness problem, and in practice Home has populated
     * this long before anyone opens search.
     */
    suspend fun effective(): List<AddonEntry> {
        val response = cache.peek<AddonsResponse>(HaloKey.Addons) ?: client.getAddons().also { cache.set(HaloKey.Addons, it) }
        val choices = settings?.current() ?: return response.effective
        return response.effective(choices.hiddenGlobalCatalogs, choices.disabledAddons)
    }

    /** Declares the caller's own addons, array order being priority. */
    suspend fun setUserAddons(transportUrls: List<String>) {
        client.putAddons(transportUrls)
        cache.invalidate(HaloKey.Addons)
    }

    /**
     * Applies [edit] to the caller's own list as the server has it now. A
     * save replaces the whole list, so one built from the cached copy would
     * delete an addon another device added since it was read.
     */
    suspend fun editUserAddons(edit: (List<String>) -> List<String>) {
        val entries = client.getAddons().user
        val current = entries.mapNotNull { it.transportUrl }
        // An entry without its URL would be dropped by the save: refuse instead.
        check(current.size == entries.size) { "Your addon list could not be read in full." }
        val next = edit(current)
        if (next != current) client.putAddons(next)
        cache.invalidate(HaloKey.Addons)
    }

    /**
     * Puts [pasted] in place of [oldUrl] in the viewer's own list, keeping its
     * position: what a configured add-on's new link does. Built from both lists
     * as the server has them now. The new copy is a new entry, so its catalogs
     * stay off Home when the old one's were. Null when saved or unchanged,
     * else why it was refused.
     */
    internal suspend fun replaceUserAddon(oldUrl: String, pasted: String, builtIn: List<String>): ReplaceRefusal? {
        val addons = client.getAddons()
        val entries = addons.user
        val current = entries.mapNotNull { it.transportUrl }
        check(current.size == entries.size) { "Your addon list could not be read in full." }
        val global = addons.global.mapNotNull { it.transportUrl }
        val next = when (val answer = replaceAddon(current, global, builtIn, oldUrl, pasted)) {
            is Replaced.Refused -> return answer.reason
            is Replaced.List -> answer.urls
        }
        if (next == current) return null
        val hidden = entries.first { it.transportUrl == oldUrl }.hideCatalogs
        client.putAddons(next)
        if (hidden) {
            val link = next[current.indexOf(oldUrl)]
            client.getAddons().user
                .firstOrNull { it.transportUrl == link && !it.providedGlobally }
                ?.let { client.patchAddon(it.id, true) }
        }
        cache.invalidate(HaloKey.Addons)
        return null
    }

    suspend fun setHideCatalogs(addonId: String, hidden: Boolean) {
        client.patchAddon(addonId, hidden)
        cache.invalidate(HaloKey.Addons)
    }

    /*
     * Every write invalidates instead of reconciling an echo, unlike the synced
     * collections. Two reasons, both structural: the list endpoints answer with
     * the caller's own entries only, which cannot replace a cached value holding
     * both lists, and the visibility patches answer with nothing at all. A
     * refetch is also the only way to learn what a newly installed addon can do
     * — its manifest is fetched server-side, so the client has never seen it.
     */
}
