package com.lastprojects.halo.screens.signin

import com.lastprojects.halo.ui.HaloMark
import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.tween
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawing
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.layout.windowInsetsPadding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Icon
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.OutlinedTextFieldDefaults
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
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalUriHandler
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.input.PasswordVisualTransformation
import androidx.compose.ui.text.input.VisualTransformation
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.text.withStyle
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.Job
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.launch
import com.lastprojects.halo.PlatformDependencies
import com.lastprojects.halo.auth.AddonAuthenticator
import com.lastprojects.halo.auth.AuthEvent
import com.lastprojects.halo.auth.LocalAuthenticator
import com.lastprojects.halo.auth.LoginPhase
import com.lastprojects.halo.auth.LoginPresenter
import com.lastprojects.halo.auth.LoginState
import com.lastprojects.halo.auth.PasswordSignInOutcome
import com.lastprojects.halo.auth.SingleSignOnOutcome
import com.lastprojects.halo.auth.beginSingleSignOn
import com.lastprojects.halo.auth.signInWithPassword
import com.lastprojects.halo.ui.HaloColors
import com.lastprojects.halo.ui.HaloPalette
import com.lastprojects.halo.ui.HaloDimensions
import com.lastprojects.halo.ui.HaloIcons
import com.lastprojects.halo.ui.ResponsiveInfo
import com.lastprojects.halo.ui.monoStyle
import com.lastprojects.halo.ui.rememberResponsive

/** Where "Need help?" goes; the same page as the desktop app's. */
private const val HelpUrl = "https://github.com/xMags/Halo/issues"

/*
 * The design's teal (#4CC2FF, HaloColors.AccentLight) carries the title's
 * accent word, the links and the chip icons, as the approved sign-in design
 * draws them; the token's "never text" rule is the shell's, and this screen
 * matches the desktop sign-in instead.
 */
private val Teal = HaloPalette.Dark.accentLight
private val Ink2 = HaloPalette.Dark.text.copy(alpha = 0.8f)
private val Ink3 = HaloPalette.Dark.text.copy(alpha = 0.62f)
private val Stroke = Color.White.copy(alpha = 0.11f)

/** The desktop's deck and card, which a tablet held sideways has the room for. */
private val WideDeckWidth = 1060.dp
private val WideCardWidth = 460.dp
private val WideSignInMinWidth = 900.dp

/** Wide enough for the fan's largest scale, which it reaches at about 1.2 card widths. */
private const val TabletFanWidthShare = 1.25f
private val TabletFanGap = 72.dp

private const val ContinueWithoutAccount = "Continue without an account"
private const val WaitingCopy = "Approve the sign-in in the page that just opened, then come back to Halo."
private const val PasswordOnlyMessage =
    "That server uses single sign-on. Choose Single sign-on instead."
private const val SingleSignOnOnlyMessage =
    "That server signs in with a username and password."
private const val OwnServer = "Use your own server"

private fun usesWideSignIn(responsive: ResponsiveInfo): Boolean =
    responsive.isTablet && responsive.isLandscape && responsive.width >= WideSignInMinWidth

/**
 * The product sign-in: the backdrop and the poster fan behind a glass card.
 *
 * Two presenters run it. The main one asks [serverUrl] (this build's server)
 * how it signs in as soon as the screen opens, and offers that: the add-on's
 * button, a browser button, or a username and password form for a server with
 * local accounts. Nothing opens the browser until the user taps. The second
 * one sits behind "Use your own server", for a self-hosted server: it asks
 * the address the user types, and signs in through that server's single
 * sign-on in the browser or with its username and password, whichever tab
 * the user chose (single sign-on first, as on the desktop).
 *
 * Signing in hands the session to [localAuthenticator] or [addonAuthenticator]
 * (the session controller), whose state change moves the app to the shell.
 * [onContinueWithoutAccount] does the same for Halo without an account, and is
 * offered whenever nothing is in progress, including while the server cannot
 * be reached.
 */
@Composable
internal fun SignInScreen(
    dependencies: PlatformDependencies,
    localAuthenticator: LocalAuthenticator,
    addonAuthenticator: AddonAuthenticator,
    authEvents: Flow<AuthEvent>,
    serverUrl: String,
    rememberedServerUrl: String?,
    notice: String?,
    onContinueWithoutAccount: () -> Unit,
    onOpenGate: (() -> Unit)?,
) {
    fun presenter() = LoginPresenter(
        authConfigSource = dependencies.authConfigSource,
        nativeHostRequests = dependencies.nativeHostRequests,
        localAuthenticator = localAuthenticator,
        addonAuthenticator = addonAuthenticator,
    )
    val main = remember { presenter().also { it.editServerUrl(serverUrl) } }
    var mainState by remember { mutableStateOf(main.state) }
    val custom = remember { presenter() }
    val scope = rememberCoroutineScope()
    var addonJob by remember { mutableStateOf<Job?>(null) }

    var discovery by remember { mutableIntStateOf(0) }
    LaunchedEffect(discovery) {
        main.continueFromServer(startOidc = false)
        mainState = main.state
    }
    var customState by remember { mutableStateOf(custom.state) }
    LaunchedEffect(Unit) {
        authEvents.collect { event ->
            main.onAuthEvent(event)
            mainState = main.state
            custom.onAuthEvent(event)
            customState = custom.state
        }
    }

    var form by remember { mutableStateOf(false) }
    var formServer by remember { mutableStateOf(rememberedServerUrl?.takeIf { it != serverUrl }.orEmpty()) }
    var formUsername by remember { mutableStateOf("") }
    var formPassword by remember { mutableStateOf("") }
    var formJob by remember { mutableStateOf<Job?>(null) }
    var formBusy by remember { mutableStateOf(false) }
    var formError by remember { mutableStateOf<String?>(null) }
    var formSignedIn by remember { mutableStateOf(false) }
    var formSingleSignOn by remember { mutableStateOf(true) }

    fun submitSingleSignOn() {
        if (formBusy) return
        formBusy = true
        formError = null
        formJob = scope.launch {
            when (val outcome = custom.beginSingleSignOn(formServer)) {
                SingleSignOnOutcome.BrowserOpened -> Unit
                is SingleSignOnOutcome.Failed -> formError = outcome.message
                SingleSignOnOutcome.PasswordServer -> formError = SingleSignOnOnlyMessage
                SingleSignOnOutcome.Unsupported -> formError = "That server signs in a way this form can’t use."
            }
            customState = custom.state
            formBusy = false
        }
    }

    /** Gives up the form's sign-in, still being asked for or waiting in the browser. */
    fun stopWaiting() {
        formJob?.cancel()
        formBusy = false
        custom.editServerUrl(formServer)
        customState = custom.state
    }

    fun submitForm() {
        if (formBusy) return
        formBusy = true
        formError = null
        formJob = scope.launch {
            when (val outcome = custom.signInWithPassword(formServer, formUsername, formPassword)) {
                PasswordSignInOutcome.SignedIn -> formSignedIn = true
                is PasswordSignInOutcome.Failed -> formError = outcome.message
                PasswordSignInOutcome.NotPasswordServer -> formError = PasswordOnlyMessage
            }
            formBusy = false
        }
    }

    val phase = mainState.phase
    val customPhase = customState.phase
    val signedIn = formSignedIn || phase is LoginPhase.LocalSignedIn || phase is LoginPhase.AddonSignedIn ||
        phase is LoginPhase.OidcSucceeded || customPhase is LoginPhase.OidcSucceeded
    val showForm = form && !signedIn
    // The browser's refusal of a form sign-in, said on the form.
    val formShownError = formError ?: (customPhase as? LoginPhase.OidcFailed)?.reason

    val responsive = rememberResponsive()
    val wide = usesWideSignIn(responsive)
    val entrance = remember { Animatable(0f) }
    LaunchedEffect(Unit) { entrance.animateTo(1f, tween(700, easing = SignInEase)) }
    val scrollState = rememberScrollState()
    val inset = if (wide) 34.dp else 22.dp

    // The card is the same in both layouts; only where it stands differs. It
    // scrolls when the keyboard leaves no room.
    val cardLook = Modifier
        .graphicsLayer {
            alpha = entrance.value
            translationY = (1f - entrance.value) * 14.dp.toPx()
        }
        .clip(RoundedCornerShape(28.dp))
        .background(
            Brush.verticalGradient(
                listOf(Color(0xD118_1B23), Color(0xE610_1218)),
            ),
        )
        .border(1.dp, Stroke, RoundedCornerShape(28.dp))
        .verticalScroll(scrollState)
        .padding(start = inset, end = inset, top = 24.dp, bottom = 4.dp)
    val card: @Composable ColumnScope.() -> Unit = {
        CardMeta()
        Title(wide)
        if (!showForm) Intro()

        Column(
            modifier = Modifier.padding(top = 24.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp),
        ) {
            notice?.let { ErrorLine(it) }
            when {
                signedIn -> SignedIn()
                showForm && customPhase is LoginPhase.OidcRequested -> {
                    Waiting()
                    TextLink("Back", ::stopWaiting)
                }
                showForm -> OwnServerForm(
                    singleSignOn = formSingleSignOn,
                    server = formServer,
                    username = formUsername,
                    password = formPassword,
                    busy = formBusy,
                    error = formShownError,
                    onSingleSignOn = { formSingleSignOn = it; formError = null; stopWaiting() },
                    onServer = { formServer = it; formError = null; stopWaiting() },
                    onUsername = { formUsername = it; formError = null },
                    onPassword = { formPassword = it; formError = null },
                    onContinue = ::submitSingleSignOn,
                    onSubmit = ::submitForm,
                    backLabel = when (phase) {
                        is LoginPhase.AddonReady -> "${phase.config.addon.buttonLabel} instead"
                        is LoginPhase.OidcReady -> "Continue in browser instead"
                        else -> "Back"
                    },
                    onBack = { form = false; formError = null; stopWaiting() },
                )
                else -> MainActions(
                    state = mainState,
                    onRetry = {
                        main.editServerUrl(serverUrl)
                        mainState = main.state
                        discovery += 1
                    },
                    onBeginAddon = {
                        val attempt = main.beginAddon()
                        if (attempt != null) {
                            mainState = main.state
                            addonJob?.cancel()
                            addonJob = scope.launch {
                                main.completeAddon(attempt)
                                mainState = main.state
                            }
                        }
                    },
                    onCancelAddon = {
                        addonJob?.cancel()
                        addonJob = null
                        main.cancelAddon()
                        mainState = main.state
                    },
                    onBeginOidc = {
                        main.beginOidc()
                        mainState = main.state
                    },
                    onRetryOidc = {
                        main.retryOidc()
                        mainState = main.state
                    },
                    onUsername = {
                        main.editUsername(it)
                        mainState = main.state
                    },
                    onPassword = {
                        main.editPassword(it)
                        mainState = main.state
                    },
                    onSubmitLocal = {
                        scope.launch {
                            main.submitLocalCredentials()
                            mainState = main.state
                        }
                    },
                    onUsePassword = { form = true },
                    onContinueWithoutAccount = onContinueWithoutAccount,
                )
            }
            onOpenGate?.let { TextLink("Open gate menu", it) }
        }

        Footer()
    }

    Box(Modifier.fillMaxSize()) {
        SignInBackdrop(wide = wide)
        if (wide) {
            // The desktop's deck: the card at the left, the fan rising from
            // behind it. Height is left to the window, so the card stays centred
            // and still has the whole height to scroll in under the keyboard.
            BoxWithConstraints(
                Modifier
                    .fillMaxSize()
                    .windowInsetsPadding(WindowInsets.safeDrawing)
                    .padding(24.dp),
                contentAlignment = Alignment.Center,
            ) {
                val deckWidth = minOf(WideDeckWidth, maxWidth)
                Box(Modifier.width(deckWidth).fillMaxHeight()) {
                    SignInFanBesideCard(
                        deckWidth = deckWidth,
                        modifier = Modifier.align(Alignment.CenterStart).offset(x = BesideFanStart),
                    )
                    Column(Modifier.align(Alignment.CenterStart).width(WideCardWidth).then(cardLook), content = card)
                }
            }
        } else if (responsive.isTablet) {
            // A tall tablet would part the fan from the card by half a screen,
            // so the two stand together in the middle of it. The gap makes up
            // for the fan drawing larger than its frame at this width.
            Column(
                modifier = Modifier
                    .align(Alignment.Center)
                    .windowInsetsPadding(WindowInsets.safeDrawing)
                    .padding(24.dp),
                horizontalAlignment = Alignment.CenterHorizontally,
            ) {
                SignInPosterFan(Modifier.width(HaloDimensions.LoginMaxWidth * TabletFanWidthShare))
                Spacer(Modifier.height(TabletFanGap))
                Column(
                    modifier = Modifier
                        .weight(1f, fill = false)
                        .widthIn(max = HaloDimensions.LoginMaxWidth)
                        .fillMaxWidth()
                        .then(cardLook),
                    content = card,
                )
            }
        } else {
            SignInPosterFan(Modifier.align(Alignment.TopCenter).statusBarsPadding())
            // Anchored to the bottom and sized to its content, so a taller state
            // grows over the posters.
            Column(
                modifier = Modifier
                    .align(Alignment.BottomCenter)
                    .windowInsetsPadding(WindowInsets.safeDrawing)
                    .widthIn(max = HaloDimensions.LoginMaxWidth)
                    .fillMaxWidth()
                    .padding(start = 14.dp, end = 14.dp, top = 24.dp, bottom = 18.dp)
                    .then(cardLook),
                content = card,
            )
        }
    }
}

@Composable
private fun CardMeta() {
    Row(verticalAlignment = Alignment.CenterVertically) {
        HaloMark(Modifier.size(15.dp))
        Text(
            "HALO",
            modifier = Modifier.padding(start = 7.dp),
            style = monoStyle(10.5.sp, FontWeight.Bold, HaloColors.Text, 1.5.sp),
        )
        Spacer(Modifier.weight(1f))
        Text("MEDIA CENTER", style = monoStyle(10.5.sp, FontWeight.Medium, Ink3, 1.5.sp))
    }
}

@Composable
private fun Title(wide: Boolean) {
    Text(
        text = buildAnnotatedString {
            append("Stream it\n")
            withStyle(SpanStyle(color = Teal)) {
                append("your way.")
            }
        },
        // Centred like everything the card says, as on the desktop.
        modifier = Modifier.fillMaxWidth().padding(top = 16.dp).semantics { heading() },
        style = TextStyle(
            textAlign = TextAlign.Center,
            color = HaloColors.Text,
            fontSize = if (wide) 52.sp else 38.sp,
            lineHeight = if (wide) 53.sp else 39.5.sp,
            fontWeight = FontWeight.Black,
            letterSpacing = (-1.1).sp,
        ),
    )
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun Intro() {
    // In the mono face of the app's shelf captions, short enough for two lines.
    Text(
        "Bring your own addons, download for later,\npick up on any device.",
        modifier = Modifier.fillMaxWidth().padding(top = 10.dp),
        style = monoStyle(13.sp, FontWeight.Normal, color = Ink2).copy(lineHeight = 21.sp, textAlign = TextAlign.Center),
    )
    FlowRow(
        modifier = Modifier.fillMaxWidth().padding(top = 14.dp),
        horizontalArrangement = Arrangement.spacedBy(5.dp, Alignment.CenterHorizontally),
        verticalArrangement = Arrangement.spacedBy(5.dp),
    ) {
        Chip(HaloIcons.Addons, "Addons")
        Chip(HaloIcons.Download, "Downloads")
        Chip(HaloIcons.Captions, "Subtitles")
        Chip(HaloIcons.Retry, "Sync")
    }
}

@Composable
private fun Chip(icon: ImageVector, label: String) {
    Row(
        modifier = Modifier
            .height(28.dp)
            .border(1.dp, Stroke, CircleShape)
            .background(Color.White.copy(alpha = 0.045f), CircleShape)
            .padding(horizontal = 8.dp),
        horizontalArrangement = Arrangement.spacedBy(4.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Icon(icon, contentDescription = null, tint = Teal, modifier = Modifier.size(13.dp))
        Text(label, style = TextStyle(color = Ink2, fontSize = 12.sp))
    }
}

@Composable
private fun MainActions(
    state: LoginState,
    onRetry: () -> Unit,
    onBeginAddon: () -> Unit,
    onCancelAddon: () -> Unit,
    onBeginOidc: () -> Unit,
    onRetryOidc: () -> Unit,
    onUsername: (String) -> Unit,
    onPassword: (String) -> Unit,
    onSubmitLocal: () -> Unit,
    onUsePassword: () -> Unit,
    onContinueWithoutAccount: () -> Unit,
) {
    when (val phase = state.phase) {
        LoginPhase.Server, LoginPhase.Discovering -> {
            if (state.error != null && phase == LoginPhase.Server) {
                ErrorLine("Couldn’t reach the Halo server. Check your connection and try again.")
                QuietButton("Try again", onRetry)
            } else {
                StatusLine("CONNECTING", spinning = true)
            }
            QuietButton(ContinueWithoutAccount, onContinueWithoutAccount)
            TextLink(OwnServer, onUsePassword)
        }
        is LoginPhase.AddonReady -> {
            state.error?.let { ErrorLine(it) }
            PrimaryButton(phase.config.addon.buttonLabel, onBeginAddon, icon = HaloIcons.OpenInNew)
            QuietButton(ContinueWithoutAccount, onContinueWithoutAccount)
            TextLink(OwnServer, onUsePassword)
        }
        is LoginPhase.AddonSigningIn -> {
            Waiting()
            TextLink("Cancel", onCancelAddon)
        }
        is LoginPhase.OidcReady -> {
            PrimaryButton("Continue in browser", onBeginOidc, icon = HaloIcons.OpenInNew)
            QuietButton(ContinueWithoutAccount, onContinueWithoutAccount)
            TextLink(OwnServer, onUsePassword)
        }
        is LoginPhase.OidcRequested -> Waiting()
        is LoginPhase.OidcFailed -> {
            ErrorLine(phase.reason)
            PrimaryButton("Try again", onRetryOidc, icon = HaloIcons.OpenInNew)
            QuietButton(ContinueWithoutAccount, onContinueWithoutAccount)
        }
        // This build's own server uses local accounts: its form, without an
        // address to type, since the server is already known.
        is LoginPhase.LocalCredentials, is LoginPhase.LocalSubmitting -> {
            Field("Username", state.username, onUsername, KeyboardType.Text, ImeAction.Next)
            Field("Password", state.password, onPassword, KeyboardType.Password, ImeAction.Done, password = true)
            state.error?.let { ErrorLine(it) }
            PrimaryButton(
                "Sign in",
                onSubmitLocal,
                enabled = state.canSubmitCredentials,
                busy = phase is LoginPhase.LocalSubmitting,
            )
            if (phase is LoginPhase.LocalCredentials) QuietButton(ContinueWithoutAccount, onContinueWithoutAccount)
        }
        else -> Unit
    }
}

/**
 * A server of the user's own: its address, then single sign-on in the
 * browser or its own username and password, chosen with the tabs.
 */
@Composable
private fun OwnServerForm(
    singleSignOn: Boolean,
    server: String,
    username: String,
    password: String,
    busy: Boolean,
    error: String?,
    onSingleSignOn: (Boolean) -> Unit,
    onServer: (String) -> Unit,
    onUsername: (String) -> Unit,
    onPassword: (String) -> Unit,
    onContinue: () -> Unit,
    onSubmit: () -> Unit,
    backLabel: String,
    onBack: () -> Unit,
) {
    MethodTabs(singleSignOn, onSingleSignOn)
    Field(
        "Server address",
        server,
        onServer,
        KeyboardType.Uri,
        if (singleSignOn) ImeAction.Done else ImeAction.Next,
        placeholder = "https://your-server.example",
    )
    if (singleSignOn) {
        error?.let { ErrorLine(it) }
        PrimaryButton("Continue", onContinue, enabled = server.isNotBlank(), busy = busy, icon = HaloIcons.OpenInNew)
    } else {
        Field("Username", username, onUsername, KeyboardType.Text, ImeAction.Next)
        Field("Password", password, onPassword, KeyboardType.Password, ImeAction.Done, password = true)
        error?.let { ErrorLine(it) }
        PrimaryButton(
            "Sign in",
            onSubmit,
            enabled = server.isNotBlank() && username.isNotBlank() && password.isNotBlank(),
            busy = busy,
        )
    }
    TextLink(backLabel, onBack)
}

/** Single sign-on or a username and password: the chosen one raised, its label in white. */
@Composable
private fun MethodTabs(singleSignOn: Boolean, onSingleSignOn: (Boolean) -> Unit) {
    val shape = RoundedCornerShape(12.dp)
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .height(44.dp)
            .clip(shape)
            .background(Color.White.copy(alpha = 0.04f))
            .border(1.dp, Stroke, shape)
            .padding(4.dp),
        horizontalArrangement = Arrangement.spacedBy(4.dp),
    ) {
        MethodTab("Single sign-on", chosen = singleSignOn, onClick = { onSingleSignOn(true) }, modifier = Modifier.weight(1f))
        MethodTab("Username & password", chosen = !singleSignOn, onClick = { onSingleSignOn(false) }, modifier = Modifier.weight(1f))
    }
}

@Composable
private fun MethodTab(label: String, chosen: Boolean, onClick: () -> Unit, modifier: Modifier) {
    val shape = RoundedCornerShape(9.dp)
    Box(
        modifier = modifier
            .fillMaxHeight()
            .clip(shape)
            .background(if (chosen) Color.White.copy(alpha = 0.11f) else Color.Transparent)
            .clickable(role = Role.Tab, onClick = onClick)
            .semantics { selected = chosen },
        contentAlignment = Alignment.Center,
    ) {
        Text(
            label,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
            style = TextStyle(
                color = if (chosen) HaloColors.Text else Ink2,
                fontSize = 14.sp,
                fontWeight = if (chosen) FontWeight.Medium else FontWeight.Normal,
            ),
        )
    }
}

@Composable
private fun Waiting() {
    Column(
        modifier = Modifier.fillMaxWidth(),
        verticalArrangement = Arrangement.spacedBy(12.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        Text("Check your browser", style = TextStyle(color = HaloColors.Text, fontSize = 20.sp, fontWeight = FontWeight.Medium))
        Text(WaitingCopy, style = TextStyle(color = Ink2, fontSize = 14.5.sp, lineHeight = 21.75.sp, textAlign = TextAlign.Center))
        StatusLine("WAITING FOR BROWSER", spinning = true)
    }
}

@Composable
private fun SignedIn() {
    Text(
        "You’re all set",
        modifier = Modifier.fillMaxWidth(),
        style = TextStyle(color = HaloColors.Text, fontSize = 22.sp, fontWeight = FontWeight.Medium, textAlign = TextAlign.Center),
    )
    StatusLine("OPENING YOUR LIBRARY…", spinning = true)
}

@Composable
private fun StatusLine(label: String, spinning: Boolean) {
    Row(
        modifier = Modifier.fillMaxWidth(),
        horizontalArrangement = Arrangement.spacedBy(8.dp, Alignment.CenterHorizontally),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        if (spinning) {
            CircularProgressIndicator(
                modifier = Modifier.size(11.dp),
                color = Teal,
                trackColor = Color.White.copy(alpha = 0.18f),
                strokeWidth = 2.dp,
            )
        }
        Text(label, style = monoStyle(10.5.sp, FontWeight.Medium, Ink3, 1.5.sp))
    }
}

@Composable
private fun ErrorLine(text: String) {
    Text(
        text,
        modifier = Modifier.fillMaxWidth(),
        style = TextStyle(color = HaloColors.Danger, fontSize = 13.5.sp, lineHeight = 19.sp, textAlign = TextAlign.Center),
    )
}

@Composable
private fun Field(
    label: String,
    value: String,
    onValueChange: (String) -> Unit,
    keyboardType: KeyboardType,
    imeAction: ImeAction,
    password: Boolean = false,
    placeholder: String? = null,
) {
    Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
        Text(label, style = TextStyle(color = Ink2, fontSize = 13.sp))
        OutlinedTextField(
            modifier = Modifier.fillMaxWidth().semantics { contentDescription = label },
            value = value,
            onValueChange = onValueChange,
            singleLine = true,
            placeholder = placeholder?.let { { Text(it, color = HaloColors.Text.copy(alpha = 0.42f)) } },
            keyboardOptions = KeyboardOptions(keyboardType = keyboardType, imeAction = imeAction),
            visualTransformation = if (password) PasswordVisualTransformation() else VisualTransformation.None,
            colors = OutlinedTextFieldDefaults.colors(
                focusedTextColor = HaloColors.Text,
                unfocusedTextColor = HaloColors.Text,
                focusedContainerColor = HaloColors.FieldFill,
                unfocusedContainerColor = HaloColors.FieldFill,
                focusedBorderColor = HaloColors.Accent,
                unfocusedBorderColor = Color.White.copy(alpha = 0.14f),
                cursorColor = HaloColors.Accent,
            ),
            shape = RoundedCornerShape(12.dp),
        )
    }
}

@Composable
private fun PrimaryButton(
    label: String,
    onClick: () -> Unit,
    enabled: Boolean = true,
    busy: Boolean = false,
    icon: ImageVector? = null,
) {
    val shape = RoundedCornerShape(14.dp)
    Box(
        modifier = Modifier
            .fillMaxWidth()
            .height(52.dp)
            .clip(shape)
            .background(
                Brush.linearGradient(listOf(HaloColors.Accent, HaloColors.AccentLight)),
                alpha = if (enabled) 1f else 0.5f,
            )
            .clickable(enabled = enabled && !busy, role = Role.Button, onClick = onClick)
            .semantics { contentDescription = label },
        contentAlignment = Alignment.Center,
    ) {
        if (busy) {
            CircularProgressIndicator(Modifier.size(20.dp), color = HaloColors.OnAccent, strokeWidth = 2.dp)
        } else {
            Row(horizontalArrangement = Arrangement.spacedBy(9.dp), verticalAlignment = Alignment.CenterVertically) {
                icon?.let { Icon(it, contentDescription = null, tint = HaloColors.OnAccent, modifier = Modifier.size(16.dp)) }
                Text(label, style = TextStyle(color = HaloColors.OnAccent, fontSize = 16.sp, fontWeight = FontWeight.Medium))
            }
        }
    }
}

@Composable
private fun QuietButton(label: String, onClick: () -> Unit) {
    val shape = RoundedCornerShape(14.dp)
    Box(
        modifier = Modifier
            .fillMaxWidth()
            .height(52.dp)
            .clip(shape)
            .background(Color.White.copy(alpha = 0.06f))
            .border(1.dp, Stroke, shape)
            .clickable(role = Role.Button, onClick = onClick),
        contentAlignment = Alignment.Center,
    ) {
        Text(label, style = TextStyle(color = HaloColors.Text, fontSize = 16.sp, fontWeight = FontWeight.Medium))
    }
}

/** A secondary action, centred under the full-width buttons on their label's axis. */
@Composable
private fun TextLink(label: String, onClick: () -> Unit) {
    Box(
        modifier = Modifier
            .fillMaxWidth()
            .heightIn(min = 44.dp)
            .clickable(role = Role.Button, onClick = onClick),
        contentAlignment = Alignment.Center,
    ) {
        Text(label, style = TextStyle(color = Teal, fontSize = 14.sp))
    }
}

private const val Copyright = "© 2026 LAST PROJECTS"

@Composable
private fun Footer() {
    val uriHandler = LocalUriHandler.current
    Column(Modifier.padding(top = 16.dp)) {
        Box(Modifier.fillMaxWidth().height(1.dp).background(Color.White.copy(alpha = 0.07f)))
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(
                Copyright,
                modifier = Modifier.weight(1f),
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
                style = monoStyle(10.5.sp, FontWeight.Medium, Ink3, 1.5.sp),
            )
            // Padded to a 44 dp tap target; same face and size as the
            // copyright, so the two share a baseline.
            Text(
                "NEED HELP?",
                modifier = Modifier
                    .clickable(role = Role.Button) { uriHandler.openUri(HelpUrl) }
                    .padding(vertical = 16.dp),
                style = monoStyle(10.5.sp, FontWeight.Medium, Teal, 1.5.sp),
            )
        }
    }
}
