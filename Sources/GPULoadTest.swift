import Foundation
import AppKit

/// `Whisku --gpu-load-test <mode> <looks…>` (mode: today | new): what loading looks costs the main thread, with a
/// scratch looks folder holding the given files. Every turn of the main run loop is timed (a stall = one long turn),
/// and memory is sampled. "today" calls the old synchronous steps; "new" the background ones.
enum GPULoadTest {
    static func run() -> Never {
        RenderBenchmark.useFixedSettings()
        let args = CommandLine.arguments
        guard let i = args.firstIndex(of: "--gpu-load-test"), i + 2 < args.count else { print("usage: --gpu-load-test today|new <looks…>"); exit(2) }
        let mode = args[i + 1]
        let files = Array(args[(i + 2)...])
        let library = LookLibrary.shared
        let dir = FileManager.default.temporaryDirectory.appendingPathComponent("whisku-load-test-\(getpid())", isDirectory: true)
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        for f in files { try? FileManager.default.copyItem(at: URL(fileURLWithPath: f), to: dir.appendingPathComponent((f as NSString).lastPathComponent)) }
        let importSource = FileManager.default.temporaryDirectory.appendingPathComponent("whisku-load-import-\(getpid()).whiskulook")
        try? FileManager.default.removeItem(at: importSource)
        if let big = files.first { try? FileManager.default.copyItem(at: URL(fileURLWithPath: big), to: importSource) }
        library.testFolder = dir
        let listed = (try? FileManager.default.contentsOfDirectory(atPath: dir.path)) ?? []
        print("scratch looks folder: \(listed.count) files")

        // Stalls: the main run loop's busy turns.
        var busyStart: CFAbsoluteTime = 0, phase = "start"
        var longest: [String: Double] = [:]
        let observer = CFRunLoopObserverCreateWithHandler(nil, CFRunLoopActivity.afterWaiting.rawValue | CFRunLoopActivity.beforeWaiting.rawValue,
                                                          true, 0) { _, activity in
            let now = CFAbsoluteTimeGetCurrent()
            if activity == .afterWaiting { busyStart = now }
            else if busyStart > 0 { longest[phase] = max(longest[phase] ?? 0, (now - busyStart) * 1000); busyStart = 0 }
        }
        CFRunLoopAddObserver(CFRunLoopGetMain(), observer, .commonModes)
        // Memory: the peak of this process's footprint.
        var peak: UInt64 = 0
        let sampler = DispatchSource.makeTimerSource(queue: DispatchQueue(label: "mem"))
        sampler.schedule(deadline: .now(), repeating: .milliseconds(5))
        sampler.setEventHandler { peak = max(peak, footprint()) }
        sampler.resume()

        var steps: [(String, (@escaping () -> Void) -> Void)] = []
        func timed(_ name: String, _ body: @escaping () -> Void) -> (String, (@escaping () -> Void) -> Void) {
            (name, { next in
                let t0 = CFAbsoluteTimeGetCurrent(); body()
                longest[name] = max(longest[name] ?? 0, (CFAbsoluteTimeGetCurrent() - t0) * 1000)
                next()
            })
        }
        let names = files.map { ($0 as NSString).lastPathComponent }
        var current: LookPaint?
        if mode == "today" {
            steps.append(timed("open Settings (read the folder)") { library.reload() })
            for n in names + names.reversed() {
                steps.append(timed("switch looks") { if let look = library.look(n) { current = LookPaint(look) } })
            }
            steps.append(timed("drag the color picker (10 colors)") {
                guard let n = names.first, let look = library.look(n) else { return }
                for k in 0..<10 {
                    ColorDraft.shared.set(.fur, LookColor(r: UInt8(40 + k * 20), g: 90, b: 60, a: 255), file: n, look: look)
                    current = LookPaint(ColorDraft.shared.applied(to: look, file: n))
                }
                ColorDraft.shared.clear()
            })
            steps.append(timed("import a big file") { _ = library.importFile(importSource) })
        } else {
            steps.append(("open Settings (read the folder)", { next in library.reloadInBackground { next() } }))
            steps.append(("switch looks", { next in
                // Quick switching: a new choice every 30 ms, faster than a huge look gets ready; only the last is worn.
                let list = names + names.reversed()
                var left = list.count
                for (k, n) in list.enumerated() {
                    DispatchQueue.main.asyncAfter(deadline: .now() + .milliseconds(30 * k)) {
                        left -= 1
                        guard let look = library.look(n) else { return }
                        LookLoader.shared.prepare(look) { paint in current = paint }
                    }
                }
                // Wait until the last choice is worn.
                func wait() { DispatchQueue.main.asyncAfter(deadline: .now() + .milliseconds(20)) {
                    if left == 0, current?.look.name == library.look(list.last!)?.name { next() } else { wait() } } }
                wait()
            }))
            steps.append(("drag the color picker (10 colors)", { next in
                guard let n = names.last, let look = library.look(n), let base = current else { next(); return }
                var k = 0
                func pick() {
                    guard k < 10 else { ColorDraft.shared.clear(); next(); return }
                    ColorDraft.shared.set(.fur, LookColor(r: UInt8(40 + k * 20), g: 90, b: 60, a: 255), file: n, look: look)
                    current = base.recolored(ColorDraft.shared.applied(to: look, file: n))
                    k += 1
                    DispatchQueue.main.asyncAfter(deadline: .now() + .milliseconds(16)) { pick() }
                }
                pick()
            }))
            steps.append(("import a big file", { next in library.importFileInBackground(importSource) { _ in next() } }))
        }
        var order: [String] = []
        func runStep(_ k: Int) {
            guard k < steps.count else { finish(); return }
            let (name, body) = steps[k]
            if !order.contains(name) { order.append(name) }
            phase = name
            body { DispatchQueue.main.asyncAfter(deadline: .now() + .milliseconds(50)) { runStep(k + 1) } }
        }
        func finish() {
            sampler.cancel()
            print("Loading looks, \(mode == "today" ? "today (main thread)" : "new (background)"), GPU pictures \(CatCanvasView.prefersGPU ? "on" : "off"):")
            for name in order { print(String(format: "  %-36@ longest main-thread stall %7.1f ms", name as NSString, longest[name] ?? 0)) }
            print(String(format: "  peak memory %.0f MB", Double(peak) / 1_048_576))
            try? FileManager.default.removeItem(at: dir)
            try? FileManager.default.removeItem(at: importSource)
            exit(0)
        }
        _ = current
        let app = NSApplication.shared
        app.setActivationPolicy(.accessory)
        DispatchQueue.main.async { runStep(0) }
        app.run()
        exit(0)
    }

    static func footprint() -> UInt64 {
        var info = task_vm_info_data_t()
        var count = mach_msg_type_number_t(MemoryLayout<task_vm_info_data_t>.size / MemoryLayout<natural_t>.size)
        let r = withUnsafeMutablePointer(to: &info) { $0.withMemoryRebound(to: integer_t.self, capacity: Int(count)) {
            task_info(mach_task_self_, task_flavor_t(TASK_VM_INFO), $0, &count) } }
        return r == KERN_SUCCESS ? info.phys_footprint : 0
    }
}
