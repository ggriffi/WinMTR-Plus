import Foundation
import CMTR

/// Branding. Keep the "based on" credit: GPL v2 requires preserving original notices.
public enum AppInfo {
    public static let name = "WinMTR+"
    public static let version = "1.1.0"
    public static let author = "ggrif"
    public static let basedOn = "Based on WinMTR 0.92 by Appnor MSP / V. L. Stanimir (GPL v2)"
    public static var copyright: String { "\(name) \(version) for macOS by \(author). \(basedOn)" }
}

public enum Limits {
    public static let maxHops = 30
    public static let historySize = 120      // per-hop RTT samples kept for the graph
    public static let traceProbes = 3        // probes per hop in traceroute mode
    public static let pingTTL: Int32 = 64
    public static let replyTimeout = 3.0     // seconds before a probe counts as lost
    public static let minInterval = 0.1
    public static let maxInterval = 60.0
    public static let minPayload = 0
    public static let maxPayload = 8192
}

public enum TraceMode: Int, CaseIterable, Identifiable, Sendable {
    case mtr = 0          // continuous per-hop statistics
    case ping = 1         // continuous ping of the destination only
    case traceroute = 2   // one pass, Limits.traceProbes per hop, then stop

    public var id: Int { rawValue }

    public var title: String {
        switch self {
        case .mtr: return "MTR"
        case .ping: return "Ping"
        case .traceroute: return "Traceroute"
        }
    }

    /// Accepts mtr | ping | trace | traceroute | tracert | 0 | 1 | 2.
    public init?(argument: String) {
        switch argument.lowercased() {
        case "mtr", "0": self = .mtr
        case "ping", "1": self = .ping
        case "trace", "traceroute", "tracert", "2": self = .traceroute
        default: return nil
        }
    }
}

public enum ReportFormat: Sendable {
    case text, csv, html

    public var fileExtension: String {
        switch self {
        case .text: return "txt"
        case .csv: return "csv"
        case .html: return "html"
        }
    }
}

/// IPv4 helpers. Addresses are UInt32 in host byte order; 0 means "none".
public enum IPv4 {
    public static func string(_ a: UInt32) -> String {
        "\((a >> 24) & 0xff).\((a >> 16) & 0xff).\((a >> 8) & 0xff).\(a & 0xff)"
    }

    public static func parse(_ s: String) -> UInt32? {
        let parts = s.split(separator: ".", omittingEmptySubsequences: false)
        guard parts.count == 4 else { return nil }
        var v: UInt32 = 0
        for p in parts {
            guard let n = UInt32(p), n < 256 else { return nil }
            v = (v << 8) | n
        }
        return v
    }

    /// Dotted address or host name (blocking DNS lookup).
    public static func resolve(_ host: String) -> UInt32? {
        if let v = parse(host) { return v }
        var a: UInt32 = 0
        return cmtr_resolve(host, &a) == 0 ? UInt32(bigEndian: a) : nil
    }

    /// Reverse DNS (blocking). nil when there is no PTR record.
    public static func reverse(_ a: UInt32) -> String? {
        var buf = [CChar](repeating: 0, count: 1025)
        guard cmtr_reverse(a.bigEndian, &buf, buf.count) == 0 else { return nil }
        return String(cString: buf)
    }
}

/// Statistics for one hop. Same definitions as the Windows build.
public struct HopStats: Sendable, Equatable {
    public var address: UInt32 = 0     // first address that answered at this TTL
    public var name = ""               // reverse DNS name
    public var status = ""             // ICMP error text, when the hop sent one
    public var xmit = 0                // probes sent
    public var returned = 0            // replies received
    public var pending = 0             // probes still waiting for a reply
    public var last = 0.0
    public var best = 0.0
    public var worst = 0.0
    var total = 0.0
    var sumsq = 0.0
    var jitterTotal = 0.0
    var jitterCount = 0
    public private(set) var history: [Double] = []   // oldest first, -1 = lost
    public var asn = AsnInfo()

    public init() {}

    public mutating func recordReply(_ rtt: Double) {
        if returned > 0 {
            jitterTotal += abs(rtt - last)
            jitterCount += 1
        }
        if returned == 0 || rtt < best { best = rtt }
        if rtt > worst { worst = rtt }
        last = rtt
        total += rtt
        sumsq += rtt * rtt
        returned += 1
        push(rtt)
    }

    public mutating func recordLoss() {
        push(-1)
    }

    private mutating func push(_ v: Double) {
        history.append(v)
        if history.count > Limits.historySize {
            history.removeFirst(history.count - Limits.historySize)
        }
    }

    /// Loss over probes that have been answered or timed out (not those in flight).
    public var loss: Double {
        let done = xmit - pending
        guard done > 0 else { return 0 }
        return max(0, 100.0 - 100.0 * Double(returned) / Double(done))
    }

    public var avg: Double { returned == 0 ? 0 : total / Double(returned) }

    public var stdev: Double {
        guard returned > 1 else { return 0 }
        let mean = avg
        let variance = sumsq / Double(returned) - mean * mean
        return variance > 0 ? variance.squareRoot() : 0
    }

    public var jitter: Double { jitterCount == 0 ? 0 : jitterTotal / Double(jitterCount) }

    public var ip: String { address == 0 ? "" : IPv4.string(address) }

    public var displayName: String {
        if !name.isEmpty { return name }
        if address != 0 { return ip }
        if !status.isEmpty { return status }
        return "No response from host"
    }
}

func trimField<S: StringProtocol>(_ s: S) -> String {
    s.trimmingCharacters(in: CharacterSet.whitespacesAndNewlines.union(CharacterSet(charactersIn: "\"")))
}
