package com.lastprojects.halo.screens.addons

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import com.lastprojects.halo.addons.AddonSummary
import com.lastprojects.halo.addons.addonLinkFromPaste
import com.lastprojects.halo.addons.isHttpUrl
import com.lastprojects.halo.addons.summarizeAddon
import com.lastprojects.halo.addons.webLogoOf
import com.lastprojects.halo.api.AddonsResponse
import com.lastprojects.halo.api.Manifest
import com.lastprojects.halo.device.AddonResolver
import com.lastprojects.halo.device.ManifestPreview
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Job
import kotlinx.coroutines.launch

/** Where adding an add-on stands: its address being typed, read, or shown. */
internal sealed interface AddonPreviewState {
    data object Idle : AddonPreviewState

    data object Checking : AddonPreviewState

    /** The add-on as read from its manifest, not yet installed. */
    data class Ready(
        val url: String,
        val manifest: Manifest,
        val summary: AddonSummary,
        val logo: String?,
    ) : AddonPreviewState

    data class Failed(val message: String) : AddonPreviewState
}

/**
 * Reads a pasted add-on's manifest on this device before anything is
 * installed, so the viewer sees what it adds first, as on the desktop. The
 * address is never echoed back in a message: it often carries a key. A newer
 * preview, or [reset], calls off an older one, which then never answers.
 * Main thread only, like the composition that owns it.
 */
internal class AddonPreviewer(
    private val resolver: AddonResolver,
    private val scope: CoroutineScope,
) {
    var state by mutableStateOf<AddonPreviewState>(AddonPreviewState.Idle)
        private set

    private var job: Job? = null

    fun preview(pasted: String, installed: AddonsResponse?) {
        reset()
        val link = addonLinkFromPaste(pasted)
        if (!isHttpUrl(link)) {
            state = AddonPreviewState.Failed("Paste the add-on's address (it ends in manifest.json).")
            return
        }
        // Said now, not after the fetch: the list is already here.
        if (installed?.global.orEmpty().any { it.transportUrl == link }) {
            state = AddonPreviewState.Failed("This add-on is already installed for everyone.")
            return
        }
        if (installed?.user.orEmpty().any { it.transportUrl == link }) {
            state = AddonPreviewState.Failed("This add-on is already installed.")
            return
        }
        state = AddonPreviewState.Checking
        job = scope.launch {
            state = when (val answer = resolver.preview(link)) {
                is ManifestPreview.Fetched -> AddonPreviewState.Ready(
                    url = link,
                    manifest = answer.manifest,
                    summary = summarizeAddon(answer.manifest),
                    logo = webLogoOf(answer.manifest),
                )
                ManifestPreview.Unreachable ->
                    AddonPreviewState.Failed("Couldn't reach this add-on. Check the address and your connection.")
                ManifestPreview.NotAnAddon ->
                    AddonPreviewState.Failed("This address doesn't lead to an add-on Halo can use.")
            }
        }
    }

    fun reset() {
        job?.cancel()
        job = null
        state = AddonPreviewState.Idle
    }
}
