import Foundation

// "Whisku Dev": a test build made with `./build.sh --dev` (or `scripts/dev.sh`), so a new version can run
// next to the installed Whisku for comparison. It's its own app to macOS (app.whisku.dev, so its own
// settings and its own Input Monitoring permission), and it leaves the real Whisku alone: no update
// checks, no migrations from KuroCat/Whiskerkey, no automatic Claude Code hook setup, and its own
// start-at-login entry. Claude Code bubbles show on both cats, since both listen for the same events.

enum DevBuild {
    /// True in "Whisku Dev" (build.sh --dev sets WhiskuDevBuild in its Info.plist).
    static let isDev = Bundle.main.object(forInfoDictionaryKey: "WhiskuDevBuild") as? Bool ?? false

    static let releaseBundleID = "app.whisku"
    private static let copiedKey = "Whisku.DevCopiedReleaseSettings"
    /// Never copied: Cat Link's code, on/off and pause (the two copies would link to each other as
    /// two "friends").
    static let keysNotCopied: Set<String> = ["Whisku.LinkCode", "Whisku.LinkEnabled", "Whisku.LinkPaused"]

    /// How far left of the real cat the dev cat starts, so they don't overlap.
    static var catShiftX: CGFloat { -(CatPhysics.canvasSize.width * CatSettings.shared.scale + 24) }

    /// Once: start from the installed Whisku's settings (see keysNotCopied), with the cat moved left.
    static func copyReleaseSettingsOnce(from release: [String: Any]? = UserDefaults.standard.persistentDomain(forName: releaseBundleID),
                                        into defaults: UserDefaults = .standard) {
        guard !defaults.bool(forKey: copiedKey) else { return }
        defaults.set(true, forKey: copiedKey)
        guard let release else { return }
        for (key, value) in release where key.hasPrefix("Whisku.") && !keysNotCopied.contains(key) {
            defaults.set(value, forKey: key)
        }
        if let x = release["Whisku.PosX"] as? Double {
            let scale = release["Whisku.Scale"] as? Double ?? 1
            defaults.set(x - (Double(CatPhysics.canvasSize.width) * scale + 24), forKey: "Whisku.PosX")
        }
    }
}
