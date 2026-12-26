import Foundation

func lpad(_ s: String, _ w: Int) -> String {
    s.count >= w ? s : String(repeating: " ", count: w - s.count) + s
}

func rpad(_ s: String, _ w: Int) -> String {
    let t = s.count > w ? String(s.prefix(w)) : s
    return t + String(repeating: " ", count: w - t.count)
}

func f1(_ d: Double) -> String { String(format: "%.1f", d) }

/// Text, CSV and HTML reports, matching the Windows build.
public enum Report {
    /// Distinct origin ASes along the route, in order: "AS7018 > AS13335".
    public static func asPath(_ hops: [HopStats]) -> String {
        var path: [String] = []
        for h in hops {
            let label = h.asn.label
            if !label.isEmpty && label != path.last { path.append(label) }
        }
        return path.joined(separator: " > ")
    }

    public static func defaultFileName(target: String, started: Date, format: ReportFormat) -> String {
        let bad = CharacterSet(charactersIn: "\\/:*?\"<>| ")
        let t = String((target.isEmpty ? "trace" : target).unicodeScalars.map { bad.contains($0) ? "_" : Character($0) })
        let df = DateFormatter()
        df.dateFormat = "yyyyMMdd-HHmmss"
        return "winmtr-\(t)-\(df.string(from: started)).\(format.fileExtension)"
    }

    static func html(_ s: String) -> String {
        s.replacingOccurrences(of: "&", with: "&amp;")
            .replacingOccurrences(of: "<", with: "&lt;")
            .replacingOccurrences(of: ">", with: "&gt;")
            .replacingOccurrences(of: "\"", with: "&quot;")
    }

    static func csv(_ s: String) -> String {
        "\"" + s.replacingOccurrences(of: "\"", with: "\"\"") + "\""
    }

    public static func build(_ format: ReportFormat, hops: [HopStats], target: String,
                             mode: TraceMode, started: Date) -> String {
        let df = DateFormatter()
        df.dateFormat = "yyyy-MM-dd HH:mm:ss"
        let when = df.string(from: started)
        let target = target.isEmpty ? "(none)" : target
        let path = asPath(hops)

        switch format {
        case .text:
            let header = lpad("Nr", 3) + "  " + rpad("Host", 40) + " " + rpad("ASN", 9) + " " + rpad("Network", 24) + " "
                + lpad("Loss%", 7) + " " + lpad("Sent", 5) + " " + lpad("Recv", 5) + " " + lpad("Best", 6) + " "
                + lpad("Avg", 7) + " " + lpad("Worst", 6) + " " + lpad("Last", 6) + " " + lpad("StDev", 6) + " " + lpad("Jitter", 6)
            let sep = String(repeating: "-", count: header.count)
            var out = "\(AppInfo.name) \(AppInfo.version) report\nTarget:  \(target)\nMode:    \(mode.title)\nStarted: \(when)\n"
            if !path.isEmpty { out += "AS path: \(path)\n" }
            out += "\n" + header + "\n" + sep + "\n"
            for (i, h) in hops.enumerated() {
                out += lpad("\(i + 1)", 3) + "  " + rpad(h.displayName, 40) + " " + rpad(h.asn.column, 9) + " "
                    + rpad(h.asn.network, 24) + " " + lpad(f1(h.loss) + "%", 7) + " " + lpad("\(h.xmit)", 5) + " "
                    + lpad("\(h.returned)", 5) + " " + lpad(f1(h.best), 6) + " " + lpad(f1(h.avg), 7) + " "
                    + lpad(f1(h.worst), 6) + " " + lpad(f1(h.last), 6) + " " + lpad(f1(h.stdev), 6) + " "
                    + lpad(f1(h.jitter), 6) + "\n"
            }
            out += sep + "\n" + AppInfo.copyright + "\n"
            return out

        case .csv:
            var out = "Hop,Host,IP,ASN,Network,Prefix,Country,Loss%,Sent,Recv,Best,Avg,Worst,Last,StDev,Jitter,Target,Mode,Started\n"
            for (i, h) in hops.enumerated() {
                let a = h.asn
                let done = a.state == .done
                let cols: [String] = [
                    "\(i + 1)", csv(h.displayName), h.ip, a.label,
                    csv(done || a.state == .special ? a.name : ""), done ? a.prefix : "", done ? a.cc : "",
                    f1(h.loss), "\(h.xmit)", "\(h.returned)", f1(h.best), f1(h.avg), f1(h.worst), f1(h.last),
                    f1(h.stdev), f1(h.jitter), csv(target), mode.title, when,
                ]
                out += cols.joined(separator: ",") + "\n"
            }
            return out

        case .html:
            var out = """
            <!DOCTYPE html>
            <html><head><meta charset="utf-8"><title>\(AppInfo.name) report - \(html(target))</title>
            <style>body{font-family:-apple-system,Segoe UI,Arial,sans-serif;margin:24px;color:#222}\
            table{border-collapse:collapse}th,td{border:1px solid #ccc;padding:4px 10px}\
            th{background:#f2f2f2}td.n{text-align:right;font-variant-numeric:tabular-nums}\
            tr.warn td{color:#c06e00}tr.bad td{color:#c80000}tr.none td{color:#888}\
            p.meta{color:#555}</style></head><body>
            <h2>\(AppInfo.name) report</h2>
            <p class="meta">Target: <b>\(html(target))</b><br>Mode: \(mode.title)<br>Started: \(when)
            """
            if !path.isEmpty { out += "<br>AS path: \(html(path))" }
            out += "</p>\n<table>\n<tr><th>Nr</th><th>Host</th><th>IP</th><th>ASN</th><th>Network</th><th>Loss %</th>"
                + "<th>Sent</th><th>Recv</th><th>Best</th><th>Avg</th><th>Worst</th><th>Last</th><th>StDev</th><th>Jitter</th></tr>\n"
            for (i, h) in hops.enumerated() {
                let cls = h.address == 0 ? "none" : (h.loss >= 20 ? "bad" : (h.loss > 0 ? "warn" : ""))
                let nums = [f1(h.loss), "\(h.xmit)", "\(h.returned)", f1(h.best), f1(h.avg), f1(h.worst),
                            f1(h.last), f1(h.stdev), f1(h.jitter)]
                out += "<tr class=\"\(cls)\"><td class=\"n\">\(i + 1)</td><td>\(html(h.displayName))</td><td>\(h.ip)</td>"
                    + "<td>\(html(h.asn.column))</td><td>\(html(h.asn.network))</td>"
                    + nums.map { "<td class=\"n\">\($0)</td>" }.joined() + "</tr>\n"
            }
            out += "</table>\n<p class=\"meta\">\(html(AppInfo.copyright))</p>\n</body></html>\n"
            return out
        }
    }
}

/// The text shown in the Hop Details window.
public enum HopDetails {
    static func row(_ label: String, _ value: String) -> String {
        "  " + label.padding(toLength: 16, withPad: " ", startingAt: 0) + " " + value + "\n"
    }

    /// `whois` is nil while the lookup is still running.
    public static func render(index: Int, count: Int, hop h: HopStats, asn: AsnInfo, whois: WhoisResult?) -> String {
        let ip = h.ip
        let head: String
        if h.address == 0 {
            head = "Hop \(index + 1) of \(count): no reply"
        } else if h.name.isEmpty || h.name == ip {
            head = "Hop \(index + 1) of \(count): \(ip)"
        } else {
            head = "Hop \(index + 1) of \(count): \(h.name) (\(ip))"
        }
        var t = head + "\n" + String(repeating: "=", count: head.count) + "\n\n"

        t += "STATISTICS\n"
        t += row("Sent / Recv", "\(h.xmit) / \(h.returned)")
        t += row("Loss", f1(h.loss) + " %")
        if h.returned > 0 {
            t += row("Best/Avg/Worst", "\(f1(h.best)) / \(f1(h.avg)) / \(f1(h.worst)) ms")
            t += row("Last", f1(h.last) + " ms")
            t += row("StDev", f1(h.stdev) + " ms")
            t += row("Jitter", f1(h.jitter) + " ms")
        }
        if h.address == 0 {
            t += "\n  This router did not answer. Many routers drop or rate-limit the\n"
            t += "  ICMP replies traceroute relies on; that alone is not a fault.\n"
            return t
        }
        if h.loss > 0 && h.returned > 0 {
            t += "\n  Note: loss that shows on this hop but not on the hops after it is\n"
            t += "  usually ICMP rate-limiting on the router, not real packet loss.\n"
        }

        t += "\nNETWORK  (Team Cymru IP-to-ASN)\n"
        switch asn.state {
        case .done:
            var asnLine = "AS\(asn.asn)"
            if asn.asnAll.contains(" ") { asnLine += "   (multi-origin: \(asn.asnAll))" }
            t += row("ASN", asnLine)
            t += row("AS name", asn.name.isEmpty ? "?" : asn.name)
            t += row("Prefix", asn.prefix)
            t += row("Country", asn.cc)
            t += row("Registry", asn.registry)
            t += row("Allocated", asn.allocated)
        case .special:
            t += row("Address", "\(asn.name) (no public owner)")
        default:
            t += whois == nil ? "  Looking up...\n" : "  ASN lookup failed (DNS to asn.cymru.com unreachable?)\n"
        }

        guard let w = whois else {
            t += "\nWHOIS\n  Querying the registry...\n"
            return t
        }
        if asn.state == .special { return t }

        if !w.isError {
            let summary = Whois.summary(w.text)
            if !summary.isEmpty {
                t += "\nWHOIS SUMMARY  (\(w.server))\n"
                for f in summary { t += row(f.label, f.value) }
            }
        }
        t += "\nWHOIS  (\(w.server.isEmpty ? "n/a" : w.server))\n"
        t += String(repeating: "-", count: 72) + "\n"
        t += w.text
        return t
    }
}
