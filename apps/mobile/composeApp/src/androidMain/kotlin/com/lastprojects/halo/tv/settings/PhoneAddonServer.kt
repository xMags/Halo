package com.lastprojects.halo.tv.settings

import java.io.InputStream
import java.net.Inet4Address
import java.net.Inet6Address
import java.net.InetAddress
import java.net.InetSocketAddress
import java.net.NetworkInterface
import java.net.ServerSocket
import java.net.Socket
import java.net.URLDecoder
import java.security.MessageDigest
import java.security.SecureRandom
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.awaitCancellation
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import kotlinx.coroutines.sync.Semaphore
import kotlinx.coroutines.withContext

/*
 * The TV's page for adding an add-on from a phone. While Add-ons is open the
 * TV answers plain HTTP on the home network; its QR code carries the address
 * with a one-time token in the path, and nothing without that token gets
 * more than a 404. It is a deliberately small server: one page, one form,
 * requests capped in size and time, a few at once, and callers outside the
 * home network turned away. The page itself runs no script.
 */

/** Ports tried first, so the address stays the same from one visit to the next; any free port after that. */
private val PreferredPorts = 8123..8127

private const val MaxConnections = 4
private const val SocketTimeoutMs = 10_000
private const val MaxHeadBytes = 8 * 1024
private const val MaxBodyBytes = 4 * 1024

/** Adds tried per minute, across every phone: a mistyped address is a few tries, not hundreds. */
private const val MaxAddsPerMinute = 10

/** A new token, 128 random bits in URL-safe text. A fresh one each time the page opens. */
internal fun newPhoneAddonToken(): String {
    val bytes = ByteArray(16).also { SecureRandom().nextBytes(it) }
    return java.util.Base64.getUrlEncoder().withoutPadding().encodeToString(bytes)
}

/**
 * This TV's address on the home network: an IPv4 private address on an
 * interface that is up, Wi-Fi or Ethernet first. Null when it has none, as
 * on a TV that is not connected.
 */
internal fun homeNetworkAddress(): String? {
    val interfaces = runCatching { NetworkInterface.getNetworkInterfaces()?.toList() }.getOrNull().orEmpty()
    return interfaces
        .filter { runCatching { it.isUp && !it.isLoopback && !it.isVirtual }.getOrDefault(false) }
        .sortedBy { if (it.name.startsWith("wlan") || it.name.startsWith("eth")) 0 else 1 }
        .flatMap { it.inetAddresses.toList() }
        .firstOrNull { it is Inet4Address && it.isSiteLocalAddress }
        ?.hostAddress
}

/** True for a caller on the home network (or this TV itself), the only ones served. */
internal fun isHomeNetworkCaller(address: InetAddress): Boolean {
    if (address.isLoopbackAddress || address.isSiteLocalAddress || address.isLinkLocalAddress) return true
    // IPv6 unique local addresses, fc00::/7, which Java does not count as site-local.
    return address is Inet6Address && (address.address[0].toInt() and 0xFE) == 0xFC
}

/** A request's first line and the headers the page needs. */
internal data class PhoneRequest(val method: String, val path: String, val contentLength: Int, val contentType: String?)

/** Reads a request's head (everything before the blank line); null when it is not one this server takes. */
internal fun parsePhoneRequest(head: String): PhoneRequest? {
    val lines = head.split("\r\n")
    val parts = lines.firstOrNull()?.split(' ') ?: return null
    if (parts.size != 3 || !parts[2].startsWith("HTTP/1.")) return null
    var length = 0
    var type: String? = null
    for (line in lines.drop(1)) {
        val colon = line.indexOf(':')
        if (colon <= 0) continue
        val value = line.substring(colon + 1).trim()
        when (line.substring(0, colon).trim().lowercase()) {
            "content-length" -> length = value.toIntOrNull()?.takeIf { it >= 0 } ?: return null
            "content-type" -> type = value
            // A body this server would have to unchunk is not one it takes.
            "transfer-encoding" -> return null
        }
    }
    return PhoneRequest(parts[0], parts[1], length, type)
}

/** The value of [name] in a form body (`a=1&url=...`), decoded; null when it is missing or malformed. */
internal fun formValue(body: String, name: String): String? =
    body.split('&').firstNotNullOfOrNull { pair ->
        val eq = pair.indexOf('=')
        if (eq < 0 || pair.substring(0, eq) != name) return@firstNotNullOfOrNull null
        runCatching { URLDecoder.decode(pair.substring(eq + 1), "UTF-8") }.getOrNull()
    }

/** True when [path] is exactly `/token`, compared in constant time so the token cannot be guessed by timing. */
internal fun isTokenPath(path: String, token: String): Boolean =
    MessageDigest.isEqual(path.toByteArray(Charsets.UTF_8), "/$token".toByteArray(Charsets.UTF_8))

/**
 * Serves the page until cancelled, then closes the socket. [onListening] gets
 * the port once it is open; [onAdd] is called on the main thread with the
 * address a phone sent and returns null once the add-on is saved, or why it
 * was not, which the phone is shown. Throws if no port could be opened.
 */
internal suspend fun servePhoneAddonPage(
    token: String,
    onListening: (port: Int) -> Unit,
    onAdd: suspend (url: String) -> String?,
): Unit = coroutineScope {
    val server = withContext(Dispatchers.IO) { openServerSocket() }
    onListening(server.localPort)
    // accept() does not answer to cancellation; closing the socket ends it.
    launch {
        try {
            awaitCancellation()
        } finally {
            runCatching { server.close() }
        }
    }
    val slots = Semaphore(MaxConnections)
    val adds = AddLimiter()
    launch(Dispatchers.IO) {
        while (isActive) {
            val socket = try {
                server.accept()
            } catch (_: Exception) {
                break
            }
            if (!slots.tryAcquire()) {
                runCatching { socket.close() }
                continue
            }
            launch {
                try {
                    socket.use { handle(it, token, adds, onAdd) }
                } catch (cancellation: CancellationException) {
                    throw cancellation
                } catch (_: Exception) {
                    // A phone that went away mid-request; nothing to tell anyone.
                } finally {
                    slots.release()
                }
            }
        }
    }
}

private fun openServerSocket(): ServerSocket {
    for (port in PreferredPorts) {
        val socket = ServerSocket()
        try {
            socket.reuseAddress = true
            socket.bind(InetSocketAddress(port), MaxConnections * 2)
            return socket
        } catch (_: Exception) {
            runCatching { socket.close() }
        }
    }
    return ServerSocket().apply { bind(InetSocketAddress(0), MaxConnections * 2) }
}

private suspend fun handle(socket: Socket, token: String, adds: AddLimiter, onAdd: suspend (String) -> String?) {
    if (!isHomeNetworkCaller(socket.inetAddress)) return
    socket.soTimeout = SocketTimeoutMs
    val input = socket.getInputStream()
    val head = readHead(input) ?: return respond(socket, 400, PhoneAddonPage.message("That request wasn't understood."))
    val request = parsePhoneRequest(head) ?: return respond(socket, 400, PhoneAddonPage.message("That request wasn't understood."))
    if (!isTokenPath(request.path, token)) {
        return respond(socket, 404, PhoneAddonPage.message("This link has expired. Scan the code on your TV again."))
    }
    when (request.method) {
        "GET" -> respond(socket, 200, PhoneAddonPage.form())
        "POST" -> {
            if (request.contentLength > MaxBodyBytes) return respond(socket, 413, PhoneAddonPage.form(error = "That address is too long."))
            if (request.contentType?.startsWith("application/x-www-form-urlencoded") != true) {
                return respond(socket, 415, PhoneAddonPage.form(error = "That request wasn't understood."))
            }
            val body = readBody(input, request.contentLength) ?: return
            val url = formValue(body, "url")?.trim().orEmpty()
            if (url.isEmpty()) return respond(socket, 200, PhoneAddonPage.form(error = "Paste the add-on's address first."))
            if (!adds.tryTake()) {
                return respond(socket, 429, PhoneAddonPage.form(url, error = "Too many tries. Wait a minute, then try again."))
            }
            val refusal = withContext(Dispatchers.Main) { onAdd(url) }
            if (refusal == null) {
                respond(socket, 200, PhoneAddonPage.form(done = "Added. It's on your TV now."))
            } else {
                respond(socket, 200, PhoneAddonPage.form(url, error = refusal))
            }
        }
        else -> respond(socket, 405, PhoneAddonPage.message("That request wasn't understood."))
    }
}

/** The request's head as text, or null when it is too long or the phone stopped sending. */
private fun readHead(input: InputStream): String? {
    val bytes = java.io.ByteArrayOutputStream()
    var matched = 0
    val end = byteArrayOf('\r'.code.toByte(), '\n'.code.toByte(), '\r'.code.toByte(), '\n'.code.toByte())
    while (bytes.size() < MaxHeadBytes) {
        val next = input.read()
        if (next < 0) return null
        bytes.write(next)
        matched = if (next.toByte() == end[matched]) matched + 1 else if (next.toByte() == end[0]) 1 else 0
        if (matched == end.size) return bytes.toString(Charsets.ISO_8859_1.name()).dropLast(end.size)
    }
    return null
}

private fun readBody(input: InputStream, length: Int): String? {
    val body = ByteArray(length)
    var read = 0
    while (read < length) {
        val count = input.read(body, read, length - read)
        if (count < 0) return null
        read += count
    }
    return String(body, Charsets.UTF_8)
}

private fun respond(socket: Socket, status: Int, html: String) {
    val reason = when (status) {
        200 -> "OK"
        400 -> "Bad Request"
        404 -> "Not Found"
        405 -> "Method Not Allowed"
        413 -> "Payload Too Large"
        415 -> "Unsupported Media Type"
        429 -> "Too Many Requests"
        else -> "Error"
    }
    val body = html.toByteArray(Charsets.UTF_8)
    val head = buildString {
        append("HTTP/1.1 $status $reason\r\n")
        append("Content-Type: text/html; charset=utf-8\r\n")
        append("Content-Length: ${body.size}\r\n")
        for ((name, value) in PhoneAddonPage.Headers) append("$name: $value\r\n")
        append("Connection: close\r\n\r\n")
    }
    socket.getOutputStream().apply {
        write(head.toByteArray(Charsets.ISO_8859_1))
        write(body)
        flush()
    }
}

/** At most [MaxAddsPerMinute] adds in any minute. Shared by every connection, so it locks. */
private class AddLimiter {
    private val times = ArrayDeque<Long>()

    @Synchronized
    fun tryTake(): Boolean {
        val now = System.nanoTime()
        while (times.isNotEmpty() && now - times.first() > 60_000_000_000L) times.removeFirst()
        if (times.size >= MaxAddsPerMinute) return false
        times.addLast(now)
        return true
    }
}
