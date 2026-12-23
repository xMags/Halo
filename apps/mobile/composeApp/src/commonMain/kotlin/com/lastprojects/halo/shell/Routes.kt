package com.lastprojects.halo.shell

import kotlinx.serialization.Serializable
import com.lastprojects.halo.api.AddonSource
import com.lastprojects.halo.api.MetaCard
import com.lastprojects.halo.api.MetaDetail
import com.lastprojects.halo.api.MetaVideo
import com.lastprojects.halo.api.movieVideoId
import com.lastprojects.halo.api.Stream
import com.lastprojects.halo.browse.episodeTag
import com.lastprojects.halo.downloads.DownloadEntry
import com.lastprojects.halo.downloads.DownloadFiles
import com.lastprojects.halo.downloads.DownloadMedia
import com.lastprojects.halo.downloads.sourceFingerprint
import com.lastprojects.halo.player.decodeRequestHeaders
import com.lastprojects.halo.player.encodeRequestHeaders
import com.lastprojects.halo.screens.player.EpisodeChoice
import com.lastprojects.halo.screens.player.PlaybackContext

/**
 * The shell's destinations, declared as types rather than route strings so that
 * navigating to one is checked by the compiler and resolvable by the IDE. A
 * typo in a string route is a runtime crash; a typo here does not build.
 *
 * Screens that cover the tab bar entirely, including item detail, the stream
 * picker and the player, belong beside these rather than inside a tab, matching how the
 * shipping client pushes them above its tab navigator.
 */
@Serializable
data object HomeRoute

@Serializable
data object LibraryRoute

@Serializable
data object DownloadsRoute

@Serializable
data object SettingsRoute

/** The add-ons page, pushed over Settings. */
@Serializable
data object AddonsRoute

/** One add-on's page, by its server-assigned id; [global] says which list it is in. */
@Serializable
data class AddonRoute(val id: String, val global: Boolean)

/**
 * Search is a destination rather than a tab: it raises a keyboard and owns the
 * whole screen, and it is entered from Home's search field.
 */
@Serializable
data object SearchRoute

/**
 * A person page: who they are and their films and series, from TMDB. The
 * name and photo are what the card that opened it already showed, so the
 * page has a header before the person is fetched.
 */
@Serializable
data class PersonRoute(val tmdbId: Long, val name: String, val photo: String? = null)

/**
 * One title's own screen.
 *
 * Carries the pair that addresses a title rather than the whole record, because
 * the record can be large and the screen has to fetch it anyway, but it carries
 * both halves rather than a joined library id, so nothing has to re-split a
 * string whose meta half may itself contain a colon.
 */
@Serializable
data class DetailRoute(val type: String, val metaId: String)

/**
 * A Home row's "See all": everything the row held, as a grid. The row itself
 * is a snapshot kept by the shell under [key] rather than carried here, since a
 * catalog can run to a hundred titles; after a process death the key finds
 * nothing and the screen says so, as a row that failed to load would.
 */
@Serializable
data class ShelfRoute(val key: String)

/**
 * One video's playable sources.
 *
 * The naming is carried rather than re-derived because only the screen that
 * pushed this one knows whether the video is a film or an episode of something,
 * and asking the cache again would answer nothing after a process death. It
 * travels in parts rather than as one display string because the player's title
 * block sets each part in its own style, and re-splitting a joined title would
 * mean guessing at a separator that a show's own name may contain.
 *
 * [metaId] is carried alongside [videoId] for the same reason [DetailRoute]
 * carries both halves: a film's video id is usually its meta id, an episode's is not,
 * and splitting one out of the other is a guess about a format addons do not
 * promise.
 */
@Serializable
data class StreamsRoute(
    val type: String,
    val metaId: String,
    val videoId: String,
    val showTitle: String,
    /** Null for films, which have no second line anywhere they are named. */
    val episodeTag: String? = null,
    val episodeName: String? = null,
    val episodeThumbnail: String? = null,
    /**
     * The title's own art. Carried rather than looked up because a download
     * started here is shown by the Downloads tab under this poster, and that
     * tab has to render with no network at all.
     */
    val poster: String? = null,
    /** The title's 16:9 backdrop, kept with a download started here for its offline card. */
    val background: String? = null,
) {
    /** One line naming the video, for a header that has room for only one. */
    val displayTitle: String
        get() = if (episodeTag == null) showTitle else "$showTitle · $episodeTag"

    /**
     * The sources page names the episode in its heading and the show above it
     * (`COUNTERPART · S01E03`); a film is its own heading with nothing above.
     */
    val sourcesKicker: String?
        get() = when {
            episodeTag == null -> null
            episodeName.isNullOrBlank() -> showTitle.uppercase()
            else -> "$showTitle · $episodeTag".uppercase()
        }

    val sourcesTitle: String
        get() = when {
            episodeTag == null -> showTitle
            episodeName.isNullOrBlank() -> episodeTag
            else -> episodeName
        }
}

/**
 * Playback of one resolved source.
 *
 * The URL travels in the route the way it does in the shipping client: it is
 * already resolved by the time a source is chosen, and holding it anywhere else
 * would mean a second owner of the thing the player is for.
 *
 * The rest is the context the player needs to be about something rather than
 * about a URL: what is being watched ([type]/[metaId]/[videoId]), what to call
 * it, which addon vouched for the source, and the hints that addon attached to
 * it. It is wide, and deliberately so. The shipping client resolves exactly
 * this much before entering playback, and a serializable route is the module's
 * navigation contract, so what is here is also what survives process death.
 * Re-fetching any of it on the way in would mean a player that cannot name what
 * it is playing until the network answers.
 */
@Serializable
data class PlayerRoute(
    val url: String,
    val type: String,
    val metaId: String,
    val videoId: String,
    val showTitle: String,
    val episodeTag: String? = null,
    val episodeName: String? = null,
    val episodeThumbnail: String? = null,
    /** The title's own art, carried into watch-state reporting. */
    val poster: String? = null,
    /** Which addon offered this source; the next episode is asked of the same one. */
    val addonId: String,
    val bingeGroup: String? = null,
    val filename: String? = null,
    /**
     * Zero when the addon reported no size. A sentinel rather than a null
     * because navigation's type-safe routes have no `NavType` for a nullable
     * primitive; it is converted back to null the moment the route is read, so
     * nothing past this file sees it.
     */
    val videoSize: Long = 0,
    val videoHash: String? = null,
    /**
     * The source's own name and title, verbatim, for badge parsing. Nothing
     * displays them as they are: they routinely carry the debrid provider and
     * the account it belongs to, which is exactly what must not reach the
     * player's top bar.
     */
    val streamName: String? = null,
    val streamTitle: String? = null,
    /**
     * Request headers the addon says the source needs, as one JSON string
     * ([encodeRequestHeaders]): a route carries primitives only.
     */
    val requestHeaders: String? = null,
    /**
     * True when [url] is a file on this device rather than a source to stream.
     *
     * Carried rather than sniffed from the URL: what changes is not how the
     * file opens but what the player may assume, namely that there is no
     * network worth asking. It skips hashing the source and searching addons
     * for subtitles, both of which would be requests made on a train.
     */
    val isDownload: Boolean = false,
    /** A subtitle file stored beside a download, added to the engine directly. */
    val localSubtitlePath: String? = null,
    /** The language the download's subtitle was saved in, when the addon said. */
    val localSubtitleLang: String? = null,
    /** False for a link pasted into Search; see [PlaybackContext.recordsHistory]. */
    val recordsHistory: Boolean = true,
)

/**
 * The player's route, as the screen consumes it.
 *
 * Kept beside [PlayerRoute] so a field added to one is visibly missing from the
 * other. The route is a flat, serializable, primitives-only navigation
 * contract. This is the object the screen and the slices after it pass around.
 */
internal fun PlayerRoute.playbackContext(): PlaybackContext = PlaybackContext(
    url = url,
    type = type,
    metaId = metaId,
    videoId = videoId,
    showTitle = showTitle,
    episodeTag = episodeTag,
    episodeName = episodeName,
    episodeThumbnail = episodeThumbnail,
    poster = poster,
    addonId = addonId,
    bingeGroup = bingeGroup,
    filename = filename,
    videoSize = videoSize.takeIf { it > 0 },
    videoHash = videoHash,
    streamName = streamName,
    streamTitle = streamTitle,
    requestHeaders = decodeRequestHeaders(requestHeaders),
    isDownload = isDownload,
    localSubtitlePath = localSubtitlePath,
    localSubtitleLang = localSubtitleLang,
    recordsHistory = recordsHistory,
)

/**
 * Playback of a link pasted into Search, exactly as given: no title, video id
 * or addon, so nothing about it is kept and no addon is asked about it. It is
 * opened bare, with no headers and no account token.
 */
internal fun linkPlayerRoute(url: String, title: String, filename: String? = null, videoSize: Long? = null): PlayerRoute = PlayerRoute(
    url = url,
    type = "movie",
    metaId = "",
    videoId = "",
    showTitle = title,
    addonId = "",
    filename = filename,
    videoSize = videoSize?.takeIf { it > 0 } ?: 0,
    recordsHistory = false,
)

/**
 * The route into playback, built from the source that was chosen for the video
 * this picker is showing.
 *
 * [url] is passed separately because a stream without one is not playable and
 * the caller has already had to decide what to do about that.
 */
internal fun StreamsRoute.playerRoute(addon: AddonSource, stream: Stream, url: String): PlayerRoute {
    val hints = stream.behaviorHints
    return PlayerRoute(
        url = url,
        type = type,
        metaId = metaId,
        videoId = videoId,
        showTitle = showTitle,
        episodeTag = episodeTag,
        episodeName = episodeName,
        episodeThumbnail = episodeThumbnail,
        poster = poster,
        addonId = addon.id,
        bingeGroup = hints?.bingeGroup,
        filename = hints?.filename,
        videoSize = hints?.videoSize ?: 0,
        videoHash = hints?.videoHash,
        streamName = stream.name,
        streamTitle = stream.title ?: stream.description,
        requestHeaders = encodeRequestHeaders(hints?.proxyHeaders?.request),
    )
}

/**
 * Playback of a finished download, straight off the device.
 *
 * Everything the player needs was resolved when the download was started, which
 * is what makes this route buildable with no network at all.
 */
internal fun DownloadEntry.playerRoute(files: DownloadFiles): PlayerRoute = PlayerRoute(
    url = files.videoPath,
    type = media.type,
    metaId = media.metaId,
    videoId = media.videoId,
    showTitle = media.showTitle,
    episodeTag = media.episodeTag,
    episodeName = media.episodeName,
    episodeThumbnail = media.episodeThumbnail,
    poster = media.poster,
    addonId = media.addonId,
    bingeGroup = media.bingeGroup,
    filename = media.filename,
    videoSize = media.videoSize ?: 0,
    videoHash = media.videoHash,
    streamName = media.streamName,
    streamTitle = media.streamTitle,
    isDownload = true,
    localSubtitlePath = files.subtitlePath,
    localSubtitleLang = subtitle?.lang?.takeIf { files.subtitlePath != null },
)

/**
 * The download this picker would start, from the source that was chosen for the
 * video it is showing.
 *
 * Everything the Downloads tab and the offline player need is resolved here,
 * from what the picker already has, for the same reason [playerRoute] resolves
 * playback context: once the file is on the device there may be no network left
 * to ask anything with.
 */
internal fun StreamsRoute.downloadMedia(addon: AddonSource, stream: Stream, url: String): DownloadMedia {
    val hints = stream.behaviorHints
    return DownloadMedia(
        videoId = videoId,
        type = type,
        metaId = metaId,
        showTitle = showTitle,
        episodeTag = episodeTag,
        episodeName = episodeName,
        episodeThumbnail = episodeThumbnail,
        poster = poster,
        background = background,
        sourceFingerprint = sourceFingerprint(url),
        sourceUrl = url,
        addonId = addon.id,
        bingeGroup = hints?.bingeGroup,
        filename = hints?.filename,
        videoSize = hints?.videoSize,
        videoHash = hints?.videoHash,
        streamName = stream.name,
        streamTitle = stream.title ?: stream.description,
    )
}

/**
 * Destinations pushed over a tab rather than switched to: they slide in from
 * the trailing edge and back out, where a tab switch cuts.
 */
internal val PushedRoutes =
    listOf(
        SearchRoute::class,
        PersonRoute::class,
        DetailRoute::class,
        ShelfRoute::class,
        StreamsRoute::class,
        PlayerRoute::class,
        AddonsRoute::class,
        AddonRoute::class,
    )

/**
 * Pushed destinations that also replace the shell's chrome instead of living
 * under it: the ones whose own controls run to the bottom of the screen (a
 * keyboard, the source list, the player), where the floating tab bar would sit
 * on top of them. A title page and a "See all" grid keep the bar, so the tabs
 * stay one tap away while browsing, and leave room under their last row.
 */
internal val ChromeCoveringRoutes =
    listOf(SearchRoute::class, StreamsRoute::class, PlayerRoute::class)

/**
 * The same player, playing something else. Used when another episode resolved
 * to a source without asking, so nothing about the journey changes except what
 * is playing.
 */
internal fun PlayerRoute.withContext(context: PlaybackContext): PlayerRoute = PlayerRoute(
    url = context.url,
    type = context.type,
    metaId = context.metaId,
    videoId = context.videoId,
    showTitle = context.showTitle,
    episodeTag = context.episodeTag,
    episodeName = context.episodeName,
    episodeThumbnail = context.episodeThumbnail,
    poster = context.poster,
    addonId = context.addonId,
    bingeGroup = context.bingeGroup,
    filename = context.filename,
    videoSize = context.videoSize ?: 0,
    videoHash = context.videoHash,
    streamName = context.streamName,
    streamTitle = context.streamTitle,
    requestHeaders = encodeRequestHeaders(context.requestHeaders),
    isDownload = context.isDownload,
    localSubtitlePath = context.localSubtitlePath,
    localSubtitleLang = context.localSubtitleLang,
    recordsHistory = context.recordsHistory,
)

/** The source picker for another episode of the title already playing. */
internal fun PlayerRoute.episodeSources(choice: EpisodeChoice.NeedsSource): StreamsRoute = StreamsRoute(
    type = type,
    metaId = metaId,
    videoId = choice.videoId,
    showTitle = showTitle,
    episodeTag = choice.episodeTag,
    episodeName = choice.episodeName,
    episodeThumbnail = choice.episodeThumbnail,
    poster = poster,
)

/** The source picker for the video this player route is already showing. */
internal fun PlayerRoute.sourcesRoute(): StreamsRoute = StreamsRoute(
    type = type,
    metaId = metaId,
    videoId = videoId,
    showTitle = showTitle,
    episodeTag = episodeTag,
    episodeName = episodeName,
    episodeThumbnail = episodeThumbnail,
    poster = poster,
)

/**
 * A film's sources. There is one video, and it is the title: its meta id, or the
 * IMDb id a TMDB-listed film names to play as (see [movieVideoId]).
 */
internal fun movieSources(meta: MetaCard) = StreamsRoute(
    type = meta.type,
    metaId = meta.id,
    videoId = meta.movieVideoId,
    showTitle = meta.name,
    poster = meta.poster,
    background = meta.background,
)

/**
 * An episode's sources, named in the parts that are set separately downstream:
 * the show, which episode of it, and what that episode is called.
 *
 * The name is dropped when it is the tag: [episodeTag] falls back to the video's
 * own title for anything unnumbered, and the same string printed twice reads as
 * a rendering fault rather than as a missing episode number.
 */
internal fun episodeSources(meta: MetaDetail, video: MetaVideo): StreamsRoute {
    val tag = episodeTag(video)
    return StreamsRoute(
        type = meta.type,
        metaId = meta.id,
        videoId = video.id,
        showTitle = meta.name,
        episodeTag = tag,
        episodeName = video.displayTitle?.takeIf { it != tag },
        episodeThumbnail = video.thumbnail,
        poster = meta.poster,
        background = meta.background,
    )
}
