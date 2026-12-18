// tests/ios_present/screen_check.swift -- how much of a screenshot is red.
//
//   xcrun swift tests/ios_present/screen_check.swift <png> [least fraction]
//
// Prints the fractions of pixels that are red (R > 200, G < 60, B < 60) and
// green (the test's canvas), and exits 0 when red is at least the given
// fraction (default 0.98: the simulator may draw its home indicator over the
// bottom of the screen) and no pixel is green.
import CoreGraphics
import Foundation
import ImageIO

let arguments = CommandLine.arguments
guard arguments.count >= 2 else {
    print("usage: screen_check.swift <png> [least fraction]")
    exit(2)
}
let least = arguments.count >= 3 ? Double(arguments[2]) ?? 0.98 : 0.98
let url = URL(fileURLWithPath: arguments[1])
guard let source = CGImageSourceCreateWithURL(url as CFURL, nil),
      let image = CGImageSourceCreateImageAtIndex(source, 0, nil)
else {
    print("screen_check: cannot read \(arguments[1])")
    exit(2)
}
let width = image.width
let height = image.height
var pixels = [UInt8](repeating: 0, count: width * height * 4)
let drawn = pixels.withUnsafeMutableBytes { buffer -> Bool in
    guard let context = CGContext(
        data: buffer.baseAddress, width: width, height: height, bitsPerComponent: 8,
        bytesPerRow: width * 4, space: CGColorSpaceCreateDeviceRGB(),
        bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)
    else { return false }
    context.draw(image, in: CGRect(x: 0, y: 0, width: width, height: height))
    return true
}
guard drawn else {
    print("screen_check: cannot draw \(arguments[1])")
    exit(2)
}
var red = 0
var green = 0
for i in stride(from: 0, to: pixels.count, by: 4) {
    let (r, g, b) = (pixels[i], pixels[i + 1], pixels[i + 2])
    if r > 200 && g < 60 && b < 60 {
        red += 1
    } else if g > 200 && r < 60 && b < 60 {
        green += 1
    }
}
let total = Double(width * height)
let fraction = Double(red) / total
print(String(format: "screen_check: %@ %dx%d, %.4f red (at least %.2f), %.4f green (none)",
             url.lastPathComponent, width, height, fraction, least, Double(green) / total))
exit(fraction >= least && green == 0 ? 0 : 1)
