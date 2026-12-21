package com.lastprojects.halo.auth

/** How a username and password sign-in against a typed server address ended. */
internal sealed interface PasswordSignInOutcome {
    data object SignedIn : PasswordSignInOutcome

    /** The server could not be reached or refused the credentials; [message] says which. */
    data class Failed(val message: String) : PasswordSignInOutcome

    /** The server signs in some other way (a web page or an add-on), not with a password. */
    data object NotPasswordServer : PasswordSignInOutcome
}

/**
 * Asks [serverUrl] how it signs in and, when it takes a username and password,
 * signs in with them. The presenter is reset to [serverUrl] first, so a form
 * can call this again after a failure. The session itself lands in the
 * presenter's authenticator, as every other sign-in does.
 */
internal suspend fun LoginPresenter.signInWithPassword(
    serverUrl: String,
    username: String,
    password: String,
): PasswordSignInOutcome {
    editServerUrl(serverUrl)
    continueFromServer(startOidc = false)
    return when (state.phase) {
        is LoginPhase.LocalCredentials -> {
            editUsername(username)
            editPassword(password)
            submitLocalCredentials()
            if (state.phase is LoginPhase.LocalSignedIn) {
                PasswordSignInOutcome.SignedIn
            } else {
                PasswordSignInOutcome.Failed(state.error ?: "Could not sign in.")
            }
        }
        LoginPhase.Server -> PasswordSignInOutcome.Failed(state.error ?: "Could not reach that server.")
        else -> PasswordSignInOutcome.NotPasswordServer
    }
}

/** How starting a single sign-on to a typed server address ended. */
internal sealed interface SingleSignOnOutcome {
    /** The browser is open on the server's sign-in; the outcome arrives as an [AuthEvent]. */
    data object BrowserOpened : SingleSignOnOutcome

    /** The server could not be reached; [message] says why. */
    data class Failed(val message: String) : SingleSignOnOutcome

    /** The server takes a username and password instead. */
    data object PasswordServer : SingleSignOnOutcome

    /** The server signs in through a sign-in add-on, which this form does not start. */
    data object Unsupported : SingleSignOnOutcome
}

/**
 * Asks [serverUrl] how it signs in and, when it is through its OpenID
 * Connect provider, opens that in the browser. The presenter is reset to
 * [serverUrl] first, so a form can call this again after a failure, and its
 * [LoginPresenter.onAuthEvent] then follows the browser's outcome.
 */
internal suspend fun LoginPresenter.beginSingleSignOn(serverUrl: String): SingleSignOnOutcome {
    editServerUrl(serverUrl)
    continueFromServer(startOidc = false)
    return when (state.phase) {
        is LoginPhase.OidcReady -> {
            beginOidc()
            SingleSignOnOutcome.BrowserOpened
        }
        is LoginPhase.LocalCredentials -> SingleSignOnOutcome.PasswordServer
        LoginPhase.Server -> SingleSignOnOutcome.Failed(state.error ?: "Could not reach that server.")
        else -> SingleSignOnOutcome.Unsupported
    }
}
