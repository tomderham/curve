// Draws the background of the installer disk image's window: an arrow from Curve to the
// Applications folder, and a line saying to drag it there. With --plug-ins, also a line about the
// plug-ins for DAWs, beside the icon that opens their download, in a taller window.
//
//   swift scripts/make_dmg_background.swift <output.tiff> [--plug-ins]
//
// prepare_publish.sh runs it each time it makes the DMG.
//
// Writes a TIFF holding the image at 1x and 2x, so it's sharp on Retina displays. The layout
// matches the window and icon positions prepare_publish.sh gives create-dmg. The text sits just
// below the icons' names: Finder in macOS 27 shows the toolbar and status bar even when asked not
// to, which hides the bottom of the window.

import AppKit

let withPlugins = CommandLine.arguments.contains("--plug-ins")
let width = 600.0, height = withPlugins ? 500.0 : 400.0   // the window's content area, in points
let textY = 250.0                           // the line of text's center, from the top
let iconY = 140.0                           // the icons' centers, from the top
let appX = 160.0, applicationsX = 440.0
let linkY = 350.0                           // the download link's icon, below Applications
// Light, as Finder draws the icons' names in black over a background picture, even in dark mode
let background = NSColor(srgbRed: 0xf3 / 255.0, green: 0xf5 / 255.0, blue: 0xf6 / 255.0, alpha: 1)
let signal = NSColor(srgbRed: 0x3f / 255.0, green: 0x9a / 255.0, blue: 0x22 / 255.0, alpha: 1)
let text = NSColor(srgbRed: 0x20 / 255.0, green: 0x26 / 255.0, blue: 0x2b / 255.0, alpha: 1)

func draw(scale: Double) -> NSBitmapImageRep {
    let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: Int(width * scale), pixelsHigh: Int(height * scale),
                               bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
                               colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
    rep.size = NSSize(width: width, height: height)

    NSGraphicsContext.saveGraphicsState()
    NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: rep)

    background.setFill()
    NSRect(x: 0, y: 0, width: width, height: height).fill()

    // AppKit counts up from the bottom; the layout is from the top
    let y = height - iconY

    // The arrow, between the icons, curving up a little like the plug-in wires in Curve
    let start = NSPoint(x: appX + 72, y: y), end = NSPoint(x: applicationsX - 78, y: y)
    let wire = NSBezierPath()
    wire.move(to: start)
    wire.curve(to: end, controlPoint1: NSPoint(x: start.x + 50, y: y + 22), controlPoint2: NSPoint(x: end.x - 50, y: y + 22))
    wire.lineWidth = 5
    wire.lineCapStyle = .round
    signal.setStroke()
    wire.stroke()

    let head = NSBezierPath()
    head.move(to: NSPoint(x: end.x + 10, y: y - 1))
    head.line(to: NSPoint(x: end.x - 9, y: y + 12))
    head.line(to: NSPoint(x: end.x - 6, y: y - 10))
    head.close()
    signal.setFill()
    head.fill()

    let paragraph = NSMutableParagraphStyle()
    paragraph.alignment = .center
    let label = NSAttributedString(string: "Drag Curve to Applications, then open it from there",
                                   attributes: [.font: NSFont.systemFont(ofSize: 14, weight: .medium),
                                                .foregroundColor: text,
                                                .paragraphStyle: paragraph])
    label.draw(in: NSRect(x: 0, y: height - textY - 12, width: width, height: 24))

    if withPlugins {
        let rule = NSBezierPath()
        rule.move(to: NSPoint(x: 40, y: height - 280))
        rule.line(to: NSPoint(x: width - 40, y: height - 280))
        rule.lineWidth = 1
        text.withAlphaComponent(0.15).setStroke()
        rule.stroke()

        let left = NSMutableParagraphStyle()
        left.lineSpacing = 3
        let about = NSMutableAttributedString(string: "Use a DAW?\n",
                                              attributes: [.font: NSFont.systemFont(ofSize: 14, weight: .semibold),
                                                           .foregroundColor: text, .paragraphStyle: left])
        about.append(NSAttributedString(string: "Many of Curve's built-in plug-ins are also\navailable as AUs and VST3s. Double-click\nthe link to download them.",
                                        attributes: [.font: NSFont.systemFont(ofSize: 13),
                                                     .foregroundColor: text, .paragraphStyle: left]))
        about.draw(in: NSRect(x: 50, y: height - linkY - 45, width: 310, height: 90))
    }

    NSGraphicsContext.restoreGraphicsState()
    return rep
}

let output = CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : "dmg-background.tiff"
let image = NSImage(size: NSSize(width: width, height: height))
image.addRepresentation(draw(scale: 1))
image.addRepresentation(draw(scale: 2))

guard let tiff = image.tiffRepresentation(using: .lzw, factor: 0) else { fatalError("Couldn't make the TIFF") }
try! tiff.write(to: URL(fileURLWithPath: output))
print("Wrote \(output)")
