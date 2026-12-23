package com.lastprojects.halo

import androidx.test.ext.junit.runners.AndroidJUnit4
import com.lastprojects.halo.ui.WebpWarmUpPictures
import com.lastprojects.halo.ui.WebpWarmUpSampleSizes
import com.lastprojects.halo.ui.decodeWarmUpPicture
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Test
import org.junit.runner.RunWith

private const val PictureSizePx = 16

/** A picture that stopped decoding would leave the warm-up silently useless. */
@RunWith(AndroidJUnit4::class)
class WebpWarmUpInstrumentedTest {
    @Test
    fun everyPictureDecodesAtEverySize() {
        for ((index, picture) in WebpWarmUpPictures.withIndex()) {
            for (sampleSize in WebpWarmUpSampleSizes) {
                val bitmap = decodeWarmUpPicture(picture, sampleSize)

                assertNotNull("picture $index at 1/$sampleSize", bitmap)
                assertEquals(PictureSizePx / sampleSize, bitmap?.width)
                assertEquals(PictureSizePx / sampleSize, bitmap?.height)
            }
        }
    }
}
