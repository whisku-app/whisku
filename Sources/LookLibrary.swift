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

    /// The file of the look the cat wears, or nil when it wears a built-in coat.
    var selected: String? {
        get { UserDefaults.standard.string(forKey: Self.selectedKey) }
        set {
            if let newValue { UserDefaults.standard.set(newValue, forKey: Self.selectedKey) }
            else { UserDefaults.standard.removeObject(forKey: Self.selectedKey) }
        }
    }

    func look(_ file: String) -> Look? { looks[file] }

    static func isLookFile(_ name: String) -> Bool {
        let lower = name.lowercased()
        return lower.hasSuffix(".whiskulook") || lower.hasSuffix(".json")
    }

    /// Reads the folder again. Files that aren't looks, or have errors, are left out.
    func reload() {
        let names = (try? FileManager.default.contentsOfDirectory(atPath: folder.path)) ?? []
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

    /// Moves a look's file to the Trash.
    func delete(_ file: String) {
        try? FileManager.default.trashItem(at: folder.appendingPathComponent(file), resultingItemURL: nil)
        if selected == file { selected = nil }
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

        try? fm.removeItem(at: scratch)
        print(failures == 0 ? "ALL PASS" : "\(failures) FAILED")
        exit(failures == 0 ? 0 : 1)
    }
}
