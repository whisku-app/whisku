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
   this Mac, in the feature agent's `notes/` (never in the repo).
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

The Mac program in the zip has its function names stripped (`build.sh`), so a crash log from it shows only
addresses. `scripts/release.sh` keeps the program with the names in `dist/symbols/<version>/` on this Mac
(with `uuids.txt`, which matches the UUIDs a crash log lists). To read a crash log line, use `lldb`, which reads
the file itself:

```bash
lldb --batch -o "target create --arch arm64 dist/symbols/<version>/Whisku" -o "image lookup -a <file address>"
```

The file address is the crash address − the load address + 0x100000000. `atos` may show only addresses: macOS
seems to remember a program's names by its UUID, from the first copy it read, and on this Mac that may be the
stripped app.

The signing certificate (created by `scripts/create-macos-signing-cert.sh`, backup in
`~/Whisku-signing`) must never be uploaded. That's why the Mac build is made locally: an update
signed any other way would make macOS forget the Input Monitoring permission, and the app refuses to
install it.

## Testing with the test copies (Mac)

`scripts/dev.sh <copy>` builds this folder as one of four test copies, one per agent, installs it in
`/Applications` and starts it, next to the installed Whisku: `dev` is **Whisku Dev** (`app.whisku.dev`, the
default), `arch` **Whisku Arch**, `test` **Whisku Test** and `promo` **Whisku Promo** (`app.whisku.dev.<copy>`).
The list is in `scripts/dev-copy.sh`. Each copy is a separate app to macOS:

- its own settings, copied once from Whisku (except Cat Link's code, so the copies don't link to each other),
  and its cat starts one, two, three or four cats to the left of Whisku's;
- its own Input Monitoring permission (macOS asks once per copy; rebuilds keep it, same certificate);
- no update checks, no migrations, no automatic Claude Code hook setup, its own start-at-login entry and logs
  (`~/Library/Logs/<copy name> hooks.log`, `… settings.log`). Claude Code bubbles show on every cat.
- its label (DEV, ARCH, TEST or PROMO) next to its menu bar cat, a 🧪 line in its menu, and the branch and
  commit it was built from in Settings › About.

Test copies are stripped like the release, so a profiler (`sample`, Instruments) shows no function names in them.
To profile, build the copy with the names left in: `WHISKU_NO_STRIP=1 scripts/dev.sh <copy>`. If a stripped build
of the same code was profiled first, the names may still be missing, for the same reason as with `atos` above;
profile the no-strip build first, or after changing the code.

Run `scripts/dev.sh <copy>` again after each change. `scripts/dev.sh --stop <copy>` quits it, and
`scripts/dev.sh --remove <copy>` moves it to the Trash and deletes its settings. A plain `./build.sh` (and
`scripts/release.sh`) still builds the real Whisku.app (`app.whisku`).
