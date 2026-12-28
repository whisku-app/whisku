import AppKit
import UniformTypeIdentifiers

/// The looks the user has added: `.whiskulook` (or `.json`) files in the looks folder. Import… copies a file there
/// after checking it; an AI agent may save one there directly. The folder is read when Whisku starts and whenever
/// Settings opens, never watched or polled. Windows: windows/src/LookLibrary.hpp.
final class LookLibrary {
    static let shared = LookLibrary()

    struct Entry: Hashable {
        let file: String     // its name in the folder
        let name: String     // the look's own name, as shown
    }

    /// At most this many looks are listed (a folder with thousands of files can't slow Settings down).
    static let maxListed = 200
    private static let selectedKey = "Whisku.Look"

    private(set) var entries: [Entry] = []
    private var looks: [String: Look] = [:]

    /// Self-tests only: a scratch folder instead of the real one.
    var testFolder: URL?

    /// ~/Library/Application Support/Whisku/Looks (a test copy uses its own name, so it never shares the real one's).
    var folder: URL {
        if let testFolder { return testFolder }
        let base = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0]
        return base.appendingPathComponent(DevBuild.isDev ? DevBuild.name : "Whisku", isDirectory: true)
            .appendingPathComponent("Looks", isDirectory: true)
    }

    /// The file of the look the cat wears (nil only if there's none to wear: the folder can't be written).
    var selected: String? {
        get { testFolder != nil ? testSelected : UserDefaults.standard.string(forKey: Self.selectedKey) }
        set {
            if testFolder != nil { testSelected = newValue; return }
            if DevBuild.isDev && newValue != selected {   // test copies: which code put on which look
                SettingsWindow.devLog("look worn: \(newValue ?? "none"), from " + Thread.callStackSymbols.dropFirst().prefix(3).joined(separator: " < "))
            }
            if let newValue { UserDefaults.standard.set(newValue, forKey: Self.selectedKey) }
            else { UserDefaults.standard.removeObject(forKey: Self.selectedKey) }
        }
    }
    private var testSelected: String?

    /// Whether the four built-in cats have been saved as looks (makeBuiltinLooks).
    var builtinsMade: Bool {
        get { testFolder != nil ? testBuiltinsMade : UserDefaults.standard.bool(forKey: Self.builtinsKey) }
        set { if testFolder != nil { testBuiltinsMade = newValue } else { UserDefaults.standard.set(newValue, forKey: Self.builtinsKey) } }
    }
    private var testBuiltinsMade = false
    private static let builtinsKey = "Whisku.BuiltinLooksMade"

    /// Every cat is a look file: the four built-in cats are saved in the folder as looks of their own (only their base
    /// cat and eye color: the pattern still comes from Whisku), named in Whisku's language. AppDelegate.applySelectedLook
    /// does it at the first start, and again whenever the folder has no looks. `eye`: each cat's eye color.
    /// A cat whose file, or another look of only its base (and an eye color), is already there is skipped (Whisku's
    /// settings may have been reset while the folder stayed). Whisku remembers each cat's file (builtinFiles).
    func makeBuiltinLooks(eye: (CatCoatTheme) -> EyeColorTheme) {
        var all = true
        var files = builtinFiles
        for coat in CatCoatTheme.allCases {
            let file = coat.lookName + ".whiskulook"
            if let there = looks[file] != nil ? file
                : entries.first(where: { looks[$0.file].map { Self.isOnlyBase($0, coat) } ?? false })?.file {
                if files[coat.lookBase.rawValue] == nil { files[coat.lookBase.rawValue] = there }
                continue
            }
            if let made = createOwn(base: coat.lookBase, name: coat.lookName, colors: [(.eyes, eye(coat).lookColor)]) {
                files[coat.lookBase.rawValue] = made
            } else {
                all = false
            }
        }
        builtinFiles = files
        if all { builtinsMade = true }
    }

    private static func isOnlyBase(_ look: Look, _ coat: CatCoatTheme) -> Bool {
        look.base == coat.lookBase && look.parts.isEmpty && look.colors.keys.allSatisfy { $0 == .eyes }
    }

    // MARK: The built-in cats' defaults (Settings › Cat's Return to default)

    /// The file of each built-in cat's look, by base ("black", "siamese", …), so Whisku knows which looks have a default
    /// to go back to. Kept in Whisku's settings.
    private static let builtinFilesKey = "Whisku.BuiltinLookFiles"
    private var testBuiltinFiles: [String: String] = [:]
    private var builtinFiles: [String: String] {
        get { testFolder != nil ? testBuiltinFiles : (UserDefaults.standard.dictionary(forKey: Self.builtinFilesKey) as? [String: String] ?? [:]) }
        set { if testFolder != nil { testBuiltinFiles = newValue } else { UserDefaults.standard.set(newValue, forKey: Self.builtinFilesKey) } }
    }

    /// The built-in cats saved before Whisku kept their files (a test copy of the first build) are found by name.
    func findBuiltinLooks() {
        var files = builtinFiles
        for coat in CatCoatTheme.allCases where files[coat.lookBase.rawValue].flatMap({ looks[$0] }) == nil {
            let file = coat.lookName + ".whiskulook"
            if looks[file]?.base == coat.lookBase { files[coat.lookBase.rawValue] = file }
        }
        if files != builtinFiles { builtinFiles = files }
    }

    // MARK: Looks that come with Whisku besides the four cats (shared/default-looks/: TenMillion, Huahua)

    /// Each extra look: its key in builtinFiles ("look:<name>"), its name, its file's text and the look itself.
    private static let extras: [(key: String, name: String, text: String, look: Look)] = BuiltinLooks.extras.compactMap { e in
        LookCheck.check(Array(e.text.utf8)).look.map { ("look:" + e.name, e.name, e.text, $0) }
    }

    /// Saves the extra looks into the folder, each once and named in Whisku's language, like the four cats (Whisku
    /// remembers it in builtinFiles, so one deleted in Finder doesn't come back), or all again (`again`: the folder had
    /// no looks). A look already there with the same base and paint, under its own name or its name in Whisku's
    /// language, is used as it is, with its own colors (an imported copy, maybe recolored: Return to default gives it
    /// these).
    func makeExtraLooks(again: Bool) {
        var files = builtinFiles
        for extra in Self.extras where again || files[extra.key] == nil {
            let name = Self.localName(of: extra.name)
            if let there = entries.first(where: { looks[$0.file].map { [extra.name, name].contains($0.name) && $0.base == extra.look.base && $0.parts == extra.look.parts } ?? false })?.file {
                files[extra.key] = there
            } else if let made = saveNew(Data(Self.text(of: extra.text, named: name, own: extra.name).utf8), name: name) {
                files[extra.key] = made
            }
        }
        if files != builtinFiles { builtinFiles = files }
    }

    /// An extra look's name in Whisku's language (花花 and 一千万 in Chinese).
    private static func localName(of name: String) -> String {
        switch name {
        case "Huahua": return Loc.lookHuahua
        case "TenMillion": return Loc.lookTenMillion
        default: return name
        }
    }

    /// An extra look's file with `name` as its name (the file as it came when that's its `own` name).
    private static func text(of text: String, named name: String, own: String) -> String {
        guard name != own, case .success(var members) = LookJSON.parse(Array(text.utf8)),
              let at = members.firstIndex(where: { $0.key == "name" }) else { return text }
        members[at].value = .string(name)
        return LookJSON.write(members)
    }

    private static func sameLook(_ a: Look, _ b: Look) -> Bool { a.base == b.base && a.parts == b.parts && a.colors == b.colors }

    /// The extra look in `file`, if it's one: the file Whisku saved it as, still with its base and paint (another look
    /// imported under that file name later isn't it; recolored, it still is).
    private func builtinExtra(of file: String) -> (key: String, name: String, text: String, look: Look)? {
        guard let look = looks[file] else { return nil }
        return Self.extras.first { builtinFiles[$0.key] == file && $0.look.base == look.base && $0.look.parts == look.parts }
    }

    /// Whether `file` is one of the looks that come with Whisku (the four cats and the extras): Settings has no Delete
    /// for them.
    func isBuiltin(_ file: String) -> Bool { builtinCoat(of: file) != nil || builtinExtra(of: file) != nil }

    /// The built-in cat whose look is in `file`, if it's one of the four.
    func builtinCoat(of file: String) -> CatCoatTheme? {
        CatCoatTheme.allCases.first { builtinFiles[$0.lookBase.rawValue] == file && looks[file]?.base == $0.lookBase }
    }

    /// Whether `file` is a built-in look that isn't as it came (a cat: its base cat and own eye color, nothing else; an
    /// extra look: its own base, paint and colors): in its file, or as `shown` (with the colors picked but not saved yet).
    func canReturnToDefault(_ file: String, shown: Look? = nil) -> Bool {
        guard let look = looks[file] else { return false }
        let changed: (Look) -> Bool
        if let coat = builtinCoat(of: file) {
            changed = { !$0.parts.isEmpty || $0.colors != [.eyes: coat.defaultEye.lookColor] }
        } else if let extra = builtinExtra(of: file) {
            changed = { !Self.sameLook($0, extra.look) }
        } else {
            return false
        }
        return [look, shown].contains { $0.map(changed) ?? false }
    }

    /// Writes a built-in look's default back into its file (keeping the look's name; an extra look gets its paint and
    /// colors as they came), on the folder's queue: after a Save still being written, so the default wins. The list takes the new
    /// look without reading the folder again. `done` (on the main thread) gets false if it couldn't be written.
    func returnToDefault(_ file: String, done: @escaping (Bool) -> Void) {
        guard let look = looks[file] else { done(false); return }
        let data: Data
        if let coat = builtinCoat(of: file) {
            let members: [(key: String, value: LookJSON.Value)] = [
                (key: "whiskuLook", value: .number(1)), (key: "name", value: .string(look.name)), (key: "base", value: .string(coat.lookBase.rawValue)),
                (key: "colors", value: .object([(key: LookColorKey.eyes.rawValue, value: .string(coat.defaultEye.lookColor.hex))]))]
            data = Data(LookJSON.write(members).utf8)
        } else if let extra = builtinExtra(of: file) {
            data = Data(Self.text(of: extra.text, named: look.name, own: extra.name).utf8)   // its name stays
        } else {
            done(false); return
        }
        guard let fresh = LookCheck.check(Array(data)).look else { done(false); return }
        let url = folder.appendingPathComponent(file)
        LookLibrary.scanQueue.async { [weak self] in
            let ok = (try? data.write(to: url, options: .atomic)) != nil
            DispatchQueue.main.async {
                if ok, let self {
                    self.version += 1   // a read of the folder already under way is older than this file
                    self.looks[file] = fresh
                }
                done(ok)
            }
        }
    }

    /// The look to wear when none is chosen, or the worn one is gone: Huahua for someone new to Whisku (`firstStart`);
    /// else a plain look on `coat`'s base (its built-in look, unless that was deleted), else any look on that base, else
    /// the first in the list.
    func preferred(for coat: CatCoatTheme, firstStart: Bool = false) -> String? {
        if firstStart, let huahua = builtinFiles["look:Huahua"], looks[huahua] != nil { return huahua }
        let onBase = entries.filter { looks[$0.file]?.base == coat.lookBase }
        return (onBase.first { looks[$0.file]?.parts.isEmpty == true } ?? onBase.first ?? entries.first)?.file
    }

    func look(_ file: String) -> Look? { looks[file] }

    static func isLookFile(_ name: String) -> Bool {
        let lower = name.lowercased()
        return lower.hasSuffix(".whiskulook") || lower.hasSuffix(".json")
    }

    /// Reads the folder again. Files that aren't looks, or have errors, are left out.
    func reload() {
        version += 1
        let found = LookLibrary.scan(folder, keep: selected)
        entries = found.entries
        looks = found.looks
    }

    /// Reads the folder again off the main thread (checking up to 400 files can take a while), then updates the list
    /// and its looks together on the main thread, and calls `done`. Calls made while one is
    /// running are folded into one more read when it ends.
    func reloadInBackground(_ done: @escaping () -> Void) {
        reloadWaiters.append(done)
        guard !reloading else { reloadAgain = true; return }
        startScan()
    }

    /// One read of the folder for everyone waiting. If the list changed meanwhile (a delete, an import) or more calls
    /// came, exactly one more read follows, still for all of them (the callbacks stay together).
    private func startScan() {
        reloading = true
        reloadAgain = false
        scansStarted += 1
        let dir = folder, started = version, keep = selected
        LookLibrary.scanQueue.async { [weak self] in
            let found = LookLibrary.scan(dir, keep: keep)
            DispatchQueue.main.async {
                guard let self else { return }
                if self.version != started || self.reloadAgain { self.startScan(); return }
                self.reloading = false
                self.version += 1
                self.entries = found.entries
                self.looks = found.looks
                let waiters = self.reloadWaiters
                self.reloadWaiters = []
                for d in waiters { d() }
            }
        }
    }
    private var reloading = false, reloadAgain = false
    /// Reads of the folder started by reloadInBackground (for the self-test).
    private(set) var scansStarted = 0
    /// Counts changes to the list made on the main thread.
    private var version = 0
    private var reloadWaiters: [() -> Void] = []
    static let scanQueue = DispatchQueue(label: "app.whisku.look-library", qos: .userInitiated)

    /// The looks in `dir`: at most maxListed, and at most twice that many files read (broken ones count too), and
    /// `keep` (the worn look) even past that.
    static func scan(_ dir: URL, keep: String? = nil) -> (entries: [Entry], looks: [String: Look]) {
        let names = ((try? FileManager.default.contentsOfDirectory(atPath: dir.path)) ?? []).filter { isLookFile($0) && !$0.hasPrefix(".") }
        var list: [Entry] = [], loaded: [String: Look] = [:], tried: Set<String> = []
        func add(_ name: String) {
            tried.insert(name)
            if let look = LookCheck.read(path: dir.appendingPathComponent(name).path).look {
                list.append(Entry(file: name, name: look.name))
                loaded[name] = look
            }
        }
        for name in names.sorted() {
            guard list.count < maxListed, tried.count < maxListed * 2 else { break }
            add(name)
        }
        if let keep, names.contains(keep), !tried.contains(keep) { add(keep) }
        return (list.sorted { $0.name.localizedStandardCompare($1.name) == .orderedAscending }, loaded)
    }

    enum ImportResult {
        case added(Entry)
        case refused([LookProblem])
    }

    /// importFile off the main thread (a big file takes a while to check); `done` gets the result on the main thread.
    func importFileInBackground(_ url: URL, done: @escaping (ImportResult) -> Void) {
        let dir = folder
        LookLibrary.scanQueue.async {
            let result = LookLibrary.copyIn(url, to: dir)
            DispatchQueue.main.async {
                guard case .added = result.result else { done(result.result); return }
                // Only the new file changes the list: added without reading the whole folder again.
                if let (entry, look) = result.added, self.looks[entry.file] == nil {
                    self.version += 1
                    self.looks[entry.file] = look
                    self.entries = (self.entries + [entry]).sorted { $0.name.localizedStandardCompare($1.name) == .orderedAscending }
                }
                done(result.result)
            }
        }
    }

    /// Checks a file and copies it into `dir`; what to add to the list if it was added.
    private static func copyIn(_ url: URL, to dir: URL) -> (result: ImportResult, added: (Entry, Look)?) {
        let read = LookCheck.readBytes(path: url.path)
        guard let bytes = read.bytes else { return (.refused(read.problem.map { [$0] } ?? []), nil) }
        let (look, problems) = LookCheck.check(bytes)
        guard let look else { return (.refused(problems.filter { $0.level == .error }), nil) }
        let fm = FileManager.default
        let data = Data(bytes)
        do {
            try fm.createDirectory(at: dir, withIntermediateDirectories: true)
            var stem = url.deletingPathExtension().lastPathComponent
                .components(separatedBy: CharacterSet(charactersIn: "/\\:*?\"<>|").union(.controlCharacters)).joined()
                .trimmingCharacters(in: .whitespaces)
            if stem.count > 60 { stem = String(stem.prefix(60)) }
            if stem.isEmpty || stem.hasPrefix(".") { stem = "Look" }
            var name = stem + ".whiskulook"
            var n = 2
            while fm.fileExists(atPath: dir.appendingPathComponent(name).path) {
                if fm.contents(atPath: dir.appendingPathComponent(name).path) == data { break }
                name = "\(stem) \(n).whiskulook"
                n += 1
            }
            let target = dir.appendingPathComponent(name)
            if !fm.fileExists(atPath: target.path) { try data.write(to: target, options: .atomic) }
            let entry = Entry(file: name, name: look.name)
            return (.added(entry), (entry, look))
        } catch {
            return (.refused([LookProblem(level: .error, code: "file", path: "", detail: "can't copy the file into the looks folder")]), nil)
        }
    }

    /// Checks a file and copies it into the folder (under a new name if one is taken by a different file): copyIn, as
    /// importFileInBackground uses, then the folder read again.
    func importFile(_ url: URL) -> ImportResult {
        let r = LookLibrary.copyIn(url, to: folder)
        if case .added = r.result { reload() }
        return r.result
    }

    /// Settings › Cat's color row (Save): `changes` (nil: taken out) in a look's file, everything else in it kept (a
    /// changed color keeps its place). The new file must still be a valid look. False if it couldn't be written.
    @discardableResult
    func setColor(_ key: LookColorKey, _ color: LookColor?, in file: String) -> Bool { setColors([(key, color)], in: file) }

    @discardableResult
    func setColors(_ changes: [(LookColorKey, LookColor?)], in file: String) -> Bool {
        guard LookLibrary.writeColors(changes, to: folder.appendingPathComponent(file)) else { return false }
        reload()
        return true
    }

    /// setColors off the main thread: the file is read, changed, checked and written on the folder's queue (after any
    /// read of the folder already queued, and before the next), then the list is read again; `done` runs on the main
    /// thread once the list has the new file.
    func setColorsInBackground(_ changes: [(LookColorKey, LookColor?)], in file: String, done: @escaping (Bool) -> Void) {
        let url = folder.appendingPathComponent(file)
        LookLibrary.scanQueue.async { [weak self] in
            let ok = LookLibrary.writeColors(changes, to: url)
            DispatchQueue.main.async {
                guard let self else { return }
                self.version += 1   // a read of the folder already under way is older than this file
                self.reloadInBackground { done(ok) }
            }
        }
    }

    /// The look file at `url` with these colors changed (in place; new ones after "base"), checked and written.
    private static func writeColors(_ changes: [(LookColorKey, LookColor?)], to url: URL) -> Bool {
        guard let bytes = LookCheck.readBytes(path: url.path).bytes, case .success(var members) = LookJSON.parse(bytes) else { return false }
        var colors: [(key: String, value: LookJSON.Value)] = []
        let at = members.firstIndex { $0.key == "colors" }
        if let at, case .object(let own) = members[at].value { colors = own }
        for (key, color) in changes {
            if let color, let i = colors.firstIndex(where: { $0.key == key.rawValue }) {
                colors[i].value = .string(color.hex)   // a changed color keeps its place
            } else {
                colors.removeAll { $0.key == key.rawValue }
                if let color { colors.append((key: key.rawValue, value: .string(color.hex))) }
            }
        }
        if let at {
            if colors.isEmpty { members.remove(at: at) } else { members[at].value = .object(colors) }
        } else if !colors.isEmpty {
            let afterBase = members.firstIndex { $0.key == "base" }.map { $0 + 1 } ?? members.count
            members.insert((key: "colors", value: .object(colors)), at: afterBase)
        }
        let data = Data(LookJSON.write(members).utf8)
        return LookCheck.check(Array(data)).look != nil && (try? data.write(to: url, options: .atomic)) != nil
    }

    /// One look file in the folder, read and checked now (at launch: the worn look, before the rest of the folder).
    func readLook(_ file: String) -> Look? {
        guard !file.contains("/") else { return nil }
        return LookCheck.read(path: folder.appendingPathComponent(file).path).look
    }

    /// A new look of just `base` and `colors` (a built-in cat's: makeBuiltinLooks), saved in the folder under `name`
    /// (" 2", " 3"… if the file name is taken). Its file, or nil if it couldn't be written.
    func createOwn(base: LookBase, name: String, colors: [(LookColorKey, LookColor)]) -> String? {
        var members: [(key: String, value: LookJSON.Value)] = [
            (key: "whiskuLook", value: .number(1)), (key: "name", value: .string(name)), (key: "base", value: .string(base.rawValue))]
        if !colors.isEmpty { members.append((key: "colors", value: .object(colors.map { (key: $0.0.rawValue, value: .string($0.1.hex)) }))) }
        let data = Data(LookJSON.write(members).utf8)
        guard LookCheck.check(Array(data)).look != nil else { return nil }
        return saveNew(data, name: name)
    }

    /// Saves `data` (a checked look) as a new file named after `name` (" 2", " 3"… if the file name is taken). Its file,
    /// or nil if it couldn't be written.
    private func saveNew(_ data: Data, name: String) -> String? {
        let fm = FileManager.default
        var stem = name.components(separatedBy: CharacterSet(charactersIn: "/\\:*?\"<>|").union(.controlCharacters)).joined()
            .trimmingCharacters(in: .whitespaces)
        if stem.isEmpty || stem.hasPrefix(".") { stem = "Look" }
        var file = stem + ".whiskulook"
        var n = 2
        while fm.fileExists(atPath: folder.appendingPathComponent(file).path) { file = "\(stem) \(n).whiskulook"; n += 1 }
        do {
            try fm.createDirectory(at: folder, withIntermediateDirectories: true)
            try data.write(to: folder.appendingPathComponent(file), options: .atomic)
        } catch { return nil }
        reload()
        return file
    }

    /// Moves a look's file to the Trash. The list loses it without reading the folder again.
    func delete(_ file: String) {
        try? FileManager.default.trashItem(at: folder.appendingPathComponent(file), resultingItemURL: nil)
        if selected == file { selected = nil }
        if builtinFiles.values.contains(file) { builtinFiles = builtinFiles.filter { $0.value != file } }
        version += 1   // a read of the folder already under way still has it
        entries.removeAll { $0.file == file }
        looks[file] = nil
    }

    /// `Whisku --look-library-selftest <tests/looks>`: Import… and the list, in a scratch folder (never the real one).
    /// The same cases as the Windows app's lookLibrarySelfTest.
    static func runSelfTest(arguments: [String]) -> Never {
        guard let idx = arguments.firstIndex(of: "--look-library-selftest"), idx + 1 < arguments.count else {
            print("usage: Whisku --look-library-selftest <folder>")
            exit(2)
        }
        let fixtures = URL(fileURLWithPath: arguments[idx + 1])
        var failures = 0
        func expect(_ ok: Bool, _ what: String) {
            print((ok ? "PASS  " : "FAIL  ") + what)
            if !ok { failures += 1 }
        }
        /// Runs the main thread until `done` (background work calls back there), at most 5 s.
        func wait(until done: () -> Bool) {
            let deadline = Date().addingTimeInterval(5)
            while !done() && Date() < deadline { RunLoop.main.run(until: Date().addingTimeInterval(0.01)) }
        }
        let fm = FileManager.default
        let scratch = fm.temporaryDirectory.appendingPathComponent("whisku-look-library-test-\(getpid())")
        let dir = scratch.appendingPathComponent("Looks"), other = scratch.appendingPathComponent("other")
        try? fm.createDirectory(at: dir, withIntermediateDirectories: true)
        try? fm.createDirectory(at: other, withIntermediateDirectories: true)
        let library = LookLibrary()
        library.testFolder = dir
        func file(_ result: ImportResult) -> String? { if case .added(let e) = result { return e.file }; return nil }
        var names: String { library.entries.map(\.name).joined(separator: ", ") }

        let a = file(library.importFile(fixtures.appendingPathComponent("ok-mochi.whiskulook")))
        expect(a == "ok-mochi.whiskulook" && library.entries.count == 1 && library.entries.first?.name == "Mochi",
               "Import copies a look into the folder and lists it by its name")
        let again = file(library.importFile(fixtures.appendingPathComponent("ok-mochi.whiskulook")))
        expect(again == a && library.entries.count == 1, "importing the same file again doesn't make a copy")
        _ = library.importFile(fixtures.appendingPathComponent("ok-minimal.whiskulook"))
        expect(names == "Mochi, Plain", "the list is sorted by name (\(names))")
        try? fm.copyItem(at: fixtures.appendingPathComponent("ok-everything.whiskulook"), to: other.appendingPathComponent("ok-mochi.whiskulook"))
        let second = file(library.importFile(other.appendingPathComponent("ok-mochi.whiskulook")))
        expect(second == "ok-mochi 2.whiskulook" && library.entries.count == 3, "a different file with a taken name gets \" 2\"")
        if case .refused(let problems) = library.importFile(fixtures.appendingPathComponent("bad-several.whiskulook")) {
            expect(problems.count == 4 && library.entries.count == 3, "a look with errors is refused, with every error")
        } else {
            expect(false, "a look with errors is refused, with every error")
        }
        try? fm.copyItem(at: fixtures.appendingPathComponent("bad-json-nan.whiskulook"), to: dir.appendingPathComponent("broken.whiskulook"))
        try? fm.copyItem(at: fixtures.appendingPathComponent("ok-minimal.whiskulook"), to: dir.appendingPathComponent("notes.txt"))
        library.reload()
        expect(library.entries.count == 3, "broken files and other files in the folder aren't listed")

        // Settings › Cat's color row writes into the look's file and keeps everything else in it.
        func json(_ file: String) -> [(key: String, value: LookJSON.Value)] {
            guard let b = fm.contents(atPath: dir.appendingPathComponent(file).path), case .success(let m) = LookJSON.parse(Array(b)) else { return [] }
            return m
        }
        func rest(_ file: String) -> String { LookJSON.compact(.object(json(file).filter { $0.key != "colors" })) }
        func colors(_ file: String, without key: String) -> String {
            guard let c = json(file).first(where: { $0.key == "colors" })?.value, case .object(let m) = c else { return "" }
            return LookJSON.compact(.object(m.filter { $0.key != key }))
        }
        func color(_ hex: UInt32) -> LookColor {
            LookColor(r: UInt8(hex >> 24 & 255), g: UInt8(hex >> 16 & 255), b: UInt8(hex >> 8 & 255), a: UInt8(hex & 255))
        }
        let mochi = "ok-mochi.whiskulook", everything = "ok-mochi 2.whiskulook", plain = "ok-minimal.whiskulook"
        let mochiBefore = LookJSON.compact(.object(json(mochi))), mochiRest = rest(mochi), mochiColors = colors(mochi, without: "mouth")
        let rose = color(0xC97C7CFF)
        expect(library.setColor(.mouth, rose, in: mochi) && library.look(mochi)?.colors[.mouth] == rose && rest(mochi) == mochiRest
               && colors(mochi, without: "mouth") == mochiColors && library.entries.count == 3, "a color set in a look's file keeps the rest of it")
        expect(library.setColor(.mouth, nil, in: mochi) && library.look(mochi)?.colors[.mouth] == nil
               && LookJSON.compact(.object(json(mochi))) == mochiBefore, "taking the color out again gives back the same look")
        let everythingRest = rest(everything), everythingColors = colors(everything, without: "nose")
        expect(library.setColor(.nose, color(0x2A252280), in: everything) && library.look(everything)?.colors[.nose] == color(0x2A252280)
               && rest(everything) == everythingRest && colors(everything, without: "nose") == everythingColors && everythingColors.contains("_note"),
               "comments, unknown keys and see-through colors stay")
        _ = library.setColor(.bodyOutline, color(0x9AA0A6FF), in: plain)
        let written = fm.contents(atPath: dir.appendingPathComponent(plain).path).map { String(decoding: $0, as: UTF8.self) }
        expect(written == "{\n  \"whiskuLook\": 1,\n  \"name\": \"Plain\",\n  \"base\": \"siamese\",\n  \"colors\": {\n    \"bodyOutline\": \"#9AA0A6\"\n  }\n}\n",
               "new colors go after the base, one member per line")
        expect(library.setColor(.bodyOutline, nil, in: plain) && json(plain).map(\.key) == ["whiskuLook", "name", "base"],
               "the colors are taken out when the last one goes")
        try? fm.copyItem(at: fixtures.appendingPathComponent("ok-numbers.whiskulook"), to: dir.appendingPathComponent("numbers.whiskulook"))
        let numbersRest = rest("numbers.whiskulook")
        expect(library.setColor(.nose, rose, in: "numbers.whiskulook") && library.look("numbers.whiskulook") != nil && rest("numbers.whiskulook") == numbersRest,
               "numbers are written back as the same numbers")
        expect(!library.setColor(.nose, rose, in: "missing.whiskulook"), "a missing file isn't written")
        let own = library.createOwn(base: .shorthair, name: "My Shorthair", colors: [(.bodyOutline, color(0x5C5F66FF))])
        let made = own.flatMap { library.look($0) }
        expect(own == "My Shorthair.whiskulook" && made?.name == "My Shorthair" && made?.base == .shorthair
               && made?.colors == [.bodyOutline: color(0x5C5F66FF)], "a built-in cat's own look is saved under its name")
        expect(library.createOwn(base: .shorthair, name: "My Shorthair", colors: [(.nose, rose)]) == "My Shorthair 2.whiskulook"
               && library.createOwn(base: .black, name: "A/B: c", colors: [(.mouth, rose)]) == "AB c.whiskulook" && library.entries.count == 7,
               "a taken name gets \" 2\", and the file name is made safe")

        // Every cat is a look file: the four built-in cats, saved in a folder of their own.
        let builtins = scratch.appendingPathComponent("Builtins")
        let fresh = LookLibrary()
        fresh.testFolder = builtins
        expect(!fresh.builtinsMade && fresh.preferred(for: .siamese) == nil, "an empty folder has no look to wear")
        fresh.makeBuiltinLooks { $0 == .siamese ? .iceCyan : $0.defaultEye }
        let bases = fresh.entries.compactMap { fresh.look($0.file) }.map { "\($0.base.rawValue):\($0.colors[.eyes]?.hex ?? "-"):\($0.parts.count)" }.sorted()
        expect(fresh.builtinsMade && fresh.entries.count == 4
               && bases == ["black:#C9F240:0", "orangeWhite:#C9F240:0", "shorthair:#D9AD55:0", "siamese:#73EBF5:0"],
               "the four built-in cats are saved as looks: base cat and eye color only (\(bases.joined(separator: " ")))")
        expect(fresh.entries.map(\.name).sorted() == CatCoatTheme.allCases.map(\.lookName).sorted()
               && !fresh.entries.contains { $0.name.contains("(") }, "they're named after the cats, without \"(…)\"")
        expect(fresh.preferred(for: .siamese).flatMap { fresh.look($0) }?.base == .siamese, "the look to wear is the one on the same cat")
        try? fm.copyItem(at: fixtures.appendingPathComponent("ok-mochi.whiskulook"), to: builtins.appendingPathComponent("a-mochi.whiskulook"))
        fresh.reload()
        expect(fresh.preferred(for: .classicBlack).flatMap { fresh.look($0) }?.parts.isEmpty == true, "a plain look comes before a painted one on the same cat")
        let count = fresh.entries.count
        fresh.builtinsMade = false
        fresh.makeBuiltinLooks { $0.defaultEye }
        expect(fresh.entries.count == count && fresh.builtinsMade, "making them again skips the cats already there (no \" 2\" copies)")

        // Return to default: Whisku knows the built-in cats' files and their defaults.
        let black = fresh.preferred(for: .classicBlack) ?? "", siameseFile = fresh.preferred(for: .siamese) ?? ""
        expect(fresh.builtinCoat(of: black) == .classicBlack && fresh.builtinCoat(of: siameseFile) == .siamese
               && fresh.builtinCoat(of: "a-mochi.whiskulook") == nil, "Whisku knows which files are the built-in cats")
        expect(!fresh.canReturnToDefault(black) && fresh.canReturnToDefault(siameseFile) && !fresh.canReturnToDefault("a-mochi.whiskulook"),
               "a built-in cat that isn't as it came can return to default (the Siamese with ice blue eyes), others not")
        let siameseName = fresh.look(siameseFile)?.name
        var returned: Bool?
        fresh.returnToDefault(siameseFile) { returned = $0 }
        wait { returned != nil }
        expect(returned == true && fresh.look(siameseFile)?.colors == [.eyes: EyeColorTheme.siameseBlue.lookColor]
               && fresh.look(siameseFile)?.name == siameseName && !fresh.canReturnToDefault(siameseFile)
               && LookCheck.read(path: builtins.appendingPathComponent(siameseFile).path).look?.colors == [.eyes: EyeColorTheme.siameseBlue.lookColor],
               "Return to default writes its default back, keeping its name")
        if let siamese = fresh.look(siameseFile) {
            var picked = siamese
            picked.colors[.nose] = rose
            expect(fresh.canReturnToDefault(siameseFile, shown: picked), "colors picked but not saved count as changed")
        }
        fresh.setColors([(.nose, rose), (.mouth, rose)], in: black)
        expect(fresh.canReturnToDefault(black), "saved color changes count as changed")
        // Return to default pressed while a Save is still being written: the Save lands first, the default wins.
        do {
            var saved: Bool?, back: Bool?
            fresh.setColorsInBackground([(.whiskers, rose)], in: black) { saved = $0 }
            fresh.returnToDefault(black) { back = $0 }
            wait { saved != nil && back != nil }
            RunLoop.main.run(until: Date().addingTimeInterval(0.2))   // the Save's read of the folder, if still to come
            let onDisk = LookCheck.read(path: builtins.appendingPathComponent(black).path).look
            expect(saved == true && back == true && onDisk?.colors == [.eyes: CatCoatTheme.classicBlack.defaultEye.lookColor]
                   && fresh.look(black)?.colors == onDisk?.colors,
                   "Return to default right after a Save: the default is in the file and the list")
            let draft = ColorDraft()
            if let look = fresh.look(black) {
                draft.set(.nose, rose, file: black, look: look)
                if let started = draft.startSaving() {
                    draft.dropAll()
                    draft.finishSaving(started.changes, file: black, ok: false)
                }
            }
            expect(draft.isEmpty && draft.savingFile == nil, "after Return to default, a Save that fails doesn't pick its colors again")
        }
        // The looks that come with Whisku besides the cats (TenMillion, Huahua): saved once, built-in, a default of their own.
        do {
            let before = fresh.entries.count
            fresh.makeExtraLooks(again: false)
            let extraFiles = BuiltinLooks.extras.compactMap { e in fresh.entries.first { $0.name == localName(of: e.name) }?.file }
            expect(fresh.entries.count == before + BuiltinLooks.extras.count && extraFiles.count == BuiltinLooks.extras.count
                   && extraFiles.allSatisfy(fresh.isBuiltin) && fresh.isBuiltin(black) && fresh.isBuiltin(siameseFile)
                   && !fresh.isBuiltin("a-mochi.whiskulook"),
                   "the extra looks are saved and, like the four cats, count as built-in (no Delete); others don't")
            expect(fresh.preferred(for: .classicBlack, firstStart: true).flatMap { fresh.look($0) }?.name == localName(of: "Huahua")
                   && fresh.preferred(for: .classicBlack) == black && fresh.preferred(for: .siamese) == siameseFile,
                   "someone new to Whisku starts with Huahua; others keep their cat")
            fresh.makeExtraLooks(again: false)
            expect(fresh.entries.count == before + BuiltinLooks.extras.count, "they're saved only once")
            if let file = extraFiles.first, let original = fm.contents(atPath: builtins.appendingPathComponent(file).path) {
                let untouched = !fresh.canReturnToDefault(file)
                fresh.setColors([(.nose, rose)], in: file)
                let changed = fresh.canReturnToDefault(file)
                var back: Bool?
                fresh.returnToDefault(file) { back = $0 }
                wait { back != nil }
                expect(untouched && changed && back == true && fm.contents(atPath: builtins.appendingPathComponent(file).path) == original
                       && !fresh.canReturnToDefault(file),
                       "an extra look changed can return to default: its file as it came")
                try? fm.removeItem(at: builtins.appendingPathComponent(file))   // as if removed in Finder
                fresh.reload()
                fresh.makeExtraLooks(again: false)
                let stayedAway = fresh.look(file) == nil
                // Another look imported later under that file name isn't the built-in one (it can be deleted).
                try? fm.copyItem(at: fixtures.appendingPathComponent("ok-mochi.whiskulook"), to: builtins.appendingPathComponent(file))
                fresh.reload()
                expect(fresh.look(file) != nil && !fresh.isBuiltin(file) && !fresh.canReturnToDefault(file),
                       "another look saved later under an extra look's file name isn't built-in")
                try? fm.removeItem(at: builtins.appendingPathComponent(file))
                fresh.reload()
                fresh.makeExtraLooks(again: true)
                expect(stayedAway && fresh.look(file) != nil, "one removed in Finder doesn't come back, unless the folder had no looks")
            }
            // Named in Whisku's language when saved (花花 and 一千万 in Simplified Chinese).
            let chinese = scratch.appendingPathComponent("extras-zh")
            try? fm.createDirectory(at: chinese, withIntermediateDirectories: true)
            let language = Loc.current
            L10n.setForRendering(language: "zh-Hans")
            let zh = LookLibrary()
            zh.testFolder = chinese
            zh.reload()
            zh.makeExtraLooks(again: true)
            let zhNames = Set(zh.entries.map(\.name))
            let zhFile = zh.entries.first { $0.name == "花花" }?.file
            if let zhFile { zh.setColors([(.eyes, rose)], in: zhFile) }
            var zhBack: Bool?
            if let zhFile { zh.returnToDefault(zhFile) { zhBack = $0 } } else { zhBack = false }
            wait { zhBack != nil }
            Loc.current = language
            expect(zhNames == ["花花", "一千万"] && zhFile == "花花.whiskulook" && zhBack == true && zh.look("花花.whiskulook")?.name == "花花"
                   && zh.isBuiltin("花花.whiskulook") && !zh.canReturnToDefault("花花.whiskulook"),
                   "in Chinese they're saved as 花花 and 一千万, and Return to default keeps the name")
            // A folder that already has the same look under another name, recolored: that file is used, no copy is made.
            let other = scratch.appendingPathComponent("extras-there")
            try? fm.createDirectory(at: other, withIntermediateDirectories: true)
            if let first = BuiltinLooks.extras.first {
                fm.createFile(atPath: other.appendingPathComponent("my cat.whiskulook").path, contents: Data(first.text.utf8))
                let there = LookLibrary()
                there.testFolder = other
                there.reload()
                there.setColors([(.eyes, rose)], in: "my cat.whiskulook")
                there.makeExtraLooks(again: false)
                expect(there.isBuiltin("my cat.whiskulook") && there.entries.filter { $0.name == first.name }.count == 1
                       && there.entries.count == BuiltinLooks.extras.count && there.look("my cat.whiskulook")?.colors[.eyes] == rose
                       && there.canReturnToDefault("my cat.whiskulook"),
                       "a look already in the folder with the same name and paint is used as it is, its colors kept (Return to default offered)")
            }
        }
        let found = LookLibrary()
        found.testFolder = builtins
        found.reload()
        let before = found.builtinCoat(of: black)
        found.findBuiltinLooks()
        expect(before == nil && found.builtinCoat(of: black) == .classicBlack && found.builtinCoat(of: siameseFile) == .siamese,
               "built-in cats saved before Whisku kept their files are found by name")
        // a changed color keeps its place, so changing it back gives the very same file
        let mochiBytes = fm.contents(atPath: dir.appendingPathComponent(mochi).path)
        fresh.testFolder = dir
        fresh.reload()
        let mochiNose = fresh.look(mochi)?.colors[.nose]
        fresh.setColors([(.nose, color(0x2A2522FF)), (.mouth, rose)], in: mochi)
        expect(fresh.setColors([(.nose, mochiNose), (.mouth, nil)], in: mochi) && fm.contents(atPath: dir.appendingPathComponent(mochi).path) == mochiBytes,
               "changing colors and back gives the very same file (a changed color keeps its place)")
        fresh.testFolder = builtins
        fresh.reload()
        expect(LookPalette.presets(.eyes).count == 5 && !LookPalette.presets(.eyes).contains { $0.color == EyeColorTheme.referenceHazel.lookColor }
               && LookPalette.presets(.nose).count == 6 && LookPalette.presets(.bodyOutline).count == 6,
               "the eye color palette has five colors (not the pale gold-green), the others six")
        expect(EyeColorTheme.allCases.allSatisfy { EyeColorTheme.exact($0.lookColor) == $0 && EyeColorTheme.nearest($0.lookColor) == $0 }
               && EyeColorTheme.exact(LookColor(r: 0xC9, g: 0xF2, b: 0x41, a: 255)) == nil
               && EyeColorTheme.nearest(LookColor(r: 0x60, g: 0xC0, b: 0xFF, a: 255)) == .siameseBlue,
               "each of the six eye colors is itself; another color goes to the closest one")
        // Saving colors off the main thread: the file gets them, the list has the new file when `done` runs, and the
        // rest of the file stays as it was.
        do {
            let teal = color(0x2A8C8CFF), before = rest(mochi)
            var result: Bool?
            library.setColorsInBackground([(.nose, teal)], in: mochi) { result = $0 }
            let deadline = Date().addingTimeInterval(5)
            while result == nil && Date() < deadline { RunLoop.main.run(until: Date().addingTimeInterval(0.01)) }
            expect(result == true && library.look(mochi)?.colors[.nose] == teal && rest(mochi) == before,
                   "saving colors in the background writes them and lists the new file before calling back")
            // A color picked again while saving stays picked; the saved ones leave the draft.
            let draft = ColorDraft()
            var savingHidden = false, shownWhileSaving = false, failedBack = false
            if let look = library.look(mochi) {
                draft.set(.nose, color(0x112233FF), file: mochi, look: look)
                draft.set(.mouth, color(0x445566FF), file: mochi, look: look)
                if let started = draft.startSaving() {
                    // While saving: nothing counts as not saved, but the cat still shows the colors.
                    savingHidden = draft.isEmpty
                    shownWhileSaving = draft.applied(to: look, file: mochi).colors[.mouth] == color(0x445566FF)
                    draft.set(.nose, color(0x778899FF), file: mochi, look: look)   // picked again meanwhile
                    draft.finishSaving(started.changes, file: mochi, ok: false)    // and the write failed
                    failedBack = draft.changes[.nose] == color(0x778899FF) && draft.changes[.mouth] == color(0x445566FF)
                        && draft.savingFile == nil
                }
            }
            expect(savingHidden && shownWhileSaving && failedBack,
                   "colors being saved don't count as not saved but stay on the cat; if the write fails they're picked again, newer picks kept")
        }
        // A full folder: the worn look is listed even past maxListed (as after importing one more). (Delete isn't tried
        // here: it moves the file to the user's Trash.)
        do {
            let full = scratch.appendingPathComponent("full")
            try? fm.createDirectory(at: full, withIntermediateDirectories: true)
            let minimal = fm.contents(atPath: fixtures.appendingPathComponent("ok-minimal.whiskulook").path) ?? Data()
            for i in 0...LookLibrary.maxListed { fm.createFile(atPath: full.appendingPathComponent(String(format: "a%03d.whiskulook", i)).path, contents: minimal) }
            let crowded = LookLibrary()
            crowded.testFolder = full
            let last = String(format: "a%03d.whiskulook", LookLibrary.maxListed)
            crowded.reload()
            let capped = crowded.entries.count == LookLibrary.maxListed && crowded.look(last) == nil
            crowded.selected = last
            crowded.reload()
            var later = false
            crowded.reloadInBackground { later = true }
            wait { later }
            expect(capped && crowded.look(last) != nil && crowded.entries.count == LookLibrary.maxListed + 1,
                   "a full folder lists \(LookLibrary.maxListed) looks, and the worn one too")
        }
        // Reloads that overlap fold into one more read, and every caller hears back once.
        do {
            let before = library.scansStarted
            var heard = [0, 0, 0]
            library.reloadInBackground { heard[0] += 1 }
            library.reloadInBackground { heard[1] += 1 }
            library.reloadInBackground { heard[2] += 1 }
            let deadline = Date().addingTimeInterval(5)
            while heard.contains(0) && Date() < deadline { RunLoop.main.run(until: Date().addingTimeInterval(0.01)) }
            RunLoop.main.run(until: Date().addingTimeInterval(0.2))   // nothing more may follow
            expect(heard == [1, 1, 1] && library.scansStarted - before == 2,
                   "overlapping reloads: every caller hears back once, after exactly two reads (\(heard), \(library.scansStarted - before) reads)")
        }
        try? fm.removeItem(at: scratch)
        print(failures == 0 ? "ALL PASS" : "\(failures) FAILED")
        exit(failures == 0 ? 0 : 1)
    }
}

/// Settings › Cat's color row: eye color, outline, nose and mouth, each with six colors to start from under the Colors
/// panel's picker (any other color can be picked too). The same colors as windows/src/SettingsWindow.hpp.
enum LookPalette {
    static let keys: [LookColorKey] = [.eyes, .bodyOutline, .nose, .mouth]
    static func label(_ key: LookColorKey) -> String {
        switch key {
        case .eyes: return Loc.eyeColor
        case .bodyOutline: return Loc.lookOutline
        case .nose: return Loc.lookNose
        default: return Loc.lookMouth
        }
    }
    static func presets(_ key: LookColorKey) -> [(name: String, color: LookColor)] {
        func c(_ hex: Int) -> LookColor { LookColor(r: UInt8(hex >> 16 & 255), g: UInt8(hex >> 8 & 255), b: UInt8(hex & 255), a: 255) }
        switch key {
        case .eyes:   // not the pale gold-green: next to the soft amber it looks the same (still drawn, and sent over Cat Link)
            return EyeColorTheme.allCases.filter { $0 != .referenceHazel }.map { ($0.displayName, $0.lookColor) }
        case .bodyOutline:
            return [(Loc.faceGray, c(0x9AA0A6)), (Loc.faceDarkGray, c(0x5C5F66)), (Loc.faceBlack, c(0x2A2522)),
                    (Loc.faceLight, c(0xF4F1EA)), (Loc.faceBrown, c(0x6B4426)), (Loc.faceOrange, c(0xB8743C))]
        default:
            return [(Loc.facePink, c(0xE8A0A8)), (Loc.faceLightPink, c(0xF4C6C6)), (Loc.faceRose, c(0xC97C7C)),
                    (Loc.faceBrown, c(0x7A5A50)), (Loc.faceDarkBrown, c(0x4A332C)), (Loc.faceBlack, c(0x2A2522))]
        }
    }
}

extension CatCoatTheme {
    var lookBase: LookBase {
        switch self {
        case .classicBlack: return .black
        case .siamese: return .siamese
        case .shorthair: return .shorthair
        case .orangeWhite: return .orangeWhite
        }
    }
    /// The name of its built-in look: the coat's name without "(…)".
    var lookName: String {
        String(displayName.replacingOccurrences(of: #"\s*[(（].*[)）]\s*$"#, with: "", options: .regularExpression).prefix(40))
    }
}

extension LookBase {
    /// The cat a look on this base is (the coat setting, what a friend sees over Cat Link).
    var coat: CatCoatTheme {
        switch self {
        case .black, .blank: return .classicBlack
        case .siamese: return .siamese
        case .shorthair: return .shorthair
        case .orangeWhite: return .orangeWhite
        }
    }
}

/// Settings › Cat's color row: colors picked but not saved yet (nil: taken off), for one look's file. The cat shows them;
/// Save writes them into the file (AppDelegate.saveColors), Reset throws them away. Windows: AppState::colorDraft.
final class ColorDraft {
    static let shared = ColorDraft()
    private(set) var file: String?
    private(set) var changes: [LookColorKey: LookColor?] = [:]
    var isEmpty: Bool { changes.isEmpty }

    /// `look`: the file's look as it is (picking its own color again is no change).
    func set(_ key: LookColorKey, _ color: LookColor?, file: String, look: Look) {
        if self.file != file { changes = [:] }
        self.file = file
        if look.colors[key] == color { changes[key] = nil } else { changes.updateValue(color, forKey: key) }
        if changes.isEmpty { self.file = nil }
    }

    func clear() {
        file = nil
        changes = [:]
    }

    /// Return to default: the picked colors and those being saved go (a save still being written, if it fails, doesn't
    /// pick them again).
    func dropAll() {
        clear()
        saving = [:]
        savingFile = nil
    }

    /// Colors being written into their file: still shown on the cat, but no longer "not saved" (Settings hides Save and
    /// Reset, and nothing asks about them again).
    private(set) var saving: [LookColorKey: LookColor?] = [:]
    private(set) var savingFile: String?

    /// Save pressed: the picked colors move from the draft to `saving` (returned, to be written).
    func startSaving() -> (file: String, changes: [LookColorKey: LookColor?])? {
        guard let file, !changes.isEmpty else { return nil }
        if savingFile != file { saving = [:] }
        for (key, color) in changes { saving.updateValue(color, forKey: key) }
        savingFile = file
        let started = (file, changes)
        clear()
        return started
    }

    /// The file has them now (ok), or couldn't be written: then they're picked again, unless picked anew meanwhile.
    func finishSaving(_ saved: [LookColorKey: LookColor?], file: String, ok: Bool) {
        if !ok, savingFile == file, self.file == nil || self.file == file {
            for (key, color) in saved where changes[key] == nil { changes.updateValue(color, forKey: key) }
            if !changes.isEmpty { self.file = file }
        }
        if savingFile == file {
            for (key, color) in saved where saving[key] == color { saving[key] = nil }
            if saving.isEmpty { savingFile = nil }
        }
    }

    /// The look with the picked colors on it (if they're for `file`), those being saved first.
    func applied(to look: Look, file: String) -> Look {
        var out = look
        if file == savingFile { for (key, color) in saving { out.colors[key] = color } }
        if file == self.file { for (key, color) in changes { out.colors[key] = color } }
        return out
    }

    /// Whether `file`'s look shows colors that aren't in the file yet (picked, or being saved).
    func touches(_ file: String) -> Bool { file == self.file || file == savingFile }
}
