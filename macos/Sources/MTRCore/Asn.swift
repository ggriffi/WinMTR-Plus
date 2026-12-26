import Foundation
import CMTR

/// Network owner of one address.
public struct AsnInfo: Sendable, Equatable {
    public enum State: Sendable { case none, pending, done, failed, special }

    public var state: State = .none
    public var asn = ""          // primary origin AS, digits only
    public var asnAll = ""       // every origin AS when a prefix is multi-homed
    public var prefix = ""
    public var cc = ""
    public var registry = ""     // arin, ripencc, apnic, lacnic, afrinic
    public var allocated = ""
    public var name = ""         // AS name; for .special, the address class

    public init() {}

    /// "AS13335", or "" when unknown.
    public var label: String { state == .done && !asn.isEmpty ? "AS\(asn)" : "" }

    /// Text for the ASN column.
    public var column: String {
        switch state {
        case .done: return label
        case .special: return "-"
        case .pending: return "..."
        default: return ""
        }
    }

    /// Text for the Network column.
    public var network: String {
        switch state {
        case .done: return cc.isEmpty ? name : "\(name) [\(cc)]"
        case .special: return name
        default: return ""
        }
    }
}

/// Team Cymru IP-to-ASN lookups over DNS (origin.asn.cymru.com / asn.cymru.com).
public enum Asn {
    /// Address classes with no public owner, or nil for public addresses.
    public static func specialRange(_ a: UInt32) -> String? {
        let b1 = (a >> 24) & 0xff, b2 = (a >> 16) & 0xff
        if b1 == 10 { return "Private (RFC 1918)" }
        if b1 == 172 && (b2 & 0xf0) == 16 { return "Private (RFC 1918)" }
        if b1 == 192 && b2 == 168 { return "Private (RFC 1918)" }
        if b1 == 100 && (b2 & 0xc0) == 64 { return "Carrier-grade NAT (RFC 6598)" }
        if b1 == 127 { return "Loopback" }
        if b1 == 169 && b2 == 254 { return "Link-local" }
        if b1 == 0 { return "Reserved" }
        if b1 >= 224 && b1 < 240 { return "Multicast" }
        if b1 >= 240 { return "Reserved" }
        if b1 == 198 && (b2 & 0xfe) == 18 { return "Benchmarking (RFC 2544)" }
        return nil
    }

    static func fields(_ txt: String) -> [String] {
        txt.split(separator: "|", omittingEmptySubsequences: false).map { trimField($0) }
    }

    /// Parses "13335 | 1.1.1.0/24 | AU | apnic | 2011-08-11".
    public static func parseOrigin(_ txt: String, into info: inout AsnInfo) -> Bool {
        let f = fields(txt)
        guard f.count >= 4, !f[0].isEmpty else { return false }
        info.asnAll = f[0]
        info.asn = String(f[0].split(separator: " ").first ?? "")
        info.prefix = f[1]
        info.cc = f[2]
        info.registry = f[3]
        info.allocated = f.count > 4 ? f[4] : ""
        return true
    }

    /// Parses "13335 | US | arin | 2010-07-14 | CLOUDFLARENET, US" to "CLOUDFLARENET".
    public static func parseAsName(_ txt: String) -> String {
        let f = fields(txt)
        guard f.count >= 5 else { return "" }
        var name = f[4]
        // Cymru appends ", CC"
        if let r = name.range(of: ", ", options: .backwards),
           name.distance(from: r.lowerBound, to: name.endIndex) == 4 {
            name = String(name[..<r.lowerBound])
        }
        return name
    }

    static func txt(_ name: String) -> String? {
        var buf = [CChar](repeating: 0, count: 2048)
        guard cmtr_txt(name, &buf, buf.count) == 0 else { return nil }
        return String(cString: buf)
    }

    // AS names barely change: cache them across hops and traces.
    private static let cacheLock = NSLock()
    nonisolated(unsafe) private static var nameCache: [String: String] = [:]

    static func asName(_ asn: String) -> String {
        cacheLock.lock()
        let hit = nameCache[asn]
        cacheLock.unlock()
        if let hit { return hit }

        let name = txt("AS\(asn).asn.cymru.com").map(parseAsName) ?? ""
        cacheLock.lock()
        nameCache[asn] = name
        cacheLock.unlock()
        return name
    }

    /// Blocking lookup. Never returns .pending.
    public static func lookup(_ a: UInt32) -> AsnInfo {
        var info = AsnInfo()
        if let special = specialRange(a) {
            info.state = .special
            info.name = special
            return info
        }
        let q = "\(a & 0xff).\((a >> 8) & 0xff).\((a >> 16) & 0xff).\((a >> 24) & 0xff).origin.asn.cymru.com"
        guard let t = txt(q), parseOrigin(t, into: &info) else {
            info.state = .failed
            return info
        }
        if !info.asn.isEmpty {
            info.name = asName(info.asn)
        }
        info.state = .done
        return info
    }
}
