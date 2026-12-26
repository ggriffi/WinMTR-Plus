import Foundation
import CMTR

public struct WhoisResult: Sendable, Equatable {
    public var server: String
    public var text: String
    public init(server: String, text: String) {
        self.server = server
        self.text = text
    }
    public var isError: Bool { text.hasPrefix("Error:") }
}

public struct WhoisField: Sendable, Equatable {
    public var label: String
    public var value: String
}

/// WHOIS over TCP port 43, following IANA and ARIN referrals.
public enum Whois {
    public static func query(server: String, query: String, timeoutMs: Int32 = 10_000) -> String? {
        var buf = [CChar](repeating: 0, count: 256 * 1024)
        let n = cmtr_whois(server, query, &buf, buf.count, timeoutMs)
        guard n > 0 else { return nil }
        let bytes = buf[0..<n].map { UInt8(bitPattern: $0) }
        let s = String(bytes: bytes, encoding: .utf8) ?? String(bytes: bytes, encoding: .isoLatin1) ?? ""
        return s.replacingOccurrences(of: "\r\n", with: "\n").replacingOccurrences(of: "\r", with: "\n")
    }

    /// Value of the first "key:" line (case-insensitive), trimmed.
    public static func field(_ text: String, _ key: String) -> String {
        for line in text.split(separator: "\n") {
            guard let colon = line.firstIndex(of: ":") else { continue }
            if line[..<colon].caseInsensitiveCompare(key) == .orderedSame {
                return trimField(line[line.index(after: colon)...])
            }
        }
        return ""
    }

    static func registryServer(_ registry: String) -> String? {
        switch registry.lowercased() {
        case "arin": return "whois.arin.net"
        case "ripencc": return "whois.ripe.net"
        case "apnic": return "whois.apnic.net"
        case "lacnic": return "whois.lacnic.net"
        case "afrinic": return "whois.afrinic.net"
        default: return nil
        }
    }

    /// "whois://whois.ripe.net:43" -> "whois.ripe.net"; other schemes -> nil.
    public static func referralHost(_ ref: String) -> String? {
        var r = ref.trimmingCharacters(in: .whitespaces)
        guard !r.isEmpty else { return nil }
        if r.lowercased().hasPrefix("whois://") {
            r = String(r.dropFirst(8))
        } else if r.contains("://") {
            return nil
        }
        if let cut = r.firstIndex(where: { $0 == ":" || $0 == "/" }) {
            r = String(r[..<cut])
        }
        return r.isEmpty ? nil : r
    }

    static func queryFor(_ server: String, _ ip: String) -> String {
        // ARIN: "n" limits the answer to networks.
        server.caseInsensitiveCompare("whois.arin.net") == .orderedSame ? "n + \(ip)" : ip
    }

    /// Blocking WHOIS for an IPv4 address. registry is the Cymru registry name
    /// when known (skips the IANA step), or "".
    public static func lookup(_ a: UInt32, registry: String) -> WhoisResult {
        let ip = IPv4.string(a)
        var server: String
        if let s = registryServer(registry) {
            server = s
        } else {
            guard let iana = query(server: "whois.iana.org", query: ip) else {
                return WhoisResult(server: "whois.iana.org",
                                   text: "Error: could not reach whois.iana.org (TCP port 43 may be blocked).")
            }
            let refer = field(iana, "refer")
            if refer.isEmpty { return WhoisResult(server: "whois.iana.org", text: iana) }
            server = refer
        }

        guard var text = query(server: server, query: queryFor(server, ip)) else {
            return WhoisResult(server: server, text: "Error: no answer from \(server) (TCP port 43 may be blocked).")
        }

        // ARIN hands some blocks to another registry or an ISP's own server.
        if let ref = referralHost(field(text, "ReferralServer")),
           ref.caseInsensitiveCompare(server) != .orderedSame,
           let more = query(server: ref, query: queryFor(ref, ip)) {
            server = ref
            text = more
        }
        return WhoisResult(server: server, text: text)
    }

    /// The interesting fields of a WHOIS answer.
    public static func summary(_ raw: String) -> [WhoisField] {
        let rows: [(String, [String])] = [
            ("Net name", ["NetName", "netname", "owner-id"]),
            ("Organization", ["OrgName", "org-name", "owner", "descr", "Organization"]),
            ("Range", ["NetRange", "inetnum"]),
            ("CIDR", ["CIDR", "route"]),
            ("Country", ["Country", "country"]),
            ("Abuse contact", ["OrgAbuseEmail", "abuse-mailbox", "RAbuseEmail"]),
            ("Updated", ["Updated", "last-modified", "changed"]),
        ]
        var out: [WhoisField] = []
        for (label, keys) in rows {
            var v = ""
            for k in keys where v.isEmpty {
                v = field(raw, k)
            }
            // RIPE puts the abuse address in a comment line instead of a field.
            if v.isEmpty && label == "Abuse contact",
               let p = raw.range(of: "Abuse contact for"),
               let isR = raw.range(of: " is '", range: p.upperBound..<raw.endIndex),
               let close = raw.range(of: "'", range: isR.upperBound..<raw.endIndex) {
                v = String(raw[isR.upperBound..<close.lowerBound])
            }
            if !v.isEmpty { out.append(WhoisField(label: label, value: v)) }
        }
        return out
    }
}
