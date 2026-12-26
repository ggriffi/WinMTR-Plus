import Foundation

/// Command-line options, shared by the GUI (pre-fill and autostart) and the
/// headless --report mode.
public struct LaunchOptions: Equatable {
    public var report = false
    public var help = false
    public var numeric = false
    public var noASN = false
    public var mode: TraceMode?
    public var count: Int?
    public var interval: Double?
    public var payload: Int?
    public var format: ReportFormat = .text
    public var host: String?
    public var errors: [String] = []
    public var unknown: [String] = []

    public init() {}

    public static func parse(_ args: [String]) -> LaunchOptions {
        var o = LaunchOptions()
        var i = 0

        func value() -> String? {
            guard i + 1 < args.count else { return nil }
            i += 1
            return args[i]
        }

        while i < args.count {
            let a = args[i]
            switch a {
            case "--report", "-r": o.report = true
            case "--help", "-h": o.help = true
            case "--numeric", "-n": o.numeric = true
            case "--no-asn": o.noASN = true
            case "--csv": o.format = .csv
            case "--html": o.format = .html
            case "--mode", "-M":
                if let v = value(), let m = TraceMode(argument: v) { o.mode = m }
                else { o.errors.append("--mode needs mtr, ping or trace") }
            case "--count", "-c":
                if let v = value(), let n = Int(v), n > 0 { o.count = n }
                else { o.errors.append("--count needs a positive number") }
            case "--interval", "-i":
                if let v = value(), let d = Double(v), d >= Limits.minInterval, d <= Limits.maxInterval { o.interval = d }
                else { o.errors.append("--interval needs \(Limits.minInterval)-\(Int(Limits.maxInterval)) seconds") }
            case "--size", "-s":
                if let v = value(), let n = Int(v), n >= Limits.minPayload, n <= Limits.maxPayload { o.payload = n }
                else { o.errors.append("--size needs \(Limits.minPayload)-\(Limits.maxPayload) bytes") }
            default:
                if a.hasPrefix("-") {
                    // Options macOS or Xcode add (-NSDocumentRevisionsDebugMode YES, -psn_0_123):
                    // remember them, and skip their value so it isn't taken for the host.
                    o.unknown.append(a)
                    if !a.hasPrefix("-psn"), i + 1 < args.count, !args[i + 1].hasPrefix("-") { i += 1 }
                } else {
                    o.host = a
                }
            }
            i += 1
        }
        return o
    }
}
