package com.lastprojects.halo.ui

import kotlin.test.Test
import kotlin.test.assertEquals

class SystemBarSchemesTest {
    private class RecordingPort : SystemBarsPort {
        val shown = mutableListOf<HaloScheme>()
        override fun showOver(scheme: HaloScheme) {
            shown += scheme
        }
    }

    @Test
    fun theNewestRequestWinsAndRemovingItHandsTheBarsBack() {
        val port = RecordingPort()
        val schemes = SystemBarSchemes(port)
        val app = SystemBarSchemes.Request(HaloScheme.Light)
        val player = SystemBarSchemes.Request(HaloScheme.Dark)

        schemes.add(app)
        schemes.add(player)
        schemes.remove(player)

        assertEquals(listOf(HaloScheme.Light, HaloScheme.Dark, HaloScheme.Light), port.shown)
    }

    @Test
    fun aChangeUnderATopRequestWaitsUntilItIsUncovered() {
        val port = RecordingPort()
        val schemes = SystemBarSchemes(port)
        val app = SystemBarSchemes.Request(HaloScheme.Light)
        val player = SystemBarSchemes.Request(HaloScheme.Dark)
        schemes.add(app)
        schemes.add(player)

        // The device turns dark mode on while the player is open, then off.
        schemes.update(app, HaloScheme.Dark)
        schemes.update(app, HaloScheme.Light)
        assertEquals(listOf(HaloScheme.Light, HaloScheme.Dark), port.shown)

        schemes.update(app, HaloScheme.Dark)
        schemes.remove(player)
        assertEquals(listOf(HaloScheme.Light, HaloScheme.Dark), port.shown)
    }

    @Test
    fun theSameSchemeIsNotAppliedTwiceAndStrayCallsDoNothing() {
        val port = RecordingPort()
        val schemes = SystemBarSchemes(port)
        val app = SystemBarSchemes.Request(HaloScheme.Dark)
        val sheet = SystemBarSchemes.Request(HaloScheme.Dark)
        val never = SystemBarSchemes.Request(HaloScheme.Light)

        schemes.add(app)
        schemes.add(app)
        schemes.add(sheet)
        schemes.remove(never)
        schemes.update(never, HaloScheme.Dark)
        schemes.remove(sheet)

        assertEquals(listOf(HaloScheme.Dark), port.shown)
    }
}
