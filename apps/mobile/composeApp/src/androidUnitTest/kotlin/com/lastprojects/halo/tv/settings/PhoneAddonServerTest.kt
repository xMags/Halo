package com.lastprojects.halo.tv.settings

import java.net.InetAddress
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNotEquals
import kotlin.test.assertNull
import kotlin.test.assertTrue

class PhoneAddonServerTest {
    @Test
    fun readsAPostsHead() {
        val request = parsePhoneRequest(
            "POST /abc HTTP/1.1\r\nHost: 192.168.1.20:8123\r\nContent-Type: application/x-www-form-urlencoded\r\nContent-Length: 42",
        )
        assertEquals(PhoneRequest("POST", "/abc", 42, "application/x-www-form-urlencoded"), request)
    }

    @Test
    fun refusesWhatItDoesNotTake() {
        assertNull(parsePhoneRequest("GET /abc"))
        assertNull(parsePhoneRequest("GET /abc SPDY/3"))
        assertNull(parsePhoneRequest("POST /abc HTTP/1.1\r\nContent-Length: -5"))
        assertNull(parsePhoneRequest("POST /abc HTTP/1.1\r\nContent-Length: lots"))
        assertNull(parsePhoneRequest("POST /abc HTTP/1.1\r\nTransfer-Encoding: chunked"))
    }

    @Test
    fun readsTheFormsAddress() {
        val body = "other=1&url=https%3A%2F%2Facmestreams.example%2Fkey%3Dabc%2Fmanifest.json"
        assertEquals("https://acmestreams.example/key=abc/manifest.json", formValue(body, "url"))
        assertNull(formValue("urls=x", "url"))
        assertNull(formValue("url=%E0%A4%A", "url"))
    }

    @Test
    fun servesOnlyTheTokensPath() {
        val token = newPhoneAddonToken()
        assertTrue(isTokenPath("/$token", token))
        assertFalse(isTokenPath("/", token))
        assertFalse(isTokenPath("/$token/", token))
        assertFalse(isTokenPath("/${token}x", token))
        assertFalse(isTokenPath("/$token?x=1", token))
    }

    @Test
    fun tokensAreLongAndFresh() {
        val first = newPhoneAddonToken()
        assertEquals(22, first.length)
        assertTrue(first.all { it.isLetterOrDigit() || it == '-' || it == '_' })
        assertNotEquals(first, newPhoneAddonToken())
    }

    @Test
    fun servesOnlyTheHomeNetwork() {
        for (home in listOf("192.168.1.5", "10.0.0.7", "172.16.4.2", "127.0.0.1", "169.254.3.3", "fd12:3456::1", "fe80::1")) {
            assertTrue(isHomeNetworkCaller(InetAddress.getByName(home)), home)
        }
        for (outside in listOf("8.8.8.8", "100.64.1.1", "2001:4860::8888")) {
            assertFalse(isHomeNetworkCaller(InetAddress.getByName(outside)), outside)
        }
    }

    @Test
    fun escapesWhatThePageEchoes() {
        assertEquals("&lt;script&gt;&quot;x&quot; &amp; &#39;y&#39;", escapeHtml("<script>\"x\" & 'y'"))
        val page = PhoneAddonPage.form(value = "\"><script>alert(1)</script>", error = "<b>no</b>")
        assertFalse("<script>" in page)
        assertFalse("<b>" in page)
    }
}
