import AppKit
import Foundation

let output = CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : "mobile/ios/Assets.xcassets/AppIcon.appiconset"
try FileManager.default.createDirectory(atPath: output, withIntermediateDirectories: true)

let entries: [(String, Int, String, String, String)] = [
    ("iphone_20@2x.png",40,"iphone","20x20","2x"),
    ("iphone_20@3x.png",60,"iphone","20x20","3x"),
    ("iphone_29@2x.png",58,"iphone","29x29","2x"),
    ("iphone_29@3x.png",87,"iphone","29x29","3x"),
    ("iphone_40@2x.png",80,"iphone","40x40","2x"),
    ("iphone_40@3x.png",120,"iphone","40x40","3x"),
    ("iphone_60@2x.png",120,"iphone","60x60","2x"),
    ("iphone_60@3x.png",180,"iphone","60x60","3x"),
    ("ipad_20.png",20,"ipad","20x20","1x"),
    ("ipad_20@2x.png",40,"ipad","20x20","2x"),
    ("ipad_29.png",29,"ipad","29x29","1x"),
    ("ipad_29@2x.png",58,"ipad","29x29","2x"),
    ("ipad_40.png",40,"ipad","40x40","1x"),
    ("ipad_40@2x.png",80,"ipad","40x40","2x"),
    ("ipad_76.png",76,"ipad","76x76","1x"),
    ("ipad_76@2x.png",152,"ipad","76x76","2x"),
    ("ipad_83_5@2x.png",167,"ipad","83.5x83.5","2x"),
    ("marketing_1024.png",1024,"ios-marketing","1024x1024","1x")
]

func render(_ size: Int) -> Data {
    // samplesPerPixel 4 (RGBA) requires hasAlpha true; a mismatch makes
    // NSBitmapImageRep return nil and the force-unwrap traps (SIGTRAP/133).
    let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: size, pixelsHigh: size,
        bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
        colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)
    guard let rep = rep else {
        FileHandle.standardError.write(Data("FATAL: NSBitmapImageRep init failed for size \(size)\n".utf8))
        exit(1)
    }
    NSGraphicsContext.saveGraphicsState()
    let context = NSGraphicsContext(bitmapImageRep: rep)!
    NSGraphicsContext.current = context
    let scale = CGFloat(size)
    let rect = NSRect(x: 0, y: 0, width: scale, height: scale)
    NSColor(calibratedRed: 0.043, green: 0.137, blue: 0.282, alpha: 1).setFill()
    NSBezierPath(rect: rect).fill()

    let shield = NSBezierPath()
    shield.move(to: NSPoint(x: scale*0.5, y: scale*0.88))
    shield.line(to: NSPoint(x: scale*0.36, y: scale*0.77))
    shield.line(to: NSPoint(x: scale*0.25, y: scale*0.62))
    shield.line(to: NSPoint(x: scale*0.21, y: scale*0.46))
    shield.line(to: NSPoint(x: scale*0.21, y: scale*0.23))
    shield.line(to: NSPoint(x: scale*0.5, y: scale*0.12))
    shield.line(to: NSPoint(x: scale*0.79, y: scale*0.23))
    shield.line(to: NSPoint(x: scale*0.79, y: scale*0.46))
    shield.line(to: NSPoint(x: scale*0.75, y: scale*0.62))
    shield.line(to: NSPoint(x: scale*0.64, y: scale*0.77))
    shield.close()
    NSColor(calibratedRed: 0.55, green: 0.86, blue: 1, alpha: 0.95).setStroke()
    shield.lineWidth = max(1.5, scale*0.025)
    shield.lineJoinStyle = .round
    shield.stroke()

    let wave = NSBezierPath()
    let points: [(CGFloat, CGFloat)] = [(0.25,0.51),(0.36,0.51),(0.41,0.39),(0.49,0.67),
                  (0.57,0.31),(0.65,0.67),(0.71,0.46),(0.77,0.51)]
    wave.move(to: NSPoint(x: scale*points[0].0, y: scale*(1-points[0].1)))
    for p in points.dropFirst() { wave.line(to: NSPoint(x: scale*p.0, y: scale*(1-p.1))) }
    NSColor(calibratedRed: 0.44, green: 0.89, blue: 1, alpha: 1).setStroke()
    wave.lineWidth = max(2, scale*0.036)
    wave.lineCapStyle = .round
    wave.lineJoinStyle = .round
    wave.stroke()
    context.flushGraphics()
    NSGraphicsContext.restoreGraphicsState()
    return rep.representation(using: .png, properties: [:])!
}

var imageEntries: [[String: Any]] = []
for (filename, size, idiom, pointSize, scaleName) in entries {
    let data = render(size)
    try data.write(to: URL(fileURLWithPath: output).appendingPathComponent(filename))
    imageEntries.append(["filename":filename, "idiom":idiom, "scale":scaleName, "size":pointSize])
}
let catalog: [String: Any] = ["images": imageEntries, "info":["author":"xcode","version":1]]
let json = try JSONSerialization.data(withJSONObject: catalog, options:[.prettyPrinted,.sortedKeys])
try json.write(to: URL(fileURLWithPath: output).appendingPathComponent("Contents.json"))
print("Generated \(imageEntries.count) VoiceConnect iOS app icons in \(output)")
