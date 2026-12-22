package com.lastprojects.halo.tv.signin

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import io.ktor.client.HttpClient
import kotlinx.coroutines.Job
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.delay
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.launch
import kotlinx.coroutines.withTimeoutOrNull
import com.lastprojects.halo.PlatformDependencies
import com.lastprojects.halo.auth.AuthConfig
import com.lastprojects.halo.auth.DeviceSession
import com.lastprojects.halo.auth.DeviceSignInOffer
import com.lastprojects.halo.auth.KtorLocalDeviceSignIn
import com.lastprojects.halo.auth.LocalAuthenticator
import com.lastprojects.halo.auth.deviceSignInOffer
import com.lastprojects.halo.auth.LoginPresenter
import com.lastprojects.halo.auth.PasswordSignInOutcome
import com.lastprojects.halo.auth.signInWithPassword
import com.lastprojects.halo.tv.kit.TvButton
import com.lastprojects.halo.tv.kit.TvButtonStyle
import com.lastprojects.halo.tv.kit.TvHaloMark
import com.lastprojects.halo.tv.kit.TvMetrics
import com.lastprojects.halo.tv.kit.TvRowSurface
import com.lastprojects.halo.tv.kit.TvTextField
import com.lastprojects.halo.tv.kit.TvType
import com.lastprojects.halo.ui.HaloColors

/**
 * What a TV says when the typed server signs in through a web page: a TV has
 * no browser to open, so it cannot finish that sign-in.
 */
internal const val TvWebSignInMessage =
    "This server signs in through a web page, which a TV cannot open. " +
        "Continue without an account, or use a server that has its own usernames and passwords."

/**
 * The TV sign-in. When the server lets a phone approve the TV, that leads:
 * a QR code and a short code, with a server address and no account as the
 * other choices. Otherwise: a server address (with a password for a server
 * that has its own accounts), or continue without an account. A typed
 * server that lets a phone approve the TV leads to its code in turn, so a
 * server that signs in only through its own pages still works on a TV.
 *
 * Signing in hands the session to [localAuthenticator] or [onDeviceSession]
 * (both the session controller), whose state change moves the app to the
 * shell, exactly as on the phone.
 */
@Composable
internal fun TvSignInScreen(
    dependencies: PlatformDependencies,
    localAuthenticator: LocalAuthenticator,
    /** Prefilled in the password form: a debug override, the last server used, or this build's own. */
    serverUrl: String,
    notice: String?,
    onDeviceSession: (serverUrl: String, session: DeviceSession) -> Unit,
    onContinueWithoutAccount: () -> Unit,
) {
    val presenter = remember {
        LoginPresenter(
            authConfigSource = dependencies.authConfigSource,
            nativeHostRequests = dependencies.nativeHostRequests,
            localAuthenticator = localAuthenticator,
        )
    }
    val scope = rememberCoroutineScope()
    var showForm by remember { mutableStateOf(false) }
    var server by remember { mutableStateOf(serverUrl) }
    var username by remember { mutableStateOf("") }
    var password by remember { mutableStateOf("") }
    var submission by remember { mutableStateOf<Job?>(null) }
    var busy by remember { mutableStateOf(false) }
    var error by remember { mutableStateOf<String?>(null) }
    // What the built-in or remembered server offers for signing in with a
    // phone; null while asking, when it offers nothing, or when it cannot be
    // reached (the password form then says why).
    var phoneOffer by remember { mutableStateOf<DeviceSignInOffer?>(null) }
    // The choices wait for the server's answer (briefly), so they do not
    // rearrange under the remote once it arrives.
    var offerChecked by remember { mutableStateOf(serverUrl.isBlank()) }
    // The server did not answer at all, as when the TV starts before its
    // network is up; the choices then say so and the check runs again.
    var serverUnreachable by remember { mutableStateOf(false) }
    var offerAttempt by remember { mutableIntStateOf(0) }
    // The server the phone sign-in is for: the prefilled one, until a server
    // typed in the form offers its own.
    var offerServer by remember { mutableStateOf(serverUrl) }
    val phoneLayout = !showForm && offerChecked && phoneOffer != null
    val localDeviceSignIn = remember { KtorLocalDeviceSignIn(HttpClient()) }
    fun offerOf(config: AuthConfig): DeviceSignInOffer? =
        runCatching { config.deviceSignInOffer(localDeviceSignIn, dependencies.oidcDeviceSignIn) }.getOrNull()
    LaunchedEffect(serverUrl, offerAttempt) {
        if (serverUrl.isBlank()) return@LaunchedEffect
        val answer = withTimeoutOrNull(OfferWaitMs) {
            runCatching { dependencies.authConfigSource.fetch(serverUrl) }
        }
        // A server typed in the form has taken over since.
        if (offerServer != serverUrl) return@LaunchedEffect
        val config = answer?.getOrNull()
        serverUnreachable = config == null
        phoneOffer = config?.let(::offerOf)
        offerChecked = true
        if (config != null) return@LaunchedEffect
        // Keep asking while the screen is up; a found server brings the
        // phone sign-in in without a press.
        delay(OfferRetryMs)
        offerAttempt += 1
    }

    fun usePhone(address: String, offer: DeviceSignInOffer) {
        offerServer = address
        phoneOffer = offer
        offerChecked = true
        serverUnreachable = false
        password = ""
        showForm = false
    }

    /** How the server at [address] signs in, or null when it does not answer. */
    suspend fun signInOf(address: String): AuthConfig? {
        val config = runCatching { dependencies.authConfigSource.fetch(address) }.getOrNull()
        currentCoroutineContext().ensureActive()
        return config
    }

    // A typed server that lets a phone approve the TV goes to its code:
    // straight away when only the address was given, or once it turns out
    // not to take a password.
    fun submit() {
        if (busy) return
        val address = server.trim().trimEnd('/')
        if (address.isEmpty()) {
            error = "Enter the server address."
            return
        }
        busy = true
        error = null
        submission = scope.launch {
            if (username.isBlank() || password.isEmpty()) {
                val config = signInOf(address)
                val offer = config?.let(::offerOf)
                when {
                    offer != null -> usePhone(address, offer)
                    config == null -> error = "Couldn't reach that server. Check the address and try again."
                    config is AuthConfig.Local -> error = "Enter your username and password."
                    else -> error = TvWebSignInMessage
                }
            } else {
                when (val outcome = presenter.signInWithPassword(address, username, password)) {
                    // The session controller moves the app on; nothing to do here.
                    PasswordSignInOutcome.SignedIn -> Unit
                    is PasswordSignInOutcome.Failed -> error = outcome.message
                    PasswordSignInOutcome.NotPasswordServer -> {
                        val offer = signInOf(address)?.let(::offerOf)
                        if (offer != null) usePhone(address, offer) else error = TvWebSignInMessage
                    }
                }
            }
            busy = false
        }
    }

    fun leaveForm() {
        submission?.cancel()
        busy = false
        showForm = false
        error = null
    }

    BackHandler(enabled = showForm, onBack = ::leaveForm)

    Box(Modifier.fillMaxSize().background(HaloColors.Background)) {
        Row(
            Modifier
                .fillMaxSize()
                .padding(horizontal = TvMetrics.SideMargin + 24.dp, vertical = TvMetrics.VerticalMargin + 16.dp),
            horizontalArrangement = Arrangement.spacedBy(if (phoneLayout) 48.dp else 64.dp),
        ) {
            // Narrower beside the QR code, which needs the room for its code.
            Column(Modifier.width(if (phoneLayout) 300.dp else 360.dp), verticalArrangement = Arrangement.spacedBy(16.dp)) {
                Brand()
                Text(
                    if (showForm) "Sign in to a server" else "Sign in to Halo",
                    style = TvType.Hero,
                    modifier = Modifier.padding(top = 24.dp),
                )
                Text(
                    when {
                        showForm -> "Enter its username and password, or only its address if it signs in with your phone. Press select on a field to type."
                        phoneOffer != null -> "Approve this TV on your phone. Your library, history and addons follow your account to every screen."
                        else -> "Your library, history and addons follow your account to every screen."
                    },
                    style = TvType.Body,
                )
                if (phoneLayout) {
                    SecondaryChoices(
                        onUsePassword = { showForm = true },
                        onContinueWithoutAccount = onContinueWithoutAccount,
                    )
                }
            }
            Column(
                Modifier.weight(1f).padding(top = 72.dp),
                verticalArrangement = Arrangement.spacedBy(12.dp),
            ) {
                notice?.let { ErrorLine(it) }
                if (showForm) {
                    PasswordForm(
                        server = server,
                        username = username,
                        password = password,
                        busy = busy,
                        error = error,
                        onServer = { server = it; error = null },
                        onUsername = { username = it; error = null },
                        onPassword = { password = it; error = null },
                        onSubmit = ::submit,
                        onBack = ::leaveForm,
                    )
                } else if (offerChecked) {
                    val offer = phoneOffer
                    if (offer != null) {
                        val signInServer = offerServer
                        TvPhoneSignIn(
                            offer = offer,
                            serverUrl = signInServer,
                            onSession = { session -> onDeviceSession(signInServer, session) },
                        )
                    } else {
                        Choices(
                            serverUnreachable = serverUnreachable,
                            onRetry = { offerAttempt += 1 },
                            onUsePassword = { showForm = true },
                            onContinueWithoutAccount = onContinueWithoutAccount,
                        )
                    }
                }
            }
        }
    }
}

@Composable
private fun Brand() {
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(14.dp)) {
        TvHaloMark(44.dp)
        Text("Halo", color = HaloColors.Text, fontSize = 22.sp, fontWeight = FontWeight.ExtraBold)
    }
}

/**
 * The ways in when the server offers no phone sign-in. When it could not be
 * reached at all, that is said first, with a way to ask again: the phone
 * sign-in may only be waiting for the network.
 */
@Composable
private fun Choices(
    serverUnreachable: Boolean,
    onRetry: () -> Unit,
    onUsePassword: () -> Unit,
    onContinueWithoutAccount: () -> Unit,
) {
    val first = remember { FocusRequester() }
    LaunchedEffect(Unit) { runCatching { first.requestFocus() } }
    if (serverUnreachable) {
        Row(
            Modifier.padding(bottom = 8.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(16.dp),
        ) {
            Text(
                "Couldn't reach your Halo server. Check this TV's network connection.",
                style = TvType.Body,
                modifier = Modifier.weight(1f),
            )
            TvButton("Try again", onClick = onRetry)
        }
    }
    TvRowSurface(
        title = "Use a server address",
        hint = "With its username and password, or your phone if it offers that",
        onClick = onUsePassword,
        modifier = Modifier.focusRequester(first),
    )
    TvRowSurface(
        title = "Continue without an account",
        hint = "Add your own addons. Sign in later from Settings.",
        onClick = onContinueWithoutAccount,
    )
    if (!serverUnreachable) {
        Text(
            "This server doesn't offer signing in with your phone.",
            style = TvType.Caption,
            modifier = Modifier.padding(top = 8.dp, start = 4.dp),
        )
    }
}

/** The other ways in, below the phone sign-in, in the same order as without it. */
@Composable
private fun SecondaryChoices(onUsePassword: () -> Unit, onContinueWithoutAccount: () -> Unit) {
    val first = remember { FocusRequester() }
    LaunchedEffect(Unit) { runCatching { first.requestFocus() } }
    Column(Modifier.padding(top = 16.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
        TvButton("Use a server address", onClick = onUsePassword, modifier = Modifier.focusRequester(first))
        TvButton("Continue without an account", onClick = onContinueWithoutAccount)
    }
}

private const val OfferWaitMs = 4_000L

/** How long the screen waits before asking an unreachable server again. */
private const val OfferRetryMs = 15_000L

@Composable
private fun PasswordForm(
    server: String,
    username: String,
    password: String,
    busy: Boolean,
    error: String?,
    onServer: (String) -> Unit,
    onUsername: (String) -> Unit,
    onPassword: (String) -> Unit,
    onSubmit: () -> Unit,
    onBack: () -> Unit,
) {
    val first = remember { FocusRequester() }
    val signIn = remember { FocusRequester() }
    LaunchedEffect(Unit) { runCatching { first.requestFocus() } }
    TvTextField(
        value = server,
        onValueChange = onServer,
        label = "Server address",
        placeholder = "https://halo.example.com",
        keyboardType = KeyboardType.Uri,
        imeAction = ImeAction.Next,
        outerFocus = first,
    )
    TvTextField(value = username, onValueChange = onUsername, label = "Username", imeAction = ImeAction.Next)
    TvTextField(
        value = password,
        onValueChange = onPassword,
        label = "Password",
        password = true,
        imeAction = ImeAction.Done,
        onSubmit = onSubmit,
        // Back sits nearer the field's middle; after the password comes Sign in.
        down = signIn,
    )
    error?.let { ErrorLine(it) }
    Row(Modifier.padding(top = 8.dp), horizontalArrangement = Arrangement.spacedBy(16.dp)) {
        TvButton(
            if (busy) "Signing in…" else "Sign in",
            onClick = onSubmit,
            modifier = Modifier.focusRequester(signIn),
            style = TvButtonStyle.Primary,
            enabled = !busy,
        )
        TvButton("Back", onClick = onBack)
    }
}

@Composable
private fun ErrorLine(text: String) {
    Text(
        text,
        color = HaloColors.Danger,
        fontSize = 15.sp,
        lineHeight = 20.sp,
        modifier = Modifier
            .fillMaxWidth()
            .semantics { liveRegion = LiveRegionMode.Polite },
    )
}
