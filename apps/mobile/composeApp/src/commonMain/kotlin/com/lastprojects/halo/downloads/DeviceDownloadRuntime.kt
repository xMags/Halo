package com.lastprojects.halo.downloads

import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.launch
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import com.lastprojects.halo.auth.EpochClock
import okio.FileSystem
import okio.Path
import okio.Path.Companion.toPath

/** What asking for a download did. */
internal sealed interface DownloadStartResult {
    data class Started(val entry: DownloadEntry) : DownloadStartResult
    data class AlreadyExists(val entry: DownloadEntry) : DownloadStartResult
    data object Unavailable : DownloadStartResult
    data class NotEnoughSpace(val requiredBytes: Long, val freeBytes: Long) : DownloadStartResult
    data class Failed(val message: String) : DownloadStartResult
}

/** The files a finished download consists of, as absolute paths. */
internal data class DownloadFiles(val videoPath: String, val subtitlePath: String?)

/** The volume holding downloads. Both figures are measured, never guessed. */
internal data class StorageSpace(val freeBytes: Long, val totalBytes: Long)

private data class SubtitleBinding(val token: Any, val source: DownloadSubtitleSource)

/**
 * Application-scoped owner of the index and the one-at-a-time queue.
 *
 * The operating system owns byte transfer. This runtime owns only durable
 * product state and is the sole writer of the v2 index. Exact job matching is
 * the concurrency boundary: cancellation, replacement and sign-out can all
 * race a platform callback, but a stale job can never update a newer entry.
 */
internal class DeviceDownloadRuntime(
    private val index: DownloadIndex,
    private val storage: DownloadStoragePort,
    private val port: BackgroundDownloadPort,
    private val vault: DownloadRequestVault,
    private val clock: EpochClock,
    private val scope: CoroutineScope,
    private val fileSystem: FileSystem = downloadFileSystem(),
    private val jobIdFactory: () -> String = ::newDownloadJobId,
    /** Fetches the pictures kept beside finished videos; null keeps none (tests). */
    private val pictureFetcher: DownloadPictureFetcher? = null,
) {
    private val directory: Path? = storage.directory()?.toPath()
    private val mutex = Mutex()
    private val rate = TransferRate()
    private val pendingRequests = mutableMapOf<String, ProtectedDownloadRequest>()
    private val subtitleBinding = MutableStateFlow<SubtitleBinding?>(null)
    private val ready = CompletableDeferred<Unit>()
    private var indexWritable = true
    private var platformReady = true

    /**
     * No index was stored, yet the downloads folder holds files: the index
     * may only have been unreadable at launch. Nothing is swept and the empty
     * list is not written over it until someone starts a download, which
     * first checks that the index has not turned up since.
     */
    private var indexUnverified = false

    /**
     * File names to delete, kept in the index (see [DownloadIndexSnapshot]):
     * a removal names its files here in the same write that drops its row,
     * and each name leaves once its file is gone, so nothing a removal meant
     * to delete is left behind for good when the app dies midway. Only the
     * index ever names a file for deletion; the sweep removes transfer
     * leftovers alone.
     */
    private var pendingDeletions: Set<String> = emptySet()

    /**
     * Pending names, by job, whose removal is still waiting for its transfer
     * to stop. Another removal's delete pass leaves them alone, so nothing is
     * deleted under a transfer still writing it; the job's own removal clears
     * its entry when it reaches its delete. Never persisted: at launch no
     * transfer of this process is running.
     */
    private val stopping = mutableMapOf<String, Set<String>>()

    private val _entries: MutableStateFlow<List<DownloadEntry>>
    val entries: StateFlow<List<DownloadEntry>>

    val isAvailable: Boolean get() = directory != null

    init {
        val snapshot = index.read(
            directory = directory,
            resumeMigratedPartialFiles = port.resumesMigratedPartialFiles,
        )
        _entries = MutableStateFlow(snapshot.entries)
        entries = _entries.asStateFlow()
        indexWritable = snapshot.complete
        indexUnverified = snapshot.absent && directoryHoldsFiles()
        pendingDeletions = snapshot.pendingDeletions.toSet()
        scope.launch { initialize(sweep = snapshot.complete && !indexUnverified) }
    }

    fun entryFor(videoId: String): DownloadEntry? =
        _entries.value.firstOrNull { it.videoId == videoId }

    fun playbackFiles(entry: DownloadEntry): DownloadFiles? {
        val root = directory ?: return null
        if (entry.status != DownloadStatus.Done) return null
        return DownloadFiles(
            videoPath = (root / entry.fileName).toString(),
            subtitlePath = entry.subtitle?.let { (root / it.fileName).toString() },
        )
    }

    /** A saved picture of [entry]'s, as a file path, or null when it has none saved. */
    fun picturePath(entry: DownloadEntry, picture: DownloadPicture): String? {
        val root = directory ?: return null
        if (picture !in entry.pictures) return null
        return (root / entry.pictureFileName(picture)).toString()
    }

    fun storageSpace(): StorageSpace? {
        val free = storage.freeBytes()?.takeIf { it >= 0 } ?: return null
        val total = storage.totalBytes()?.takeIf { it > 0 } ?: return null
        return StorageSpace(freeBytes = free.coerceAtMost(total), totalBytes = total)
    }

    /**
     * Supplies signed-in subtitle lookup without transferring runtime ownership
     * back to the session graph. Closing an older graph cannot detach a newer
     * graph's source because the registration identity must still match.
     */
    fun bindSubtitleSource(source: DownloadSubtitleSource): () -> Unit {
        val binding = SubtitleBinding(Any(), source)
        subtitleBinding.value = binding
        return {
            subtitleBinding.compareAndSet(binding, null)
        }
    }

    suspend fun start(media: DownloadMedia): DownloadStartResult {
        ready.await()
        return begin(media = media, replaceExisting = false)
    }

    /** Called only after the picker has confirmed destructive replacement. */
    suspend fun replace(media: DownloadMedia): DownloadStartResult {
        ready.await()
        return begin(media = media, replaceExisting = true)
    }

    private suspend fun begin(
        media: DownloadMedia,
        replaceExisting: Boolean,
    ): DownloadStartResult {
        val root = directory ?: return DownloadStartResult.Unavailable
        if (!indexWritable) {
            return DownloadStartResult.Failed("The download index could not be read safely.")
        }
        if (!verifyIndex()) {
            return DownloadStartResult.Failed("Halo could not read its downloads when it started. Close and reopen Halo to see them.")
        }
        if (!platformReady) {
            return DownloadStartResult.Failed("Background downloads are temporarily unavailable.")
        }
        if (media.sourceUrl.isBlank()) {
            return DownloadStartResult.Failed("Choose the source again before downloading.")
        }
        val fingerprint = sourceFingerprint(media.sourceUrl)
        val normalizedMedia = media.copy(sourceFingerprint = fingerprint)

        val existing = mutex.withLock { current(media.videoId) }
        if (existing != null) {
            val sameSource = existing.media.sourceFingerprint == fingerprint
            val retryableFailure = existing.status == DownloadStatus.Failed &&
                existing.failure?.requiresNewSource != true
            if (!replaceExisting && sameSource && retryableFailure) {
                resume(existing.videoId)
                val resumed = entryFor(existing.videoId)
                    ?: return DownloadStartResult.Failed("Download state changed. Try again.")
                return DownloadStartResult.Started(resumed)
            }
            if (!replaceExisting && !(sameSource && retryableFailure)) {
                return DownloadStartResult.AlreadyExists(existing)
            }
        }
        spaceShortfall(normalizedMedia)?.let { return it }

        val jobId = jobIdFactory()
        val reusableFileName = existing
            ?.takeIf { it.media.sourceFingerprint == fingerprint }
            ?.fileName
        val reusePartial = reusableFileName != null
        val fileName = reusableFileName
            ?: DownloadPaths.videoFileName("${media.videoId}-${fingerprint.take(12)}", media.sourceUrl)
        val request = ProtectedDownloadRequest(
            jobId = jobId,
            sourceUrl = media.transferUrl.ifEmpty { media.sourceUrl },
            partFilePath = (root / "$fileName.part").toString(),
            targetFilePath = (root / fileName).toString(),
            resumeValidator = null,
            title = downloadNotificationTitle(media),
        )
        if (!vault.write(request)) {
            return DownloadStartResult.Failed("The protected download request could not be saved.")
        }

        val now = clock.nowMs()
        val created = mutex.withLock {
            val latest = current(media.videoId)
            if (latest != existing) {
                vault.delete(jobId)
                return@withLock null
            }
            // The same file name keeps its pictures: they are of the same video.
            val ownPictures = DownloadPicture.entries.map { "$fileName.${it.suffix}" }.toSet()
            val retained = latest
                ?.ownedFileNames()
                .orEmpty()
                .filterNot { it == fileName || it == "$fileName.part" || it.startsWith("$fileName.part.") || it in ownPictures }
                .distinct()
            val next = DownloadEntry(
                media = normalizedMedia,
                fileName = fileName,
                subtitle = latest?.subtitle?.takeIf { reusePartial },
                status = DownloadStatus.Queued,
                jobId = jobId,
                totalBytes = latest?.takeIf { reusePartial }?.totalBytes ?: 0,
                downloadedBytes = latest?.takeIf { reusePartial }?.downloadedBytes ?: 0,
                failure = null,
                retainedFileNames = retained,
                createdAt = latest?.createdAt ?: now,
                updatedAt = now,
                pictures = latest?.pictures?.takeIf { reusePartial }.orEmpty(),
            )
            pendingRequests[jobId] = request
            putLocked(next)
            next to latest?.jobId
        } ?: return entryFor(media.videoId)
            ?.let { DownloadStartResult.AlreadyExists(it) }
            ?: DownloadStartResult.Failed("Download state changed. Try again.")
        val (entry, oldJobId) = created

        if (oldJobId != null && oldJobId != jobId) {
            port.cancel(oldJobId)
            vault.delete(oldJobId)
        }
        scope.launch { attachSubtitle(jobId, normalizedMedia) }
        pumpNext()
        return DownloadStartResult.Started(entry)
    }

    private fun spaceShortfall(media: DownloadMedia): DownloadStartResult.NotEnoughSpace? {
        val required = media.videoSize?.takeIf { it > 0 } ?: return null
        val free = storage.freeBytes()?.takeIf { it >= 0 } ?: return null
        if (free >= required + SpaceReserveBytes) return null
        return DownloadStartResult.NotEnoughSpace(requiredBytes = required, freeBytes = free)
    }

    private suspend fun attachSubtitle(jobId: String, media: DownloadMedia) {
        val source = subtitleBinding.value?.source ?: return
        // A replacement asks for the same subtitle as the download it
        // replaces, and the cache hands back that download's file. Finishing
        // deletes the old download's files, so one deleted between the fetch
        // and taking it here is fetched again.
        repeat(SubtitleAttachAttempts) {
            val found = try {
                source.fetch(media)
            } catch (cancellation: CancellationException) {
                throw cancellation
            } catch (_: Throwable) {
                return
            } ?: return
            mutex.withLock {
                val entry = current(media.videoId) ?: return
                if (entry.jobId != jobId || entry.subtitle != null) return
                val root = directory ?: return
                if (fileSystem.exists(root / found.fileName)) {
                    putLocked(
                        entry.copy(
                            subtitle = found,
                            // Now this download's own file, not the old one's to delete.
                            retainedFileNames = entry.retainedFileNames - found.fileName,
                            updatedAt = clock.nowMs(),
                        ),
                    )
                    return
                }
            }
        }
    }

    suspend fun pause(videoId: String) {
        ready.await()
        val jobId = mutex.withLock {
            val entry = current(videoId) ?: return
            if (!entry.status.isActive) return
            rate.clear()
            putLocked(
                entry.copy(
                    status = DownloadStatus.Paused,
                    updatedAt = clock.nowMs(),
                    bytesPerSecond = 0,
                    connections = null,
                ),
            )
            entry.jobId.takeIf { entry.status == DownloadStatus.Downloading }
        }
        if (jobId != null) port.pause(jobId)
        pumpNext()
    }

    suspend fun pauseJob(jobId: String) {
        val videoId = mutex.withLock { currentJob(jobId)?.videoId } ?: return
        pause(videoId)
    }

    /** Sign-out is a durable user pause, including entries not yet submitted. */
    suspend fun pauseAllForSignOut() {
        ready.await()
        val activeJobs = mutex.withLock {
            val jobs = _entries.value
                .filter { it.status == DownloadStatus.Downloading }
                .mapNotNull { it.jobId }
            val now = clock.nowMs()
            val next = _entries.value.map { entry ->
                if (!entry.status.isActive) entry else entry.copy(
                    status = DownloadStatus.Paused,
                    updatedAt = now,
                    bytesPerSecond = 0,
                    connections = null,
                )
            }
            if (next != _entries.value) publishLocked(next)
            rate.clear()
            jobs
        }
        activeJobs.forEach { port.pause(it) }
    }

    suspend fun resume(videoId: String) {
        ready.await()
        if (!indexWritable || !platformReady) return
        mutex.withLock {
            val entry = current(videoId) ?: return
            if (entry.status == DownloadStatus.Done || entry.status.isActive) return
            if (entry.failure?.requiresNewSource == true || entry.jobId == null) return
            putLocked(
                entry.copy(
                    status = DownloadStatus.Queued,
                    failure = null,
                    updatedAt = clock.nowMs(),
                ),
            )
        }
        pumpNext()
    }

    suspend fun remove(videoId: String) {
        ready.await()
        if (!indexWritable) return
        val removed = mutex.withLock {
            val entry = current(videoId) ?: return
            removeLocked(entry)
        }
        finishRemoval(removed)
    }

    /**
     * The notification's Cancel. A tap that lands after the transfer finished
     * is ignored: it was meant for a download in progress, not to delete a
     * finished video. Decided and done under one lock, and "finished" includes
     * a transfer whose completion event is still queued: the worker's last
     * step moves the part file to the final name, so the final file present
     * with no part file beside it is a finished one. A re-download over an
     * earlier copy of the same name has its part file and can be cancelled;
     * only in the moment before its transfer opens that part file is a tap
     * ignored.
     */
    suspend fun cancelJob(jobId: String) {
        ready.await()
        if (!indexWritable) return
        val removed = mutex.withLock {
            val entry = currentJob(jobId) ?: return
            if (entry.status == DownloadStatus.Done) return
            val root = directory
            if (root != null && fileSystem.exists(root / entry.fileName) && !fileSystem.exists(root / entry.partFileName)) {
                return
            }
            removeLocked(entry)
        }
        finishRemoval(removed)
    }

    private fun removeLocked(entry: DownloadEntry): DownloadEntry {
        pendingDeletions = pendingDeletions + entry.ownedFileNames()
        entry.jobId?.let { stopping[it] = entry.ownedFileNames().toSet() }
        publishLocked(_entries.value.filterNot { it.videoId == entry.videoId })
        pendingRequests.remove(entry.jobId)
        return entry
    }

    private suspend fun finishRemoval(removed: DownloadEntry) {
        // The transfer stops first, so nothing writes the files being deleted.
        removed.jobId?.let {
            port.cancel(it)
            vault.delete(it)
        }
        mutex.withLock {
            removed.jobId?.let { stopping.remove(it) }
            deletePendingLocked()
        }
        pumpNext()
    }

    private suspend fun initialize(sweep: Boolean) {
        try {
            initializeUnsafe(sweep)
        } finally {
            ready.complete(Unit)
        }
    }

    private suspend fun initializeUnsafe(sweep: Boolean) {
        val jobs = try {
            port.reconcile()
        } catch (_: Throwable) {
            platformReady = false
            return
        }
        val jobsById = jobs.associateBy { it.jobId }
        val completedJobs = mutableListOf<String>()
        val jobsToPause = mutableListOf<String>()

        mutex.withLock {
            jobs.forEach { job ->
                val entry = currentJob(job.jobId) ?: return@forEach
                // A transfer that finished is finished, whatever the row says: a
                // pause that landed as the last bytes arrived must not leave a
                // complete file stuck behind a Paused row.
                if (entry.status == DownloadStatus.Paused && job.state != BackgroundDownloadJobState.Succeeded) {
                    if (job.state == BackgroundDownloadJobState.Running ||
                        job.state == BackgroundDownloadJobState.Enqueued
                    ) {
                        jobsToPause += job.jobId
                    }
                    return@forEach
                }
                when (job.state) {
                    BackgroundDownloadJobState.Enqueued,
                    BackgroundDownloadJobState.Running,
                    -> applyProgressLocked(
                        entry,
                        job.downloadedBytes,
                        job.totalBytes,
                        markDownloading = true,
                    )
                    BackgroundDownloadJobState.Paused ->
                        putLocked(entry.copy(status = DownloadStatus.Paused, bytesPerSecond = 0, connections = null))
                    BackgroundDownloadJobState.Succeeded -> {
                        pendingDeletions = pendingDeletions + entry.retainedNotInUse()
                        completeLocked(entry, job.downloadedBytes, job.totalBytes)
                        completedJobs += job.jobId
                    }
                    BackgroundDownloadJobState.Failed -> failLocked(
                        entry,
                        job.failure ?: DownloadFailure(DownloadFailureCode.Unknown),
                    )
                    BackgroundDownloadJobState.Cancelled -> {
                        if (entry.status.isActive) {
                            putLocked(entry.copy(status = DownloadStatus.Queued, bytesPerSecond = 0, connections = null))
                        }
                    }
                }
            }

            // An active index row without an OS job is the crash window between
            // persisting the row and enqueueing it. Put it back through the
            // ordinary queue instead of converting it to a user pause.
            _entries.value.filter { it.status == DownloadStatus.Downloading }.forEach { entry ->
                val state = entry.jobId?.let(jobsById::get)?.state
                if (state != BackgroundDownloadJobState.Running &&
                    state != BackgroundDownloadJobState.Enqueued
                ) {
                    putLocked(entry.copy(status = DownloadStatus.Queued, bytesPerSecond = 0, connections = null))
                }
            }
            settleLocked(sweep)
            // Also what an earlier run named for deletion and did not finish.
            deletePendingLocked()
        }

        completedJobs.forEach(vault::delete)
        jobsToPause.forEach { port.pause(it) }
        // Finished here or earlier: a picture that could not be had then (no
        // network, say) is asked for again now.
        _entries.value
            .filter { it.status == DownloadStatus.Done && it.pictures.size < DownloadPicture.entries.size }
            .forEach { entry -> scope.launch { savePictures(entry.videoId, entry.fileName) } }

        scope.launch {
            port.events.collect { event -> handle(event) }
        }
        if (indexWritable) pumpNext()
    }

    private suspend fun handle(event: BackgroundDownloadEvent) {
        var completedJob: String? = null
        mutex.withLock {
            val entry = currentJob(event.jobId) ?: return
            when (event) {
                is BackgroundDownloadEvent.Progress -> {
                    if (!entry.status.isActive) return
                    applyProgressLocked(
                        entry,
                        event.downloadedBytes,
                        event.totalBytes,
                        markDownloading = true,
                        connections = event.connections,
                    )
                }
                is BackgroundDownloadEvent.Completed -> {
                    // The row's own job finished, so its file is complete even
                    // when a pause or a failure was recorded as it did.
                    if (entry.status == DownloadStatus.Done) return
                    // Named in the same write that completes the row; deleted
                    // under the lock, so a subtitle being attached sees its file
                    // either kept (it is in use) or gone (and fetches it again).
                    pendingDeletions = pendingDeletions + entry.retainedNotInUse()
                    completeLocked(
                        entry,
                        event.downloadedBytes,
                        event.totalBytes,
                    )
                    deletePendingLocked()
                    pendingRequests.remove(event.jobId)
                    completedJob = event.jobId
                }
                is BackgroundDownloadEvent.Paused -> {
                    if (!entry.status.isActive) return
                    putLocked(
                        entry.copy(
                            status = DownloadStatus.Paused,
                            downloadedBytes = event.downloadedBytes.coerceAtLeast(0),
                            totalBytes = event.totalBytes.coerceAtLeast(0),
                            updatedAt = clock.nowMs(),
                            bytesPerSecond = 0,
                            connections = null,
                        ),
                    )
                }
                is BackgroundDownloadEvent.Failed -> {
                    if (!entry.status.isActive) return
                    failLocked(entry, event.failure)
                }
            }
        }
        completedJob?.let { jobId ->
            vault.delete(jobId)
            currentJob(jobId)?.let { done -> scope.launch { savePictures(done.videoId, done.fileName) } }
        }
        pumpNext()
    }

    /**
     * Saves the pictures [videoId]'s finished file does not have yet. Each is
     * fetched outside the lock and written under it, and only while the entry
     * is still that finished file: a removal or a replacement in the meantime
     * means the bytes are dropped, never written beside nothing.
     */
    private suspend fun savePictures(videoId: String, fileName: String) {
        val fetcher = pictureFetcher ?: return
        for (picture in DownloadPicture.entries) {
            val before = mutex.withLock { current(videoId) } ?: return
            if (before.fileName != fileName || before.status != DownloadStatus.Done) return
            if (picture in before.pictures) continue
            val url = downloadPictureSource(before.media, picture) ?: continue
            val bytes = fetcher.fetch(url) ?: continue
            if (bytes.size > MaxPictureBytes || !looksLikePicture(bytes)) continue
            mutex.withLock {
                val entry = current(videoId) ?: return
                if (entry.fileName != fileName || entry.status != DownloadStatus.Done) return
                val root = directory ?: return
                val target = root / entry.pictureFileName(picture)
                val temporary = root / "${entry.pictureFileName(picture)}.tmp"
                val written = try {
                    fileSystem.write(temporary) { write(bytes) }
                    fileSystem.atomicMove(temporary, target)
                    true
                } catch (_: okio.IOException) {
                    deleteFile(temporary)
                    false
                }
                if (written) putLocked(entry.copy(pictures = entry.pictures + picture))
            }
        }
    }

    /** Starts the oldest queued entry when no OS-owned transfer is active. */
    private suspend fun pumpNext() {
        if (!platformReady) return
        val submission = mutex.withLock {
            if (_entries.value.any { it.status == DownloadStatus.Downloading }) return
            val next = _entries.value
                .filter { it.status == DownloadStatus.Queued }
                .minWithOrNull(compareBy<DownloadEntry> { it.createdAt }.thenBy { it.videoId })
                ?: return
            val jobId = next.jobId ?: run {
                failLocked(next, DownloadFailure(DownloadFailureCode.ProtectedRequestCorrupt))
                return@withLock null
            }
            putLocked(next.copy(status = DownloadStatus.Downloading, updatedAt = clock.nowMs()))
            jobId to pendingRequests.remove(jobId)
        } ?: return

        val (jobId, request) = submission
        try {
            if (request != null) port.enqueue(request) else port.resume(jobId)
        } catch (_: Throwable) {
            mutex.withLock {
                val current = currentJob(jobId) ?: return@withLock
                if (current.status == DownloadStatus.Downloading) {
                    failLocked(current, DownloadFailure(DownloadFailureCode.Unknown))
                }
            }
            pumpNext()
        }
    }

    private fun applyProgressLocked(
        entry: DownloadEntry,
        downloadedBytes: Long,
        totalBytes: Long,
        markDownloading: Boolean,
        connections: Int? = null,
    ) {
        val now = clock.nowMs()
        putLocked(
            entry.copy(
                status = if (markDownloading) DownloadStatus.Downloading else entry.status,
                downloadedBytes = downloadedBytes.coerceAtLeast(0),
                totalBytes = totalBytes.coerceAtLeast(0),
                updatedAt = now,
                bytesPerSecond = rate.sample(entry.jobId ?: entry.videoId, downloadedBytes, now),
                connections = connections,
            ),
        )
    }

    private fun completeLocked(
        entry: DownloadEntry,
        downloadedBytes: Long,
        totalBytes: Long,
    ) {
        rate.clear()
        val written = downloadedBytes.coerceAtLeast(0)
        putLocked(
            entry.copy(
                status = DownloadStatus.Done,
                downloadedBytes = written,
                totalBytes = totalBytes.takeIf { it > 0 } ?: written,
                failure = null,
                retainedFileNames = emptyList(),
                updatedAt = clock.nowMs(),
                completedAt = clock.nowMs(),
                bytesPerSecond = 0,
                connections = null,
            ),
        )
    }

    private fun failLocked(entry: DownloadEntry, failure: DownloadFailure) {
        rate.clear()
        putLocked(
            entry.copy(
                status = DownloadStatus.Failed,
                failure = failure,
                updatedAt = clock.nowMs(),
                bytesPerSecond = 0,
                connections = null,
            ),
        )
    }

    private fun settleLocked(sweep: Boolean) {
        val root = directory ?: return
        fileSystem.createDirectories(root)
        var next = _entries.value.map { entry ->
            if (entry.status == DownloadStatus.Done) return@map entry
            val part = root / entry.partFileName
            val size = fileSystem.metadataOrNull(part)?.size ?: return@map entry
            // A part written by several connections has holes, so its record,
            // not its length, says how much of it is real.
            val written = SegmentSidecar.read(fileSystem, part)?.doneBytes ?: size
            entry.copy(downloadedBytes = written)
        }
        next = next.map { entry ->
            if (entry.status != DownloadStatus.Done || fileSystem.exists(root / entry.fileName)) return@map entry
            entry.copy(
                status = DownloadStatus.Failed,
                failure = DownloadFailure(DownloadFailureCode.MissingFile),
                downloadedBytes = 0,
                updatedAt = clock.nowMs(),
            )
        }
        publishLocked(next)
        if (sweep) DownloadPaths.sweepOrphans(fileSystem, root, next)
    }

    private fun current(videoId: String): DownloadEntry? =
        _entries.value.firstOrNull { it.videoId == videoId }

    private fun currentJob(jobId: String): DownloadEntry? =
        _entries.value.firstOrNull { it.jobId == jobId }

    private fun putLocked(entry: DownloadEntry) {
        val existing = _entries.value.indexOfFirst { it.videoId == entry.videoId }
        val next = if (existing < 0) {
            _entries.value + entry
        } else {
            _entries.value.toMutableList().apply { set(existing, entry) }
        }
        publishLocked(next)
    }

    private fun publishLocked(entries: List<DownloadEntry>) {
        _entries.value = entries
        if (indexWritable && !indexUnverified) index.write(entries, pendingDeletions.toList())
    }

    private fun directoryHoldsFiles(): Boolean {
        val root = directory ?: return false
        return try {
            fileSystem.exists(root) && fileSystem.list(root).isNotEmpty()
        } catch (_: okio.IOException) {
            // Unknown counts as holding files: the safe side is not to sweep.
            true
        }
    }

    /**
     * True once the index may be written. With an unverified one, it is read
     * again: still absent, the files beside it belong to no index and the
     * list starts from here; there now, launch read too early, and writing
     * this empty list would lose it.
     */
    private suspend fun verifyIndex(): Boolean = mutex.withLock {
        if (!indexUnverified) return@withLock true
        if (index.isStored()) return@withLock false
        indexUnverified = false
        true
    }

    private fun DownloadEntry.ownedFileNames(): List<String> =
        buildList {
            add(fileName)
            add(partFileName)
            addAll(partRecordFileNames)
            subtitle?.let { add(it.fileName) }
            addAll(pictureFileNames)
            // A picture's half-written copy, should the app die mid-write.
            pictureFileNames.forEach { add("$it.tmp") }
            addAll(retainedFileNames)
        }

    /**
     * The replaced download's files this one may delete once it finishes:
     * never one it uses itself, since a replacement's subtitle can be the very
     * file the replaced download had.
     */
    private fun DownloadEntry.retainedNotInUse(): List<String> {
        val inUse = setOfNotNull(fileName, partFileName, subtitle?.fileName) + pictureFileNames
        return retainedFileNames.filterNot(inUse::contains)
    }

    /**
     * Deletes the files named for deletion and drops each name once its file
     * is gone. A name a live download uses now (a re-download reusing a file
     * name, say) is dropped without deleting anything. One that will not
     * delete stays named, and the next launch tries again.
     */
    private fun deletePendingLocked() {
        if (pendingDeletions.isEmpty()) return
        val root = directory ?: return
        val inUse = _entries.value.flatMapTo(HashSet()) { it.ownedFileNames() }
        val stillStopping = stopping.values.flatMapTo(HashSet()) { it }
        val remaining = pendingDeletions.filterTo(HashSet()) { name ->
            when {
                name in stillStopping -> true
                name in inUse -> false
                else -> !deleteFile(root / name)
            }
        }
        if (remaining == pendingDeletions) return
        pendingDeletions = remaining
        publishLocked(_entries.value)
    }

    /** True once the file is gone. State never waits on a delete that will not go through. */
    private fun deleteFile(path: Path): Boolean = try {
        fileSystem.delete(path, mustExist = false)
        true
    } catch (_: okio.IOException) {
        false
    }

    private companion object {
        const val SpaceReserveBytes = 256L * 1024 * 1024

        /** Fetches of a download's subtitle, the second only when the first's file was deleted meanwhile. */
        const val SubtitleAttachAttempts = 2
    }
}

/** Blocking file access, on whichever dispatcher the caller provides. */
internal expect fun downloadFileSystem(): FileSystem
