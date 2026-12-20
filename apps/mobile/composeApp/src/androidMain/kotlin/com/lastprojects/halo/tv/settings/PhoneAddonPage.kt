package com.lastprojects.halo.tv.settings

import java.security.MessageDigest
import java.util.Base64

/**
 * The page a phone opens from the TV's QR code: one field for an add-on's
 * address and an Add button, plus a line saying how the last try went. Plain
 * HTML with one inline style and no script, served with a policy that allows
 * nothing else, the same build as the server's TV sign-in page.
 */
internal object PhoneAddonPage {
    private const val Style = """
:root { color-scheme: dark; }
* { box-sizing: border-box; }
body { margin: 0; min-height: 100vh; display: flex; align-items: center; justify-content: center;
  background: #0b0d12; color: #eef1f6; font: 16px/1.45 system-ui, -apple-system, "Segoe UI", Roboto, sans-serif; padding: 16px; }
main { width: 100%; max-width: 420px; }
h1 { font-size: 24px; margin: 0 0 8px; }
p { color: #a7afbd; margin: 0 0 20px; }
label { display: block; font-size: 14px; color: #a7afbd; margin: 14px 0 6px; }
input { width: 100%; padding: 12px 14px; border-radius: 10px; border: 1px solid #2a3140; background: #131823; color: #eef1f6; font-size: 16px; }
button { width: 100%; margin-top: 22px; padding: 13px; border-radius: 10px; border: 0; font-size: 16px; font-weight: 700; cursor: pointer;
  background: #2f7cf6; color: #fff; }
.notice { padding: 12px 14px; border-radius: 10px; margin-bottom: 18px; background: #131823; overflow-wrap: anywhere; }
.error { background: #2a1114; color: #ff9b9b; }
.done { background: #10261a; color: #8ee0ad; }
"""

    private val StyleHash: String =
        Base64.getEncoder().encodeToString(MessageDigest.getInstance("SHA-256").digest(Style.toByteArray(Charsets.UTF_8)))

    /** Headers every answer carries: nothing but the page's own style, never cached, never framed. */
    val Headers: List<Pair<String, String>> = listOf(
        "Content-Security-Policy" to
            "default-src 'none'; style-src 'sha256-$StyleHash'; form-action 'self'; frame-ancestors 'none'; base-uri 'none'",
        "Cache-Control" to "no-store",
        "Referrer-Policy" to "no-referrer",
        "X-Content-Type-Options" to "nosniff",
    )

    /**
     * The form. [value] refills the field after a refusal so it can be fixed;
     * [error] or [done] is the line on how the last try went. Everything
     * placed in the page is escaped.
     */
    fun form(value: String = "", error: String? = null, done: String? = null): String {
        val notice = when {
            error != null -> """<div class="notice error">${escapeHtml(error)}</div>"""
            done != null -> """<div class="notice done">${escapeHtml(done)}</div>"""
            else -> ""
        }
        return shell(
            "<h1>Add an add-on to Halo</h1>" +
                "<p>Paste the add-on's address. It goes straight to Halo on your TV.</p>" +
                notice +
                // An empty action posts back to this page's own address, token included.
                """<form method="post" action="">""" +
                """<label for="url">Add-on address</label>""" +
                """<input id="url" name="url" type="url" inputmode="url" required autocomplete="off" autocapitalize="off" """ +
                """spellcheck="false" placeholder="https://…/manifest.json" value="${escapeHtml(value)}">""" +
                """<button type="submit">Add to TV</button>""" +
                "</form>",
        )
    }

    /** A page with only a heading and a line, for a request that has no form to show. */
    fun message(text: String): String = shell("<h1>Halo</h1><p>${escapeHtml(text)}</p>")

    private fun shell(body: String): String =
        """<!doctype html><html lang="en"><head><meta charset="utf-8">""" +
            """<meta name="viewport" content="width=device-width, initial-scale=1">""" +
            "<title>Add an add-on to Halo</title><style>$Style</style></head><body><main>$body</main></body></html>"
}

/** [text] safe to place in HTML text or a quoted attribute. */
internal fun escapeHtml(text: String): String = buildString(text.length) {
    for (char in text) {
        when (char) {
            '&' -> append("&amp;")
            '<' -> append("&lt;")
            '>' -> append("&gt;")
            '"' -> append("&quot;")
            '\'' -> append("&#39;")
            else -> append(char)
        }
    }
}
