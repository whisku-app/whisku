import Foundation
import CoreGraphics

/// Where the cat is drawn: a Core Graphics context (as always), or the GPU (GPUCanvas). The drawing code calls the
/// same Core Graphics–style methods on either, so it stays one piece of code. Only the calls the drawing code uses
/// are here; CGContext already has every one of them.
protocol Canvas: AnyObject {
    /// The Core Graphics context, if this is one (text and a few special cases draw through it directly).
    var cgContext: CGContext? { get }

    // State
    func saveGState()
    func restoreGState()
    func translateBy(x: CGFloat, y: CGFloat)
    func scaleBy(x: CGFloat, y: CGFloat)
    func rotate(by angle: CGFloat)
    func concatenate(_ transform: CGAffineTransform)
    var userSpaceToDeviceSpaceTransform: CGAffineTransform { get }
    func setAlpha(_ alpha: CGFloat)
    func setBlendMode(_ mode: CGBlendMode)
    func setShadow(offset: CGSize, blur: CGFloat, color: CGColor?)
    var interpolationQuality: CGInterpolationQuality { get set }
    func setShouldAntialias(_ shouldAntialias: Bool)
    func setAllowsAntialiasing(_ allowsAntialiasing: Bool)

    // The path being built
    func beginPath()
    func move(to point: CGPoint)
    func addLine(to point: CGPoint)
    func addQuadCurve(to end: CGPoint, control: CGPoint)
    func addCurve(to end: CGPoint, control1: CGPoint, control2: CGPoint)
    func addArc(center: CGPoint, radius: CGFloat, startAngle: CGFloat, endAngle: CGFloat, clockwise: Bool)
    func addEllipse(in rect: CGRect)
    func addRect(_ rect: CGRect)
    func addPath(_ path: CGPath)
    func closePath()
    var path: CGPath? { get }

    // Painting
    func setFillColor(_ color: CGColor)
    func setStrokeColor(_ color: CGColor)
    func setLineWidth(_ width: CGFloat)
    func setLineCap(_ cap: CGLineCap)
    func setLineJoin(_ join: CGLineJoin)
    func fillPath(using rule: CGPathFillRule)
    func strokePath()
    func drawPath(using mode: CGPathDrawingMode)
    func fill(_ rect: CGRect)
    func fillEllipse(in rect: CGRect)
    func strokeEllipse(in rect: CGRect)
    func clear(_ rect: CGRect)
    func drawLinearGradient(_ gradient: CGGradient, start: CGPoint, end: CGPoint, options: CGGradientDrawingOptions)
    func drawRadialGradient(_ gradient: CGGradient, startCenter: CGPoint, startRadius: CGFloat, endCenter: CGPoint,
                            endRadius: CGFloat, options: CGGradientDrawingOptions)
    func draw(_ image: CGImage, in rect: CGRect, byTiling: Bool)
    func beginTransparencyLayer(auxiliaryInfo: CFDictionary?)
    func endTransparencyLayer()

    // Clipping
    func clip(using rule: CGPathFillRule)
    func clip(to rect: CGRect)
    func clip(to rects: [CGRect])
    func resetClip()
    var boundingBoxOfClipPath: CGRect { get }

    /// Something only Core Graphics can draw (text): drawn once into a picture by `draw` (y down, `size` points, keyed
    /// by `key`), then laid on with its top-left corner at `origin`. Only needed where `cgContext` is nil.
    func drawPicture(of key: AnyObject, size: CGSize, at origin: CGPoint, draw: (CGContext) -> Void)
}

extension Canvas {
    func fillPath() { fillPath(using: .winding) }
    func clip() { clip(using: .winding) }
    func draw(_ image: CGImage, in rect: CGRect) { draw(image, in: rect, byTiling: false) }
}

extension CGContext: Canvas {
    var cgContext: CGContext? { self }
    func drawPicture(of key: AnyObject, size: CGSize, at origin: CGPoint, draw: (CGContext) -> Void) {
        saveGState(); translateBy(x: origin.x, y: origin.y); draw(self); restoreGState()
    }
}
