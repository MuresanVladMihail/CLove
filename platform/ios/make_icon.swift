// platform/ios/make_icon.swift -- turn a game's icon into the 1024 x 1024
// opaque PNG an iOS app icon set needs (actool makes every other size).
//
//   xcrun swift make_icon.swift <in.png> <out.png> [RRGGBB background]
//
// Game icons are often tiny pixel art (32 x 32), so an icon smaller than the
// target is scaled by the largest WHOLE factor that fits, nearest-neighbour,
// and centred: every source pixel becomes a sharp square, never a blur. Only
// an icon larger than the target is scaled down smoothly. Transparent pixels
// are flattened onto the background colour (default black): the App Store
// rejects an app icon with an alpha channel. CMakeLists.txt runs this.
import CoreGraphics
import Foundation
import ImageIO
import UniformTypeIdentifiers

func fail(_ message: String) -> Never {
    FileHandle.standardError.write(("make_icon: " + message + "\n").data(using: .utf8)!)
    exit(1)
}

let args = CommandLine.arguments
guard args.count >= 3 else { fail("usage: make_icon.swift <in> <out> [RRGGBB]") }
let size = 1024

var hex = args.count >= 4 ? args[3] : "000000"
if hex.hasPrefix("#") { hex.removeFirst() }
guard hex.count == 6, let rgb = UInt32(hex, radix: 16) else { fail("bad colour '\(hex)', want RRGGBB") }

guard let source = CGImageSourceCreateWithURL(URL(fileURLWithPath: args[1]) as CFURL, nil),
      let image = CGImageSourceCreateImageAtIndex(source, 0, nil) else {
    fail("cannot read \(args[1])")
}

let w = image.width, h = image.height
let side = max(w, h)
var scale: Double
var quality: CGInterpolationQuality
if side <= size {
    scale = Double(size / side)              // whole factor: crisp pixels
    quality = .none
} else {
    scale = Double(size) / Double(side)      // a big painted icon: smooth
    quality = .high
}
let dw = Int((Double(w) * scale).rounded()), dh = Int((Double(h) * scale).rounded())

guard let space = CGColorSpace(name: CGColorSpace.sRGB),
      let ctx = CGContext(data: nil, width: size, height: size, bitsPerComponent: 8,
                          bytesPerRow: 0, space: space,
                          bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue) else {
    fail("cannot create a bitmap context")
}
ctx.setFillColor(red: CGFloat((rgb >> 16) & 0xff) / 255, green: CGFloat((rgb >> 8) & 0xff) / 255,
                 blue: CGFloat(rgb & 0xff) / 255, alpha: 1)
ctx.fill(CGRect(x: 0, y: 0, width: size, height: size))
ctx.interpolationQuality = quality
ctx.setShouldAntialias(false)
ctx.draw(image, in: CGRect(x: (size - dw) / 2, y: (size - dh) / 2, width: dw, height: dh))

guard let out = ctx.makeImage(),
      let dest = CGImageDestinationCreateWithURL(URL(fileURLWithPath: args[2]) as CFURL,
                                                 UTType.png.identifier as CFString, 1, nil) else {
    fail("cannot create \(args[2])")
}
CGImageDestinationAddImage(dest, out, nil)
guard CGImageDestinationFinalize(dest) else { fail("cannot write \(args[2])") }
print("make_icon: \(args[1]) \(w)x\(h) -> \(args[2]) \(size)x\(size), x\(scale)\(quality == .none ? " nearest" : "")")
