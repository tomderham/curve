// Gives the installer disk image's download link an icon of its own, in place of the system's one for
// web links: Curve's icon with a download badge.
//
//   swift scripts/set_link_icon.swift <Curve's icon.png> <link.webloc>
//
// prepare_publish.sh runs it each time it makes the DMG.

import AppKit

guard CommandLine.arguments.count == 3, let curve = NSImage(contentsOfFile: CommandLine.arguments[1]) else {
    fatalError("Usage: set_link_icon.swift <icon.png> <link.webloc>")
}

let green = NSColor(srgbRed: 0x3f / 255.0, green: 0x9a / 255.0, blue: 0x22 / 255.0, alpha: 1)

func draw(pixels: Int) -> NSBitmapImageRep {
    let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: pixels, pixelsHigh: pixels,
                               bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
                               colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
    NSGraphicsContext.saveGraphicsState()
    NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: rep)
    NSGraphicsContext.current?.imageInterpolation = .high

    // Laid out on a 512-point square
    let transform = NSAffineTransform()
    transform.scale(by: Double(pixels) / 512)
    transform.concat()

    curve.draw(in: NSRect(x: 0, y: 0, width: 512, height: 512))

    // The badge, at the bottom right, with a white edge
    let badge = NSRect(x: 296, y: 16, width: 200, height: 200)
    NSColor.white.setFill()
    NSBezierPath(ovalIn: badge).fill()
    green.setFill()
    NSBezierPath(ovalIn: badge.insetBy(dx: 12, dy: 12)).fill()

    let arrow = NSBezierPath()
    arrow.move(to: NSPoint(x: badge.midX, y: badge.midY + 48))
    arrow.line(to: NSPoint(x: badge.midX, y: badge.midY - 44))
    arrow.move(to: NSPoint(x: badge.midX - 40, y: badge.midY - 6))
    arrow.line(to: NSPoint(x: badge.midX, y: badge.midY - 46))
    arrow.line(to: NSPoint(x: badge.midX + 40, y: badge.midY - 6))
    arrow.lineWidth = 20
    arrow.lineCapStyle = .round
    arrow.lineJoinStyle = .round
    NSColor.white.setStroke()
    arrow.stroke()

    NSGraphicsContext.restoreGraphicsState()
    return rep
}

let icon = NSImage(size: NSSize(width: 512, height: 512))
for pixels in [32, 64, 128, 256, 512, 1024] {
    let rep = draw(pixels: pixels)
    rep.size = NSSize(width: min(pixels, 512), height: min(pixels, 512))
    icon.addRepresentation(rep)
}

guard NSWorkspace.shared.setIcon(icon, forFile: CommandLine.arguments[2]) else { fatalError("Couldn't set the icon") }
