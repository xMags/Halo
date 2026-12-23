package com.lastprojects.halo.ui

import android.graphics.Bitmap
import android.graphics.BitmapFactory
import java.util.Base64

/**
 * Opens a few tiny WebP pictures one at a time, so the system's decoder is
 * fully set up before artwork loads on several threads.
 *
 * On Android 9 (Fire OS 7) the decoder fills its function tables the first
 * time each is needed, but marks a table ready just before filling it. A
 * second thread decoding in that gap calls an empty entry, which kills the
 * process. Once every table is filled, the gap is gone until the process ends.
 *
 * Call it before anything else can decode a picture. It runs on the calling
 * thread on purpose: later work must not start until it is done.
 */
internal fun warmUpWebpDecoder() {
    for (picture in WebpWarmUpPictures) {
        for (sampleSize in WebpWarmUpSampleSizes) {
            decodeWarmUpPicture(picture, sampleSize)?.recycle()
        }
    }
}

/** Null when the system cannot decode [picture], which then warms up nothing. */
internal fun decodeWarmUpPicture(picture: String, sampleSize: Int): Bitmap? {
    val bytes = Base64.getDecoder().decode(picture)
    val options = BitmapFactory.Options().apply { inSampleSize = sampleSize }
    return BitmapFactory.decodeByteArray(bytes, 0, bytes.size, options)
}

/** Full size and half size: scaling while decoding uses tables of its own. */
internal val WebpWarmUpSampleSizes = listOf(1, 2)

/** One 16 x 16 picture of each WebP kind, as each kind uses tables of its own. */
internal val WebpWarmUpPictures = listOf(
    // Lossy.
    "UklGRkIAAABXRUJQVlA4IDYAAACQAQCdASoQABAABUB8JbACdACyOKwA/uQhrEB1UUGSLVv/" +
        "gsMq2zavN5BXOXqEK/Vzu3gAAAA=",
    // Lossy with transparency.
    "UklGRqgAAABXRUJQVlA4WAoAAAAQAAAADwAADwAAQUxQSE8AAAARb0AWDEKwqyDyV0wiInI0" +
        "3gCFtPVkBP0oTGFDmMIUppBCCikUQgoppPMcIvpfhq6ec98vFmOdV+A6nMApnME5XMAl" +
        "3ICbcAtuwx24C/cAAFZQOCAyAAAA0AEAnQEqEAAQAAVAfCWwAnR/ABeS7xwA/ulBHZud" +
        "v0Of0TeDrWuU2N72oVvR+NUAAAA=",
    // Lossless.
    "UklGRj4AAABXRUJQVlA4TDIAAAAvD8ADEP8nJCD8X+uFqA7EAAoEUpzAHq8Dbgp1+zC5jOh/" +
        "gEjbZhI2/4IPTyNiAmj1Lg==",
)
