import ComposeApp
import UIKit
import UserNotifications

@main
final class AppDelegate: UIResponder, UIApplicationDelegate {
    var window: UIWindow?

    private let playerHost = MPVPlayerHost()
    private let playerSystemHost = PlayerSystemHost()
    private let backgroundDownloadService = BackgroundDownloadService()
    private let downloadNotificationRoutes = HaloIosDownloadNotificationRoutes()
    // A normal launch gets the real sign-in. Only the literal "fake" selects the
    // hermetic host, so a typo or a missing launch env fails towards production
    // auth rather than towards a build that can never sign in.
    private let authHost: HaloIosAuthHost = {
        if ProcessInfo.processInfo.environment["HALO_AUTH_HOST"] == "fake" {
            return FakeAuthHost()
        }
        return OidcAuthHost()
    }()

    func application(
        _ application: UIApplication,
        didFinishLaunchingWithOptions launchOptions: [UIApplication.LaunchOptionsKey: Any]? = nil
    ) -> Bool {
        // Before launch returns: a tap on a notice that launched Halo is
        // delivered to the delegate set by then.
        let notifications = UNUserNotificationCenter.current()
        notifications.delegate = self
        notifications.setNotificationCategories([
            UNNotificationCategory(
                identifier: BackgroundDownloadService.readyCategory,
                actions: [
                    UNNotificationAction(
                        identifier: BackgroundDownloadService.playAction,
                        title: "Play",
                        options: [.foreground]
                    ),
                ],
                intentIdentifiers: [],
                options: []
            ),
        ])
        let window = UIWindow(frame: UIScreen.main.bounds)
        let env = ProcessInfo.processInfo.environment
        // The server the app was built for (HALO_SERVER_URL when Gradle built the
        // framework); the launch environment overrides it for tests.
        let initialServerUrl = env["HALO_SERVER_URL"] ?? MainViewControllerKt.builtInServerUrl()
        // Media bases seed the player shell's harness fields. The local base has
        // no portable default (it names files on the machine running the tests),
        // so it is env-only and blank otherwise.
        let mediaHttpBase = env["HALO_MEDIA_HTTP_BASE"] ?? "http://127.0.0.1:18787/media"
        let mediaLocalBase = env["HALO_MEDIA_LOCAL_BASE"] ?? ""
        let composeController = MainViewControllerKt.MainViewController(
            authHost: authHost,
            playerHost: playerHost,
            playerSystemHost: playerSystemHost,
            backgroundDownloadHost: backgroundDownloadService,
            downloadNotificationRoutes: downloadNotificationRoutes,
            initialServerUrl: initialServerUrl,
            mediaHttpBase: mediaHttpBase,
            mediaLocalBase: mediaLocalBase,
            // UI-test escape hatch: a Keychain session survives reinstall and
            // would strand suites that expect the login form.
            resetPersistedSession: env["HALO_RESET_SESSION"] == "1"
        )
        window.rootViewController = PlayerRootViewController(
            contentController: composeController,
            systemHost: playerSystemHost
        )
        window.makeKeyAndVisible()
        self.window = window
        // The OIDC host anchors its ASWebAuthenticationSession sheet to the key
        // window; the fake host ignores this.
        (authHost as? OidcAuthHost)?.anchorWindow = window
        return true
    }

    func application(
        _ application: UIApplication,
        handleEventsForBackgroundURLSession identifier: String,
        completionHandler: @escaping () -> Void
    ) {
        guard identifier == BackgroundDownloadService.sessionIdentifier else {
            completionHandler()
            return
        }
        backgroundDownloadService.retainBackgroundCompletionHandler(completionHandler)
    }
}

extension AppDelegate: UNUserNotificationCenterDelegate {
    func userNotificationCenter(
        _ center: UNUserNotificationCenter,
        didReceive response: UNNotificationResponse,
        withCompletionHandler completionHandler: @escaping () -> Void
    ) {
        defer { completionHandler() }
        let userInfo = response.notification.request.content.userInfo
        // Only the download notices carry a job id; anything else is not ours.
        guard let jobId = userInfo[BackgroundDownloadService.jobIdKey] as? String else { return }
        if response.actionIdentifier == BackgroundDownloadService.playAction {
            downloadNotificationRoutes.playDownload(jobId: jobId)
        } else if response.actionIdentifier == UNNotificationDefaultActionIdentifier {
            downloadNotificationRoutes.openDownloads()
        }
    }
}
