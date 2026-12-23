import Foundation

/// Gets a look ready off the main thread: cut into pieces (LookPaint) and, when the GPU draws the cat, made into
/// pictures. A huge look takes a while; the cat keeps what it wears until the new one is ready, and a newer request
/// replaces an older one (the older result is dropped).
final class LookLoader {
    static let shared = LookLoader()
    private let queue = DispatchQueue(label: "app.whisku.look-loader", qos: .userInitiated)
    private let lock = NSLock()
    private var latestValue = 0
    private var latest: Int {
        get { lock.lock(); defer { lock.unlock() }; return latestValue }
        set { lock.lock(); latestValue = newValue; lock.unlock() }
    }

    /// `done` runs on the main thread with the look ready, unless prepare was called again in the meantime.
    func prepare(_ look: Look, done: @escaping (LookPaint) -> Void) {
        latest += 1
        let request = latest
        queue.async { [weak self] in
            guard let self, request == self.latest else { return }   // already replaced: don't even start
            let paint = LookPaint(look)
            paint.preparePictures()
            DispatchQueue.main.async {
                guard request == self.latest else { return }
                done(paint)
            }
        }
    }
}
