package com.lastprojects.halo.downloads

import kotlinx.coroutines.flow.first
import kotlinx.coroutines.test.runTest
import kotlin.test.Test
import kotlin.test.assertEquals

class HaloIosDownloadNotificationRoutesTest {
    @Test
    fun aPlayTapMadeBeforeTheAppListensIsKept() = runTest {
        val routes = HaloIosDownloadNotificationRoutes()

        routes.playDownload("6bd28036-693a-44e6-a153-a50a857daceb")

        assertEquals("6bd28036-693a-44e6-a153-a50a857daceb", routes.playDownloadEvents.first())
    }

    @Test
    fun aPlayTapWithoutAJobOpensDownloads() = runTest {
        val routes = HaloIosDownloadNotificationRoutes()

        routes.playDownload(" ")

        assertEquals(Unit, routes.openDownloadsEvents.first())
    }

    @Test
    fun tappingTheNoticeOpensDownloads() = runTest {
        val routes = HaloIosDownloadNotificationRoutes()

        routes.openDownloads()

        assertEquals(Unit, routes.openDownloadsEvents.first())
    }
}
