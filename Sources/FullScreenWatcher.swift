import AppKit

// Keeps the cats out of full-screen apps (IINA, a full-screen YouTube video, Keynote, …) while
// Settings › General › "Show over full-screen games and apps" is off. Leaving the window out of full-screen
// Spaces isn't enough: a non-activating panel that joins all Spaces still shows up over them (seen with IINA
// on macOS 26). So Whisku checks which app is in front and whether one of its windows covers the whole
// screen the cat is on, and takes the cats off screen until it doesn't. It only reads window sizes, which
// needs no screen-recording permission (never what's in them).

enum FullScreenDetector {
    /// The frontmost app (not Whisku) has a window that covers all of `screen`, menu bar included.
    static func frontAppFillsScreen(_ screen: NSScreen) -> (Bool, String) {
        guard let front = NSWorkspace.shared.frontmostApplication,
              front.processIdentifier != ProcessInfo.processInfo.processIdentifier,
              let windows = CGWindowListCopyWindowInfo([.optionOnScreenOnly, .excludeDesktopElements], kCGNullWindowID) as? [[String: Any]]
        else { return (false, "") }
        // Window bounds use top-left coordinates from the main display; AppKit's screen frames are bottom-left.
        let mainHeight = NSScreen.screens.first?.frame.height ?? screen.frame.height
        let f = screen.frame
        let screenRect = CGRect(x: f.minX, y: mainHeight - f.maxY, width: f.width, height: f.height).insetBy(dx: 1, dy: 1)
        let menuLevel = Int(CGWindowLevelForKey(.mainMenuWindow))
        for info in windows {
            guard (info[kCGWindowOwnerPID as String] as? pid_t) == front.processIdentifier,
                  let layer = info[kCGWindowLayer as String] as? Int, layer >= 0, layer < menuLevel,
                  let boundsInfo = info[kCGWindowBounds as String] as? NSDictionary,
                  let bounds = CGRect(dictionaryRepresentation: boundsInfo as CFDictionary)
            else { continue }
            if bounds.contains(screenRect) { return (true, front.localizedName ?? "") }
        }
        return (false, "")
    }
}

final class FullScreenWatcher {
    /// Called when the cats should hide (true) or may show again (false).
    var onChange: ((Bool) -> Void)?
    /// The screen to watch: the one the cat is on.
    var screen: () -> NSScreen? = { NSScreen.main }
    private(set) var isHiding = false
    private var timer: Timer?
    private var observers: [NSObjectProtocol] = []

    func start() {
        let timer = Timer(timeInterval: 0.5, repeats: true) { [weak self] _ in self?.check() }
        RunLoop.main.add(timer, forMode: .common)
        self.timer = timer
        let center = NSWorkspace.shared.notificationCenter
        for name in [NSWorkspace.activeSpaceDidChangeNotification, NSWorkspace.didActivateApplicationNotification] {
            observers.append(center.addObserver(forName: name, object: nil, queue: .main) { [weak self] _ in
                // Full-screen transitions take a moment: look now and once more after they settle.
                self?.check()
                DispatchQueue.main.asyncAfter(deadline: .now() + 0.8) { self?.check() }
            })
        }
        check()
    }

    func check() {
        var hide = false
        var app = ""
        if !CatSettings.shared.fullScreenOverlay, let screen = screen() {
            (hide, app) = FullScreenDetector.frontAppFillsScreen(screen)
        }
        guard hide != isHiding else { return }
        isHiding = hide
        SettingsWindow.devLog(hide ? "full screen: hiding the cats (\(app))" : "full screen: showing the cats again")
        onChange?(hide)
    }
}
