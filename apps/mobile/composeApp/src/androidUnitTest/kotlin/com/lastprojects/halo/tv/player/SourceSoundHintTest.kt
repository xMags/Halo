package com.lastprojects.halo.tv.player

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNull

class SourceSoundHintTest {
    @Test
    fun dolbyDigitalPlusNamesReadAsEac3() {
        assertEquals(PassthroughFormat.Eac3, sourceSoundHint("What.If.S03E05.2160p.DSNP.WEB-DL.DDP5.1.Atmos.DV.HEVC"))
        assertEquals(PassthroughFormat.Eac3, sourceSoundHint("Movie 2024 1080p WEB DD+ 5.1 H.264"))
        assertEquals(PassthroughFormat.Eac3, sourceSoundHint("Show.S01E01.1080p.AMZN.WEB-DL.EAC3.2.0"))
        assertEquals(PassthroughFormat.Eac3, sourceSoundHint(null, "4K · Atmos · 7.1 GB", null))
    }

    @Test
    fun dolbyDigitalNamesReadAsAc3() {
        assertEquals(PassthroughFormat.Ac3, sourceSoundHint("Film.1999.1080p.BluRay.DD5.1.x264"))
        assertEquals(PassthroughFormat.Ac3, sourceSoundHint("Film 1999 720p AC3 x264"))
        assertEquals(PassthroughFormat.Ac3, sourceSoundHint("Film.1999.DD.2.0.x264"))
    }

    @Test
    fun soundsOnlyMpvPlaysHereGiveNoHint() {
        // Atmos on a disc rides on TrueHD.
        assertNull(sourceSoundHint("Film.2160p.BluRay.REMUX.TrueHD.7.1.Atmos.HEVC"))
        assertNull(sourceSoundHint("Film.1080p.BluRay.DTS-HD.MA.5.1.x264"))
        // A file with both often starts on the track the second engine cannot play.
        assertNull(sourceSoundHint("Film.1080p.BluRay.DTS.5.1.AC3.x264"))
    }

    @Test
    fun namesWithoutDolbySoundGiveNoHint() {
        assertNull(sourceSoundHint("Film.1080p.WEB.AAC.2.0.x264"))
        assertNull(sourceSoundHint("H.264 · 3.3 GB · AcmeLibrary"))
        assertNull(sourceSoundHint(null, null))
        assertNull(sourceSoundHint(""))
        // Letters that merely contain the names.
        assertNull(sourceSoundHint("Daddy.Day.Care.2003.1080p"))
        assertNull(sourceSoundHint("The.Atmosphere.2020.720p"))
    }
}
