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

    /// Drops whatever is being got ready (its result won't be worn).
    func cancel() { latest += 1 }

    /// `done` runs on the main thread with the look ready, unless prepare was called again in the meantime.
    func prepare(_ look: Look, done: @escaping (LookPaint) -> Void) {
        latest += 1
        let request = latest
        queue.async { [weak self] in
            guard let self, request == self.latest else { return }   // already replaced: don't even start
            let paint = LookPaint(look)
            // What drawing it will need: pictures for the GPU, pieces for Core Graphics (and the fallback's pictures).
            // A newer request stops the work part way (checked between shapes and batches), not only at the end.
            let replaced = { request != self.latest }
            if GPUCanvas.preferred && GPUCanvas.GPU.shared != nil { paint.preparePictures(isCancelled: replaced) } else {
                paint.preparePieces(isCancelled: replaced)
                if LookPaint.fallbackPictures { _ = paint.fallbackPictures(isCancelled: replaced) }
            }
            DispatchQueue.main.async {
                guard request == self.latest else { return }
                done(paint)
            }
        }
    }
}
