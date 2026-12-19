/*
==============================================================================
   Curve
   Copyright (c) Thomas Derham

   The modifications for Curve are licensed to you solely under the terms of the
   AGPLv3 license terms.

   CURVE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.
==============================================================================
*/

// The system's music analysis (macOS 27 and later), for the Loop Player's detection: a loop's tempo,
// key and whether it has drums or pitched parts. Called from C++ (see SystemMusicAnalysis.h) on a
// worker thread, which it blocks until the analysis is done. On an older system, or built with an
// SDK without the framework, it says it's unavailable and Curve's own detection does the work.

import Foundation

#if canImport(MusicUnderstanding)
import AVFoundation
import MusicUnderstanding
#endif

/// What's found, given back to C++ as five numbers (see SystemMusicAnalysis.h): a tempo of 0 and a key
/// root of -1 when not found.
struct CurveSystemMusicResult {
    var tempo: Double = 0
    var keyRoot: Double = -1
    var keyMinor: Double = 0
    var drums: Double = -1        // how much of the time the drums are active, 0 to 1; -1 unknown
    var pitched: Double = -1      // the same for bass and other instruments

    func write(to out: UnsafeMutablePointer<Double>) {
        out[0] = tempo; out[1] = keyRoot; out[2] = keyMinor; out[3] = drums; out[4] = pitched
    }
}

@_cdecl("curveSystemMusicAnalysisAvailable")
public func curveSystemMusicAnalysisAvailable() -> Int32 {
#if canImport(MusicUnderstanding)
    if #available(macOS 27.0, *) {
        return 1
    }
#endif
    return 0
}

#if canImport(MusicUnderstanding)
@available(macOS 27.0, *)
private func tonicIndex(_ t: KeyResult.Tonic) -> Double {
    switch t {
    case .c: return 0
    case .cSharp, .dFlat: return 1
    case .d: return 2
    case .dSharp, .eFlat: return 3
    case .e: return 4
    case .f: return 5
    case .fSharp, .gFlat: return 6
    case .g: return 7
    case .gSharp, .aFlat: return 8
    case .a: return 9
    case .aSharp, .bFlat: return 10
    case .b: return 11
    @unknown default: return -1
    }
}

@available(macOS 27.0, *)
private func share(_ ranges: [CMTimeRange]?, of seconds: Double) -> Double {
    guard let ranges = ranges, seconds > 0 else { return 0 }
    let covered = ranges.reduce(0.0) { $0 + $1.duration.seconds }
    return min(1.0, covered / seconds)
}

private final class ResultBox: @unchecked Sendable {
    var result = CurveSystemMusicResult()
    var ok = false
}
#endif

/// Analyzes a file; blocks until done, a minute at most, or until `shouldStop` (asked a few times
/// a second) says to give up. Writes five numbers to `out`; returns 1 if it gave anything.
@_cdecl("curveSystemMusicAnalyze")
public func curveSystemMusicAnalyze(_ path: UnsafePointer<CChar>, _ out: UnsafeMutablePointer<Double>,
                                    _ shouldStop: @convention(c) (UnsafeRawPointer?) -> Int32,
                                    _ context: UnsafeRawPointer?) -> Int32 {
    CurveSystemMusicResult().write(to: out)
#if canImport(MusicUnderstanding)
    if #available(macOS 27.0, *) {
        let url = URL(fileURLWithPath: String(cString: path))
        let box = ResultBox()
        let done = DispatchSemaphore(value: 0)

        let task = Task.detached(priority: .background) {
            defer { done.signal() }

            do {
                let asset = AVURLAsset(url: url)
                let seconds = try await asset.load(.duration).seconds
                let session = try await MusicUnderstandingSession(asset: asset)
                let result = try await session.analyze(for: [.rhythm, .key, .instrumentActivity])

                if let bpm = result.rhythm?.beatsPerMinute, bpm > 0 {
                    box.result.tempo = Double(bpm)
                }

                // The key that covers most of it
                if let ranges = result.key?.ranges, !ranges.isEmpty {
                    var longest: [KeyResult.KeySignature: Double] = [:]
                    for r in ranges { longest[r.value, default: 0] += r.range.duration.seconds }
                    if let best = longest.max(by: { $0.value < $1.value })?.key {
                        box.result.keyRoot = tonicIndex(best.tonic)
                        box.result.keyMinor = best.mode == .minor ? 1 : 0
                    }
                }

                if let activity = result.instrumentActivity {
                    box.result.drums = share(activity.ranges[.drum], of: seconds)
                    box.result.pitched = max(share(activity.ranges[.bass], of: seconds), share(activity.ranges[.other], of: seconds))
                }

                box.ok = true
            } catch {
                box.ok = false
            }
        }

        // Given up on: cancelled, and what it writes meanwhile isn't read
        let giveUp = DispatchTime.now() + .seconds(60)
        while done.wait(timeout: .now() + .milliseconds(100)) == .timedOut {
            if shouldStop(context) != 0 || DispatchTime.now() >= giveUp {
                task.cancel()
                return 0
            }
        }

        box.result.write(to: out)
        return box.ok ? 1 : 0
    }
#endif
    return 0
}
