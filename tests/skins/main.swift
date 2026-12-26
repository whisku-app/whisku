import AppKit
import CoreGraphics
final class RenderSettings {
 static let shared = RenderSettings()
 var coatTheme = CatCoatTheme.classicBlack
 var eyeTheme = EyeColorTheme.neonChartreuse
 var keyboardTheme = KeyboardTheme.classicMilk
 let showKeyBadges = false
 let showKeyLegends = false
}
let output = URL(fileURLWithPath: CommandLine.arguments[1])
try! FileManager.default.createDirectory(at:output,withIntermediateDirectories:true)
var lastPhysics = CatPhysics()   // the pose of the last frame drawn
func frame(_ coat: CatCoatTheme,_ eye:EyeColorTheme,_ state:Int,_ legacy:Bool = false,_ pose:Int = 0)->CGContext {
 let p=CatPhysics()
 lastPhysics=p
 switch state {
 case 1: p.headYaw.value = -1; p.headPitch.value = -0.65; p.headTilt.value = -0.13
 case 2: p.headYaw.value = 1; p.headPitch.value = 0.65; p.headTilt.value = 0.13
 case 3:
  p.leftPaw.x.value=78;p.leftPaw.y.value=252;p.leftPawOnMouse=true
  p.rightPaw.x.value=240;p.rightPaw.y.value=268;p.rightPawTyping=true
  p.hindFootActive.value=1;p.hindFoot.x.value=164;p.hindFoot.y.value=270
  p.bodyTilt.value=0.12;p.bodySquash.value=0.90;p.tailPhase=2
 case 8,9:
  p.headYaw.value = -0.65;p.headPitch.value = 0.2;p.headTilt.value = -0.08
  if pose > 0 {
   p.headYaw.value = pose % 2 == 0 ? -1 : 1
   p.headPitch.value = pose % 4 < 2 ? -1 : 1
   p.headTilt.value = pose % 2 == 0 ? -0.18 : 0.18
   p.bodyTilt.value = pose % 2 == 0 ? -0.15 : 0.15
   p.bodySquash.value = pose % 4 < 2 ? 0.85 : 1.08
   p.headOffsetY.value = 14
  }
  if state == 8 {
   p.leftPaw.x.value=78;p.leftPaw.y.value=252;p.leftPawOnMouse=true
   if pose > 3 {p.rightPaw.x.value=240;p.rightPaw.y.value=262;p.rightPawTyping=true}
  }
 case 4:p.sleepiness=1;p.earFold.value=0.25
 case 5:p.petHeadIntensity=0.8;p.earFold.value=0.6
 case 6:p.petBodyIntensity=0.8
 case 7:p.huntIntensity.value=1;p.pupilScale.value=1.12;p.eyeGaze.x.value=0.7;p.eyeGaze.y.value = -0.4
 default:break
 }
 let s=RenderSettings.shared;s.coatTheme=coat;s.eyeTheme=eye
 let ctx=CGContext(data:nil,width:720,height:640,bitsPerComponent:8,bytesPerRow:720*4,space:CGColorSpaceCreateDeviceRGB(),bitmapInfo:CGImageAlphaInfo.premultipliedLast.rawValue)!
 ctx.translateBy(x:0,y:640);ctx.scaleBy(x:2,y:-2)
 if legacy {LegacyRenderer.draw(in:ctx,physics:p,showPermissionPill:false)} else {CurrentRenderer.draw(in:ctx,physics:p,showPermissionPill:false)}
 return ctx
}
func pixels(_ c:CGContext)->[UInt8] {Array(UnsafeBufferPointer(start:c.data!.assumingMemoryBound(to:UInt8.self),count:720*640*4))}
func save(_ c:CGContext,_ name:String){let rep=NSBitmapImageRep(cgImage:c.makeImage()!);try! rep.representation(using:.png,properties:[:])!.write(to:output.appendingPathComponent(name))}
var n=0
let catRegionBytes = 720 * 460 * 4 // Cat silhouette/head/body above the keyboard (y < 230pt)
// The tabby coats changed on purpose in 1.4.4 (idle legs in the arm color, arms fading in from the body,
// the Shorthair's muzzle running into its chest), and the Siamese in 1.6.0 (below), so only classic black must still match.
for coat in [CatCoatTheme.classicBlack] {
 for eye in [EyeColorTheme.neonChartreuse,.siameseBlue,.warmAmber,.iceCyan] {
  for state in [0,1,2,4,5,6,7] {
   let cur = pixels(frame(coat,eye,state))
   let old = pixels(frame(coat,eye,state,true))
   precondition(cur[..<catRegionBytes] == old[..<catRegionBytes],"Existing skin appearance changed: \(coat), \(eye), \(state)");n+=1
  }
 }
}
// Since 1.6.0 a coat's own face colors end where the head ball ends (as a look's head paint does), instead of spilling
// below the chin. Inside the head the Siamese still matches the old renderer (within 1 per channel: the clip changes how
// the mask's gradient rounds); outside it, only the spill is gone.
var maskSpill = 0
for eye in [EyeColorTheme.siameseBlue,.warmAmber] {
 for state in [0,1,2,4,5,6,7] {
  let cur = pixels(frame(.siamese,eye,state)), p = lastPhysics
  let old = pixels(frame(.siamese,eye,state,true))
  let cover = LookPaint.headCover(center: p.headCenter, yaw: p.headYaw.value * 0.50, pitch: p.headPitch.value * 0.36, tilt: p.headTilt.value)
  for y in 0..<460 {
   for x in 0..<720 {
    let i = (y * 720 + x) * 4
    if cur[i..<i+4] == old[i..<i+4] {continue}
    let c = CGPoint(x: (CGFloat(x) + 0.5) / 2, y: (CGFloat(y) + 0.5) / 2)
    let inside = [(-1.0, -1.0), (1, -1), (-1, 1), (1, 1)].allSatisfy { cover.contains(CGPoint(x: c.x + $0.0, y: c.y + $0.1)) }
    if inside {
     precondition((0..<4).allSatisfy { abs(Int(cur[i+$0]) - Int(old[i+$0])) <= 1 }, "Siamese changed inside the head: \(eye), \(state) at \(x),\(y): \(Array(cur[i..<i+4])) vs \(Array(old[i..<i+4]))")
    } else {maskSpill += 1}
   }
  }
  n += 1
 }
}
precondition(maskSpill > 0, "The Siamese mask still spills below the head")
for (name,coat) in [("shorthair",CatCoatTheme.shorthair),("orangeWhite",.orangeWhite)] {
 for state in 0..<8 {
  let c=frame(coat,.referenceHazel,state)
  precondition(pixels(c).filter{$0 != 0}.count>10000,"Empty action render")
  save(c,"\(name)-\(state).png")
 }
}
for (name,coat) in [("black",CatCoatTheme.classicBlack),("siamese",.siamese)] {save(frame(coat,coat == .siamese ? .siameseBlue : .neonChartreuse,0),name+".png")}
save(frame(.shorthair,.softAmber,0),"shorthair-amber.png")
print("PASS: \(n) legacy skin/eye/action frames pixel-identical to the pre-fix renderer (Siamese: inside the head, ±1; \(maskSpill) spilled mask pixels gone); rendered 16 new skin/action frames including turned heads, typing/mouse/third paw, sleep, petting and hunting.")

for (name,coat) in [("shorthair",CatCoatTheme.shorthair),("orangeWhite",.orangeWhite)] {
 save(frame(coat,.softAmber,8),name+"-shoulder-after.png")
 save(frame(coat,.softAmber,8,true),name+"-shoulder-before.png")
}

var oldFaceChanges = 0
for coat in CatCoatTheme.allCases {
 let active = pixels(frame(coat,.softAmber,8)), idle = pixels(frame(coat,.softAmber,9))
 let oldActive = pixels(frame(coat,.softAmber,8,true)), oldIdle = pixels(frame(coat,.softAmber,9,true))
 for y in 160..<342 {
  for x in 240..<490 {
   let i=(y*720+x)*4
   precondition(Array(active[i..<i+4]) == Array(idle[i..<i+4]),"Reaching arm changes face pixels: \(coat)")
   if Array(oldActive[i..<i+4]) != Array(oldIdle[i..<i+4]) {oldFaceChanges += 1}
  }
 }
}
precondition(oldFaceChanges > 0,"Shoulder fixture did not reproduce the old intrusion")
print("PASS: reaching arms leave the face unchanged across all four skins; old fixture contaminated \(oldFaceChanges) pixels")

for coat in CatCoatTheme.allCases {
 for pose in 1...8 {
  let active=pixels(frame(coat,.referenceHazel,8,false,pose)),idle=pixels(frame(coat,.referenceHazel,9,false,pose))
  let yaw:CGFloat=pose % 2 == 0 ? -1 : 1, tilt:CGFloat=pose % 2 == 0 ? -0.15 : 0.15
  let pitch:CGFloat=pose % 4 < 2 ? -1 : 1
  let cx=184+tilt*36+yaw*7.5,cy=126+14+pitch*4.8
  for y in Int((cy-35)*2)..<Int((cy+40)*2) {
   for x in Int((cx-52)*2)..<Int((cx+52)*2) {
    let i=(y*720+x)*4
    precondition(Array(active[i..<i+4]) == Array(idle[i..<i+4]),"Arm intrudes on turned face: \(coat), pose \(pose)")
   }
  }
 }
}
print("PASS: 32 extreme turn/tilt/squash poses preserve face pixels during mouse and typing actions")

precondition(EyeColorTheme.saved("淡金青绿（参考图）") == .referenceHazel)
for eye in EyeColorTheme.allCases {precondition(EyeColorTheme.saved(eye.rawValue) == eye)}
print("PASS: renamed hazel theme restores both old and current saved settings")

let swatch=CGContext(data:nil,width:1,height:1,bitsPerComponent:8,bytesPerRow:4,space:CGColorSpaceCreateDeviceRGB(),bitmapInfo:CGImageAlphaInfo.premultipliedLast.rawValue)!
swatch.setFillColor(NSColor(srgbRed:216.0/255,green:170.0/255,blue:115.0/255,alpha:1).cgColor)   // the look's orange (sRGB)
swatch.fill(CGRect(x:0,y:0,width:1,height:1))
let ginger=Array(UnsafeBufferPointer(start:swatch.data!.assumingMemoryBound(to:UInt8.self),count:4))
for pose in 1...8 {
 let buffer=pixels(frame(.orangeWhite,.referenceHazel,9,false,pose))
 let yaw:CGFloat=pose % 2 == 0 ? -1 : 1,tilt:CGFloat=pose % 2 == 0 ? -0.15 : 0.15
 let pitch:CGFloat=pose % 4 < 2 ? -1 : 1,roll:CGFloat=pose % 2 == 0 ? -0.18 : 0.18
 let cx=184+tilt*36+yaw*7.5,cy=126+14+pitch*4.8
 let x = -yaw*38,y:CGFloat = -8
 let px=Int((cx+x*cos(roll)-y*sin(roll))*2),py=Int((cy+x*sin(roll)+y*cos(roll))*2)
 let offset=(py*720+px)*4
 for channel in 0..<4 {precondition(abs(Int(buffer[offset+channel])-Int(ginger[channel])) <= 2,"Orange-white rear head exposed in pose \(pose)")}
}
print("PASS: orange-white rear head remains orange through left/right, pitch and roll poses")
// A look that paints nothing (or only repeats the base cat) draws exactly the base cat, in every action.
var lookFrames = 0
for (base, coat, eye) in [(LookBase.black, CatCoatTheme.classicBlack, EyeColorTheme.neonChartreuse), (.siamese, .siamese, .siameseBlue),
                          (.shorthair, .shorthair, .referenceHazel), (.orangeWhite, .orangeWhite, .warmAmber)] {
 let empty = Look(name: "Empty", base: base, colors: [:], parts: [:])
 for state in [0, 1, 3, 4, 8] {
  CurrentRenderer.activeLook = nil
  let plain = pixels(frame(coat, eye, state))
  CurrentRenderer.activeLook = LookPaint(empty)
  let worn = pixels(frame(.classicBlack, eye, state))   // the look's base wins over the coat setting
  CurrentRenderer.activeLook = nil
  precondition(plain == worn, "An empty look changed the cat: \(base), action \(state)")
  lookFrames += 1
 }
}
print("PASS: an empty look draws exactly its base cat (\(lookFrames) frames, four bases)")
// The blank base draws Classic black in Blank's own colors (docs/look-format.md); a look's own color replaces one.
let blankOwn: [LookColorKey: LookColor] = [.fur: LookColor(r: 0xFF, g: 0xFF, b: 0xFF, a: 255), .whiskers: LookColor(r: 0x8A, g: 0x8F, b: 0x96, a: 255),
                                           .outline: LookColor(r: 0xB4, g: 0xB9, b: 0xBF, a: 255), .bodyOutline: LookColor(r: 0x9A, g: 0xA0, b: 0xA6, a: 255)]
let pink = LookColor(r: 0xF5, g: 0xC6, b: 0xD0, a: 255)
var blankFrames = 0
for state in [0, 1, 3, 4, 8] {
 for (own, same) in [([LookColorKey: LookColor](), blankOwn), ([.fur: pink], blankOwn.merging([.fur: pink]) { _, b in b })] {
  CurrentRenderer.activeLook = LookPaint(Look(name: "Blank", base: .blank, colors: own, parts: [:]))
  let blank = pixels(frame(.siamese, .neonChartreuse, state))   // the look's base wins over the coat setting
  CurrentRenderer.activeLook = LookPaint(Look(name: "Black", base: .black, colors: same, parts: [:]))
  let black = pixels(frame(.classicBlack, .neonChartreuse, state))
  CurrentRenderer.activeLook = nil
  precondition(blank == black, "A Blank look isn't Classic black in Blank's colors: action \(state), own colors \(own.count)")
  blankFrames += 1
 }
}
print("PASS: the blank base draws Classic black in Blank's colors, a look's own replacing them (\(blankFrames) frames)")
