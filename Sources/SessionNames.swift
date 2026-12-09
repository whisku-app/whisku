import Foundation

// The name an agent alert bubble shows for a Claude Code session: the name given to the session (for
// example with /rename), else the folder the session started in. Claude Code doesn't pass the name to hooks,
// but every hook gets the path of the session's file (transcript_path), and Claude Code writes the name
// into that file now and then as a line like {"type":"custom-title","customTitle":"…"}. Only the end of the
// file is read (it can be hundreds of MB), and only the name is kept. If the file changes format, nothing
// is found and the bubble shows the folder. Codex's session files are read the same way for who approves its
// requests (codexReviewer). The Windows version (windows/src/ClaudeAlerts.hpp) matches.

enum SessionNames {
    /// How far back from the end of the file to look: a little first, then more. Names are written again
    /// every few hundred KB, so a small first read usually finds one; 8 MB covers the longest gap seen.
    static let readSizes = [64 << 10, 1 << 20, 8 << 20]
    private static let markers = [Data(#""type":"custom-title""#.utf8), Data(#""type":"agent-name""#.utf8)]

    /// The name given to the session, from the end of its file, or nil.
    static func name(transcript path: String) -> String? {
        searchEnd(of: path) { lastName(in: $0, isWholeFile: $1) }
    }

    /// Codex: who approves requests in the session's newest turn ("auto_review" for Codex's automatic review,
    /// "user"), from its newest {"type":"turn_context",…,"payload":{…,"approvals_reviewer":"…"}} line, or nil.
    /// Codex writes that line as each turn starts, a few hundred KB apart at most.
    static func codexReviewer(transcript path: String) -> String? {
        let reviewer = searchEnd(of: path) { data, isWholeFile in
            newest(in: data, markers: [turnContextMarker], isWholeFile: isWholeFile) { line in
                ((line["payload"] as? [String: Any])?["approvals_reviewer"] as? String) ?? ""
            }
        }
        return reviewer?.isEmpty == false ? reviewer : nil
    }
    private static let turnContextMarker = Data(#""type":"turn_context""#.utf8)

    /// Reads the end of the file, a little first, then more (`readSizes`), until `search` finds its line.
    private static func searchEnd(of path: String, _ search: (Data, Bool) -> Search) -> String? {
        guard let file = FileHandle(forReadingAtPath: path) else { return nil }
        defer { try? file.close() }
        guard let size = try? file.seekToEnd(), size > 0 else { return nil }
        for limit in readSizes {
            let count = min(UInt64(limit), size)
            guard (try? file.seek(toOffset: size - count)) != nil,
                  let data = try? file.read(upToCount: Int(count)) else { return nil }
            switch search(data, count == size) {
            case .found(let value): return value
            case .none: return nil
            case .readMore: if count == size { return nil }
            }
        }
        return nil
    }

    enum Search: Equatable { case found(String), readMore, none }

    /// The newest name line in `data` (the end of the file). `.readMore` when there's none, or when the
    /// newest one starts before `data` does, so it's cut off.
    static func lastName(in data: Data, isWholeFile: Bool) -> Search {
        let found = newest(in: data, markers: markers, isWholeFile: isWholeFile) { line in
            ((line["customTitle"] ?? line["agentName"]) as? String)?.trimmingCharacters(in: .whitespacesAndNewlines)
        }
        return found == .found("") ? .none : found   // an empty name means the name was cleared
    }

    /// The value `value` takes from the newest whole line in `data` that has one of `markers`. `.readMore` when
    /// there's none, or when that line starts before `data` does, so it's cut off.
    static func newest(in data: Data, markers: [Data], isWholeFile: Bool, value: ([String: Any]) -> String?) -> Search {
        var end = data.endIndex
        while end > data.startIndex {
            // The marker nearest the end, of any kind.
            let hits = markers.compactMap { data.range(of: $0, options: .backwards, in: data.startIndex..<end) }
            guard let hit = hits.max(by: { $0.lowerBound < $1.lowerBound }) else { return isWholeFile ? .none : .readMore }
            let lineStart = data[data.startIndex..<hit.lowerBound].lastIndex(of: 0x0A).map { $0 + 1 }
            if lineStart == nil && !isWholeFile { return .readMore }
            let start = lineStart ?? data.startIndex
            let lineEnd = data[hit.upperBound...].firstIndex(of: 0x0A) ?? data.endIndex
            if let line = (try? JSONSerialization.jsonObject(with: data[start..<lineEnd])) as? [String: Any],
               let found = value(line) {
                return .found(found)
            }
            end = hit.lowerBound   // not a whole line yet (still being written?): try the one before
        }
        return isWholeFile ? .none : .readMore
    }

    /// The folder the session started in: the last part of the first "cwd" in the file, or nil.
    static func startFolder(transcript path: String) -> String? {
        guard let file = FileHandle(forReadingAtPath: path) else { return nil }
        defer { try? file.close() }
        guard let data = try? file.read(upToCount: 64 << 10), let cwd = firstCwd(in: data) else { return nil }
        let folder = URL(fileURLWithPath: cwd).lastPathComponent
        return folder.isEmpty || folder == "/" ? nil : folder
    }

    /// The first "cwd" value in `data`. Only that string is decoded, so a line too long to read whole (a big
    /// first message) still gives it.
    static func firstCwd(in data: Data) -> String? {
        guard let key = data.range(of: Data(#""cwd":""#.utf8)) else { return nil }
        var i = key.upperBound, escaped = false
        while i < data.endIndex {
            let byte = data[i]
            if escaped { escaped = false } else if byte == 0x5C { escaped = true } else if byte == 0x22 { break }
            i += 1
        }
        guard i < data.endIndex,
              let obj = (try? JSONSerialization.jsonObject(with: Data("{\"cwd\":\"".utf8) + data[key.upperBound..<i] + Data("\"}".utf8))) as? [String: Any]
        else { return nil }
        return obj["cwd"] as? String
    }

    /// Short enough for a bubble: at most `columns` columns, where Chinese, Japanese and Korean characters and
    /// emoji count as 2; longer names are cut and end with "…".
    static func shortened(_ name: String, columns: Int = 28) -> String {
        func width(_ c: Character) -> Int { c.unicodeScalars.contains(where: isWide) ? 2 : 1 }
        guard name.reduce(0, { $0 + width($1) }) > columns else { return name }
        var out = "", used = 0
        for c in name {
            if used + width(c) > columns - 1 { break }
            out.append(c); used += width(c)
        }
        return out + "…"
    }

    static func isWide(_ s: Unicode.Scalar) -> Bool {
        switch s.value {
        case 0x1100...0x115F, 0x1F1E6...0x1F1FF, 0x2E80...0xA4CF, 0xAC00...0xD7A3, 0xF900...0xFAFF, 0xFE30...0xFE4F,
             0xFF00...0xFF60, 0xFFE0...0xFFE6, 0x1F300...0x1FAFF, 0x20000...0x3FFFD: return true
        default: return false
        }
    }
}
