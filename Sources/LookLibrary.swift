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
    /// settings may have been reset while the folder stayed).
    func makeBuiltinLooks(eye: (CatCoatTheme) -> EyeColorTheme) {
        var all = true
        for coat in CatCoatTheme.allCases {
            let file = coat.lookName + ".whiskulook"
            let alreadyThere = looks.values.contains { $0.base == coat.lookBase && $0.parts.isEmpty && $0.colors.keys.allSatisfy { $0 == .eyes } }
            if looks[file] != nil || alreadyThere { continue }
            if createOwn(base: coat.lookBase, name: coat.lookName, colors: [(.eyes, eye(coat).lookColor)]) == nil { all = false }
        }
        if all { builtinsMade = true }
    }

    // MARK: Reset (Settings › Cat's color row)

    /// The color row's colors (eye color, outline, nose, mouth; "" = not set) a look had before its first change in
    /// Settings, by file: what Reset puts back. Kept in Whisku's settings, not in the file, so a shared file doesn't
    /// carry them; forgotten on Reset, when the look is deleted, or when its file is gone.
    private static let originalsKey = "Whisku.LookOriginals"
    private var testOriginals: [String: [String: String]] = [:]
    private var originals: [String: [String: String]] {
        get { testFolder != nil ? testOriginals : (UserDefaults.standard.dictionary(forKey: Self.originalsKey) as? [String: [String: String]] ?? [:]) }
        set { if testFolder != nil { testOriginals = newValue } else { UserDefaults.standard.set(newValue, forKey: Self.originalsKey) } }
    }

    func original(_ file: String) -> [LookColorKey: LookColor?]? {
        guard let saved = originals[file] else { return nil }
        var out: [LookColorKey: LookColor?] = [:]
        for key in LookPalette.keys { out[key] = saved[key.rawValue].flatMap(LookColor.parse) }
        return out
    }

    /// Whether Reset has something to put back in this look.
    func canReset(_ file: String) -> Bool {
        guard let original = original(file), let look = looks[file] else { return false }
        return LookPalette.keys.contains { look.colors[$0] != (original[$0] ?? nil) }
    }

    /// Puts back the color row's colors the look had before its first change in Settings. False if it couldn't be written.
    @discardableResult
    func resetColors(in file: String) -> Bool {
        guard let original = original(file) else { return false }
        guard setColors(LookPalette.keys.map { ($0, original[$0] ?? nil) }, in: file) else { return false }
        originals[file] = nil
        return true
    }

    /// The look to wear when the worn one is gone: a plain look on `coat`'s base (its built-in look, unless that was
    /// deleted), else any look on that base, else the first in the list.
    func preferred(for coat: CatCoatTheme) -> String? {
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
        let names = (try? FileManager.default.contentsOfDirectory(atPath: folder.path)) ?? []
        let stale = originals.keys.filter { !names.contains($0) }   // Reset's colors for files that are gone
        if !stale.isEmpty { originals = originals.filter { !stale.contains($0.key) } }
        var list: [Entry] = [], loaded: [String: Look] = [:]
        var read = 0
        for name in names.sorted() where Self.isLookFile(name) && !name.hasPrefix(".") {
            // At most maxListed looks, and at most twice that many files read (broken ones count too).
            guard list.count < Self.maxListed, read < Self.maxListed * 2 else { break }
            read += 1
            if let look = LookCheck.read(path: folder.appendingPathComponent(name).path).look {
                list.append(Entry(file: name, name: look.name))
                loaded[name] = look
            }
        }
        entries = list.sorted { $0.name.localizedStandardCompare($1.name) == .orderedAscending }
        looks = loaded
    }

    enum ImportResult {
        case added(Entry)
        case refused([LookProblem])
    }

    /// Checks a file and copies it into the folder (under a new name if one is taken by a different file).
    func importFile(_ url: URL) -> ImportResult {
        let read = LookCheck.readBytes(path: url.path)
        guard let bytes = read.bytes else { return .refused(read.problem.map { [$0] } ?? []) }
        let (look, problems) = LookCheck.check(bytes)   // the bytes that get copied are the ones checked
        guard let look else { return .refused(problems.filter { $0.level == .error }) }
        let fm = FileManager.default
        let data = Data(bytes)
        do {
            try fm.createDirectory(at: folder, withIntermediateDirectories: true)
            // The file's own name without its extension, made safe, then " 2", " 3"… if a different file has it.
            var stem = url.deletingPathExtension().lastPathComponent
                .components(separatedBy: CharacterSet(charactersIn: "/\\:*?\"<>|").union(.controlCharacters)).joined()
                .trimmingCharacters(in: .whitespaces)
            if stem.count > 60 { stem = String(stem.prefix(60)) }
            if stem.isEmpty || stem.hasPrefix(".") { stem = "Look" }
            var name = stem + ".whiskulook"
            var n = 2
            while fm.fileExists(atPath: folder.appendingPathComponent(name).path) {
                if fm.contents(atPath: folder.appendingPathComponent(name).path) == data { break }   // already there
                name = "\(stem) \(n).whiskulook"
                n += 1
            }
            let target = folder.appendingPathComponent(name)
            if !fm.fileExists(atPath: target.path) { try data.write(to: target, options: .atomic) }
            reload()
            return .added(Entry(file: name, name: look.name))
        } catch {
            return .refused([LookProblem(level: .error, code: "file", path: "", detail: "can't copy the file into the looks folder")])
        }
    }

    /// Settings › Cat's color row: `key` set to `color` (nil: taken out) in a look's file, everything else in it kept.
    /// The new file must still be a valid look. False if it couldn't be written.
    /// The first change in a look keeps its color row's colors for Reset.
    @discardableResult
    func setColor(_ key: LookColorKey, _ color: LookColor?, in file: String) -> Bool {
        if originals[file] == nil, let look = looks[file] {
            var saved: [String: String] = [:]
            for k in LookPalette.keys { saved[k.rawValue] = look.colors[k]?.hex ?? "" }
            originals[file] = saved
        }
        return setColors([(key, color)], in: file)
    }

    private func setColors(_ changes: [(LookColorKey, LookColor?)], in file: String) -> Bool {
        let url = folder.appendingPathComponent(file)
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
        guard LookCheck.check(Array(data)).look != nil, (try? data.write(to: url, options: .atomic)) != nil else { return false }
        reload()
        return true
    }

    /// A new look of just `base` and `colors` (a built-in cat's: makeBuiltinLooks), saved in the folder under `name`
    /// (" 2", " 3"… if the file name is taken). Its file, or nil if it couldn't be written.
    func createOwn(base: LookBase, name: String, colors: [(LookColorKey, LookColor)]) -> String? {
        var members: [(key: String, value: LookJSON.Value)] = [
            (key: "whiskuLook", value: .number(1)), (key: "name", value: .string(name)), (key: "base", value: .string(base.rawValue))]
        if !colors.isEmpty { members.append((key: "colors", value: .object(colors.map { (key: $0.0.rawValue, value: .string($0.1.hex)) }))) }
        let data = Data(LookJSON.write(members).utf8)
        guard LookCheck.check(Array(data)).look != nil else { return nil }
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

    /// Moves a look's file to the Trash.
    func delete(_ file: String) {
        try? FileManager.default.trashItem(at: folder.appendingPathComponent(file), resultingItemURL: nil)
        if selected == file { selected = nil }
        originals[file] = nil
        reload()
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

        // Reset: the color row's colors a look had before its first change in Settings.
        let black = fresh.preferred(for: .classicBlack) ?? ""
        func kept(_ key: LookColorKey) -> String { fresh.original(black).map { ($0[key] ?? nil)?.hex ?? "none" } ?? "nothing kept" }
        expect(!fresh.canReset(black) && kept(.eyes) == "nothing kept", "a look nobody changed has nothing to reset")
        fresh.setColor(.nose, rose, in: black)
        fresh.setColor(.eyes, color(0xFF4FA0FF), in: black)
        fresh.setColor(.nose, color(0x2A2522FF), in: black)
        expect(fresh.canReset(black) && kept(.eyes) == "#C9F240" && kept(.nose) == "none" && kept(.mouth) == "none",
               "the first change keeps the colors from before it")
        expect(fresh.resetColors(in: black) && fresh.look(black)?.colors == [.eyes: EyeColorTheme.neonChartreuse.lookColor]
               && !fresh.canReset(black) && kept(.eyes) == "nothing kept", "Reset puts them back and forgets them")
        fresh.setColor(.mouth, rose, in: black)
        fresh.setColor(.mouth, nil, in: black)
        expect(!fresh.canReset(black) && kept(.mouth) == "none", "changed and changed back: nothing to reset")
        fresh.setColor(.mouth, rose, in: black)
        try? fm.removeItem(at: builtins.appendingPathComponent(black))
        fresh.reload()
        expect(kept(.mouth) == "nothing kept", "Reset's colors go when the file goes")
        // a changed color keeps its place, so Reset gives back the very same file
        let mochiBytes = fm.contents(atPath: dir.appendingPathComponent(mochi).path)
        fresh.testFolder = dir
        fresh.reload()
        _ = fresh.setColor(.nose, color(0x2A2522FF), in: mochi) ? fresh.setColor(.mouth, rose, in: mochi) : false
        expect(fresh.resetColors(in: mochi) && fm.contents(atPath: dir.appendingPathComponent(mochi).path) == mochiBytes,
               "Reset gives back the very same file (a changed color keeps its place)")
        fresh.testFolder = builtins
        fresh.reload()
        expect(LookPalette.presets(.eyes).count == 5 && !LookPalette.presets(.eyes).contains { $0.color == EyeColorTheme.referenceHazel.lookColor }
               && LookPalette.presets(.nose).count == 6 && LookPalette.presets(.bodyOutline).count == 6,
               "the eye color palette has five colors (not the pale gold-green), the others six")
        expect(EyeColorTheme.allCases.allSatisfy { EyeColorTheme.exact($0.lookColor) == $0 && EyeColorTheme.nearest($0.lookColor) == $0 }
               && EyeColorTheme.exact(LookColor(r: 0xC9, g: 0xF2, b: 0x41, a: 255)) == nil
               && EyeColorTheme.nearest(LookColor(r: 0x60, g: 0xC0, b: 0xFF, a: 255)) == .siameseBlue,
               "each of the six eye colors is itself; another color goes to the closest one")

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
