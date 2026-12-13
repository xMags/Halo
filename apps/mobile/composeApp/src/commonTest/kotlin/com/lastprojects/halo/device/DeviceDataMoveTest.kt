package com.lastprojects.halo.device

import com.lastprojects.halo.api.LibraryItem
import com.lastprojects.halo.api.UserSettings
import com.lastprojects.halo.api.WatchState
import com.lastprojects.halo.auth.InMemorySecureStorage
import com.lastprojects.halo.auth.SecureStorage
import com.lastprojects.halo.auth.SecureStorageUnavailableException
import com.lastprojects.halo.sync.FakeStore
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith
import kotlin.test.assertFalse
import kotlin.test.assertNull
import kotlin.test.assertTrue

/**
 * The account side is a second [DeviceBackend]: it keeps the server's rules
 * (newest wins, a list installed all or nothing, a 400 for a manifest that
 * does not load), which is everything the move relies on.
 */
class DeviceDataMoveTest {

    @Test
    fun recordsMergeWithTheAccountsNewestWinning() = realTimeTest {
        val phone = Fixture().backend
        val account = Fixture().backend
        phone.putLibrary(listOf(item("movie:tt1", 20, "Phone"), item("movie:tt2", 5, "Only on phone")))
        account.putLibrary(listOf(item("movie:tt1", 30, "Account")))
        phone.putWatchStates(listOf(watch("tt1", 40, 55.0)))
        account.putWatchStates(listOf(watch("tt1", 10, 5.0)))

        moveRecordsIntoAccount(phone, account)

        assertEquals(
            mapOf("movie:tt1" to "Account", "movie:tt2" to "Only on phone"),
            account.getLibrary().associate { it.id to it.name },
        )
        assertEquals(55.0, account.getWatchStates().single().positionSec)
    }

    @Test
    fun aRemovalMadeOnThePhoneOutlastsTheAccountsOlderCopy() = realTimeTest {
        val phone = Fixture().backend
        val account = Fixture().backend
        account.putWatchStates(listOf(watch("tt1", 10, 30.0)))
        phone.putWatchStates(listOf(watch("tt1", 20, 40.0)))
        phone.putWatchStates(listOf(watch("tt1", 25, 40.0).copy(removedAt = 25)))

        moveRecordsIntoAccount(phone, account)

        assertTrue(account.getWatchStates().isEmpty())
    }

    @Test
    fun settingsMoveOnlyIntoAnAccountThatHasNone() = realTimeTest {
        val phone = Fixture().backend
        phone.putSettings(UserSettings.Empty.withPreferredSubtitleLang("eng"), 10)

        val fresh = Fixture().backend
        moveRecordsIntoAccount(phone, fresh)
        assertEquals("eng", fresh.getSettings().value.preferredSubtitleLang)

        val tuned = Fixture().backend
        tuned.putSettings(UserSettings.Empty.withPreferredSubtitleLang("fre"), 5)
        moveRecordsIntoAccount(phone, tuned)
        assertEquals("fre", tuned.getSettings().value.preferredSubtitleLang)
    }

    @Test
    fun addedAddonsJoinTheAccountOneAtATimeAndADeadOneIsReportedNotFatal() = realTimeTest {
        val dead = "https://dead.test/manifest.json"
        val phone = Fixture(
            mapOf(
                DefaultAddonUrls[0] to manifestJson(manifest("cinemeta")),
                dead to manifestJson(manifest("Dead addon")),
            ),
        ).backend
        val installed = phone.putAddons(listOf(DefaultAddonUrls[0], "https://stream-a.test/manifest.json", dead))
        phone.patchAddon(installed[1].id, hideCatalogs = true)
        // The account's copy of the dead addon no longer loads.
        val account = Fixture(mapOf(DefaultAddonUrls[0] to manifestJson(manifest("cinemeta")))).backend
        account.putAddons(listOf(DefaultAddonUrls[0], "https://stream-b.test/manifest.json"))

        val notMoved = moveRecordsIntoAccount(phone, account)

        assertEquals(listOf(AddonMove(dead, "Dead addon", hideCatalogs = false)), notMoved)
        val own = account.getAddons().user
        assertEquals(
            listOf(DefaultAddonUrls[0], "https://stream-b.test/manifest.json", "https://stream-a.test/manifest.json"),
            own.map { it.transportUrl },
        )
        assertTrue(own.last().hideCatalogs)
        assertFalse(own.first().hideCatalogs)
    }

    @Test
    fun anAddonTheAccountRefusedStaysOnThePhoneWithTheProfile() = realTimeTest {
        val dead = "https://dead.test/manifest.json"
        val phone = Fixture(mapOf(dead to manifestJson(manifest("Dead addon")))).backend
        phone.putAddons(listOf("https://stream-a.test/manifest.json", dead))
        phone.putLibrary(listOf(item("movie:tt1", 20, "Phone")))
        val profile = RecordingProfile()

        clearMovedDeviceData(phone, profile, listOf(AddonMove(dead, "Dead addon", hideCatalogs = false)))

        assertEquals(listOf(dead), phone.getAddons().user.map { it.transportUrl })
        assertEquals(listOf("clearMovedRecords"), profile.calls)
    }

    @Test
    fun aMoveWithNothingLeftBehindClearsTheProfile() = realTimeTest {
        val profile = RecordingProfile()
        clearMovedDeviceData(Fixture().backend, profile, emptyList())
        assertEquals(listOf("clear"), profile.calls)
    }

    @Test
    fun anAddonListThatIsStoredButUnreadableIsNotReadAsEmpty() {
        val secure = object : SecureStorage {
            override fun read(key: String): String? = null
            override fun readStrict(key: String): String? = throw SecureStorageUnavailableException("locked")
            override fun write(key: String, value: String) = error("must not write over it")
            override fun delete(key: String) = error("must not delete it")
        }
        val store = PlatformDeviceStore(secure, FakeStore())

        assertFailsWith<SecureStorageUnavailableException> { store.read(DeviceCollection.Addons) }
    }

    @Test
    fun clearingMovedRecordsKeepsTheAddonsAndTheProfile() {
        val secure = InMemorySecureStorage()
        val plain = FakeStore()
        val store = PlatformDeviceStore(secure, plain)
        store.createProfile()
        store.write(DeviceCollection.Addons, "addons")
        store.write(DeviceCollection.Library, "library")
        store.write(DeviceCollection.Settings, "settings")

        store.clearMovedRecords()

        assertTrue(store.hasProfile())
        assertEquals("addons", store.read(DeviceCollection.Addons))
        assertNull(store.read(DeviceCollection.Library))
        assertNull(store.read(DeviceCollection.Settings))
    }

    @Test
    fun theStoreKeepsAddonsSecretAndClearsEverythingWithTheProfileLast() {
        val secure = InMemorySecureStorage()
        val plain = FakeStore()
        val store = PlatformDeviceStore(secure, plain)
        assertFalse(store.hasProfile())

        store.createProfile()
        store.write(DeviceCollection.Addons, "addons")
        store.write(DeviceCollection.Library, "library")

        assertTrue(store.hasProfile())
        assertEquals("addons", store.read(DeviceCollection.Addons))
        assertTrue(plain.values.values.none { it == "addons" })

        store.clear()
        assertFalse(store.hasProfile())
        assertNull(store.read(DeviceCollection.Addons))
        assertNull(store.read(DeviceCollection.Library))
        assertTrue(plain.values.isEmpty())
    }

    private fun item(id: String, updatedAt: Long, name: String) =
        LibraryItem(id = id, type = "movie", name = name, addedAt = 1, updatedAt = updatedAt)

    private fun watch(videoId: String, updatedAt: Long, positionSec: Double) = WatchState(
        videoId = videoId,
        itemId = "movie:$videoId",
        positionSec = positionSec,
        durationSec = 100.0,
        watched = false,
        updatedAt = updatedAt,
    )

    private class RecordingProfile : DeviceProfileStore {
        val calls = mutableListOf<String>()

        override fun hasProfile(): Boolean = true

        override fun createProfile() = Unit

        override fun clear() {
            calls += "clear"
        }

        override fun clearMovedRecords() {
            calls += "clearMovedRecords"
        }
    }
}
