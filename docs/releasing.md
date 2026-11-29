# Releasing Whisku

The apps update themselves from this repository's **latest GitHub release** (never from upstream):

| | Looks for | Installs it only if |
|---|---|---|
| macOS | `Whisku-macOS-universal.zip` | it has exactly the listed size, and `Whisku.app` inside is signed as `app.whisku` with the same certificate as the running app |
| Windows | `Whisku-Windows-x64.exe` | it has exactly the listed size and is a Windows program (`MZ`) |

Whisku was called Whiskerkey up to v1.0.2, and the apps still accept the old file names
(`Whiskerkey-macOS-universal.zip` with `Whiskerkey.app`, `Whiskerkey-Windows-x64.exe`). Up to v1.1.0 the
Mac app was `com.whiskerkey.app`, signed with "Whiskerkey Code Signing"; v1.1.0 also trusted the new
"Whisku Code Signing" certificate and `app.whisku` (`nextCertificates` in `Sources/AppDelegate.swift`),
so it could update itself to v1.2.0. To change the certificate again, use the same two steps. Only Cat
Link's protocol still says `whiskerkey` (and codes start with `WK-`), so links keep working.

A release is "newer" when its tag has larger numbers: `v1.0.1` > `v1.0.0`. KuroCat's old releases
(`v1.3.3-mmccqq.N`) are never offered to Whisku, even though their numbers are higher.

## Making a release

1. Bump the version in **both** places, to the same value. A release usually raises only the last number
   (1.4.0 → 1.4.1 → 1.4.2 …); a big update raises the middle one (1.3.0 → 1.4.0, the settings window):
   - `Resources/Info.plist` → `CFBundleShortVersionString` (edit the text; `PlistBuddy -c Set` reformats the file)
   - `windows/src/main.cpp` → `APP_VERSION`
2. Add a `## v<version> — <date>` section at the top of `RELEASE_NOTES.md`: a short, general summary in 中文,
   then English after a `---` line. It becomes the release notes, which people see when they click
   「打开下载页」 in the update prompt, so keep it general (no step-by-step details). If the section is already
   there as `— unreleased`, replace that with the date.
   The detailed `CHANGELOG.md` (中文) and `CHANGELOG.en.md` (English) are kept up to date too, but only on
   this Mac: they're in `.gitignore`.
3. Commit, merge to `main` and push.
4. On the Mac that holds the "Whisku Code Signing" certificate, run:

   ```bash
   scripts/release.sh
   ```

   It builds and checks the Mac app, pushes the tag `v<version>`, waits for
   `.github/workflows/release.yml` to build and test the Windows exe, downloads it, and publishes the
   release with both files. Then it moves the `Whisku.app` it built to the Trash, so the installed
   app downloads the update instead of offering to switch to that copy. Try `scripts/release.sh --dry-run`
   first: it runs every check and the Mac build without tagging or publishing.

The signing certificate (created by `scripts/create-macos-signing-cert.sh`, backup in
`~/Whisku-signing`) must never be uploaded. That's why the Mac build is made locally: an update
signed any other way would make macOS forget the Input Monitoring permission, and the app refuses to
install it.

## Testing with Whisku Dev (Mac)

`scripts/dev.sh` builds this folder as **Whisku Dev** (`app.whisku.dev`), installs it as
`/Applications/Whisku Dev.app` and starts it, next to the installed Whisku. It's a separate app to macOS:

- its own settings, copied once from Whisku (except Cat Link's code, so the two don't link to each other),
  and its cat starts to the left of Whisku's;
- its own Input Monitoring permission (macOS asks once; rebuilds keep it, same certificate);
- no update checks, no migrations, no automatic Claude Code hook setup, its own start-at-login entry.
  Claude Code bubbles show on both cats.
- "DEV" next to its menu bar cat and a 🧪 line in its menu.

Run `scripts/dev.sh` again after each change. `scripts/dev.sh --remove` moves it to the Trash and deletes its
settings. A plain `./build.sh` (and `scripts/release.sh`) still builds the real Whisku.app (`app.whisku`).
