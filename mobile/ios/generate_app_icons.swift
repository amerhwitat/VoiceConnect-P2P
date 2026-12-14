import AppKit
import Foundation

let output = CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : "mobile/ios/Assets.xcassets/AppIcon.appiconset"
let source = URL(fileURLWithPath: "assets/brand/voiceconnect-app-icon.svg")
guard let image = NSImage(contentsOf: source) else {
    fputs("Unable to load VoiceConnect SVG app icon at \(source.path)\n", stderr)
    exit(1)
}
let directory = URL(fileURLWithPath: output, isDirectory: true)
try FileManager.default.createDirectory(at: directory, withIntermediateDirectories: true)
let slots: [(String, Double, String, Int)] = [
    ("iphone", 20, "2x", 40), ("iphone", 20, "3x", 60),
    ("iphone", 29, "2x", 58), ("iphone", 29, "3x", 87),
    ("iphone", 40, "2x", 80), ("iphone", 40, "3x", 120),
    ("iphone", 60, "2x", 120), ("iphone", 60, "3x", 180),
    ("ipad", 20, "1x", 20), ("ipad", 20, "2x", 40),
    ("ipad", 29, "1x", 29), ("ipad", 29, "2x", 58),
    ("ipad", 40, "1x", 40), ("ipad", 40, "2x", 80),
    ("ipad", 76, "1x", 76), ("ipad", 76, "2x", 152),
    ("ipad", 83.5, "2x", 167), ("ios-marketing", 1024, "1x", 1024)
]
var images: [[String: Any]] = []
for (idiom, points, scale, pixels) in slots {
    let name = "AppIcon-\(pixels).png"
    let size = NSSize(width: pixels, height: pixels)
    let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: pixels, pixelsHigh: pixels, bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
    NSGraphicsContext.saveGraphicsState()
    NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: rep)
    image.draw(in: NSRect(origin: .zero, size: size), from: .zero, operation: .copy, fraction: 1)
    NSGraphicsContext.restoreGraphicsState()
    try rep.representation(using: .png, properties: [:])!.write(to: directory.appendingPathComponent(name))
    let dimension = points == points.rounded() ? String(Int(points)) : String(points)
    images.append(["filename": name, "idiom": idiom, "scale": scale, "size": "\(dimension)x\(dimension)"])
}
let contents: [String: Any] = ["images": images, "info": ["author": "xcode", "version": 1]]
let json = try JSONSerialization.data(withJSONObject: contents, options: [.prettyPrinted, .sortedKeys])
try json.write(to: directory.appendingPathComponent("Contents.json"))
print("Generated \(images.count) iOS app icon sizes, including the 1024px App Store icon.")
