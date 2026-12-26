import SwiftUI
import AppKit
import UniformTypeIdentifiers
import MTRCore

/// A hop snapshot for the details sheet.
struct HopRef: Identifiable {
    let id: Int          // hop index
    let count: Int
    let hop: HopStats
}

struct AppSettings: Equatable {
    var interval = 1.0
    var payload = 64
    var resolveNames = true
    var lookupASN = true
    var maxRecent = 128

    static func load() -> AppSettings {
        let d = UserDefaults.standard
        var s = AppSettings()
        if d.object(forKey: "interval") != nil { s.interval = d.double(forKey: "interval") }
        if d.object(forKey: "payload") != nil { s.payload = d.integer(forKey: "payload") }
        if d.object(forKey: "resolveNames") != nil { s.resolveNames = d.bool(forKey: "resolveNames") }
        if d.object(forKey: "lookupASN") != nil { s.lookupASN = d.bool(forKey: "lookupASN") }
        if d.object(forKey: "maxRecent") != nil { s.maxRecent = d.integer(forKey: "maxRecent") }
        s.interval = min(max(s.interval, Limits.minInterval), Limits.maxInterval)
        s.payload = min(max(s.payload, Limits.minPayload), Limits.maxPayload)
        s.maxRecent = min(max(s.maxRecent, 1), 1000)
        return s
    }

    func save() {
        let d = UserDefaults.standard
        d.set(interval, forKey: "interval")
        d.set(payload, forKey: "payload")
        d.set(resolveNames, forKey: "resolveNames")
        d.set(lookupASN, forKey: "lookupASN")
        d.set(maxRecent, forKey: "maxRecent")
    }
}

enum Clipboard {
    static func copy(_ text: String, html: Bool = false) {
        let pb = NSPasteboard.general
        pb.clearContents()
        if html { pb.setString(text, forType: .html) }
        pb.setString(text, forType: .string)
    }
}

@MainActor
final class TraceModel: ObservableObject {
    @Published var host = ""
    @Published var mode: TraceMode = .mtr {
        didSet { UserDefaults.standard.set(mode.rawValue, forKey: "mode") }
    }
    @Published private(set) var hops: [HopStats] = []
    @Published private(set) var running = false
    @Published private(set) var starting = false
    @Published var selection: Int?
    @Published var status = "\(AppInfo.name) \(AppInfo.version) - Ready"
    @Published var detail: HopRef?
    @Published var showOptions = false
    @Published private(set) var recent: [String] = []
    @Published private(set) var settings = AppSettings.load()

    private let engine = TraceEngine()
    private var timer: Timer?
    private var finalStatusPending = false
    private(set) var target = ""
    private(set) var targetAddress: UInt32 = 0
    private(set) var started = Date()
    private(set) var traceMode: TraceMode = .mtr
    private var autostart = false

    init() {
        if let m = TraceMode(rawValue: UserDefaults.standard.integer(forKey: "mode")) { mode = m }
        recent = UserDefaults.standard.stringArray(forKey: "recentHosts") ?? []

        // `open WinMTR+.app --args --mode ping 1.1.1.1` pre-fills and starts.
        let o = LaunchOptions.parse(Array(CommandLine.arguments.dropFirst()))
        if let m = o.mode { mode = m }
        if let i = o.interval { settings.interval = i }
        if let p = o.payload { settings.payload = p }
        if o.numeric { settings.resolveNames = false }
        if o.noASN { settings.lookupASN = false }
        if let h = o.host {
            host = h
            autostart = true
        }
        NotificationCenter.default.addObserver(forName: .openHopDetails, object: nil, queue: .main) { [weak self] _ in
            Task { @MainActor in self?.openSelectedDetails() }
        }
    }

    func appeared() {
        if autostart {
            autostart = false
            startStop()
        }
    }

    /// Hop shown in the timeline graph: the selection, else the destination.
    var graphHop: Int? {
        if let s = selection, s < hops.count { return s }
        return hops.isEmpty ? nil : hops.count - 1
    }

    // MARK: - Tracing

    func startStop() {
        if running {
            engine.stop()
            status = "Stopping..."
            return
        }
        guard !starting else { return }
        let h = host.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !h.isEmpty else {
            status = "Enter a host name or IPv4 address."
            return
        }
        host = h
        starting = true
        status = "Resolving \(h)..."
        let m = mode, s = settings

        Task {
            let addr = await Task.detached { IPv4.resolve(h) }.value
            starting = false
            guard let addr else {
                status = "Unable to resolve \(h). Only IPv4 targets are supported."
                return
            }
            var cfg = TraceEngine.Config()
            cfg.mode = m
            cfg.interval = s.interval
            cfg.payload = s.payload
            cfg.resolveNames = s.resolveNames
            cfg.lookupASN = s.lookupASN
            do {
                try engine.start(target: addr, config: cfg)
            } catch {
                status = "\(error)"
                return
            }
            target = h
            targetAddress = addr
            started = Date()
            traceMode = m
            hops = []
            selection = nil
            running = true
            finalStatusPending = true
            addRecent(h)

            let ip = IPv4.string(addr)
            switch m {
            case .ping: status = "Pinging \(h) (\(ip))... double-click the row for details and WHOIS."
            case .traceroute: status = "Tracing route to \(h) (\(ip)), \(Limits.traceProbes) probes per hop..."
            case .mtr: status = "MTR to \(h) (\(ip))... double-click a hop for details and WHOIS."
            }

            timer?.invalidate()
            timer = Timer.scheduledTimer(withTimeInterval: 0.25, repeats: true) { [weak self] _ in
                Task { @MainActor in self?.refresh() }
            }
        }
    }

    private func refresh() {
        let snap = engine.snapshot()
        hops = snap.hops
        if snap.running { return }

        running = false
        // keep refreshing until names and ASNs have landed
        guard engine.lookupsInFlight == 0 else { return }
        timer?.invalidate()
        timer = nil

        guard finalStatusPending else { return }
        finalStatusPending = false
        if let e = snap.error {
            status = e
        } else if snap.completed && traceMode == .traceroute {
            let path = Report.asPath(hops)
            status = "Traceroute complete: \(hops.count) hops." + (path.isEmpty ? "" : "  AS path: \(path)")
        } else {
            status = "Stopped. \(AppInfo.name) \(AppInfo.version) - Ready"
        }
    }

    // MARK: - History

    private func addRecent(_ h: String) {
        recent.removeAll { $0.caseInsensitiveCompare(h) == .orderedSame }
        recent.insert(h, at: 0)
        if recent.count > settings.maxRecent { recent.removeLast(recent.count - settings.maxRecent) }
        UserDefaults.standard.set(recent, forKey: "recentHosts")
    }

    func clearRecent() {
        recent = []
        UserDefaults.standard.removeObject(forKey: "recentHosts")
    }

    func apply(_ s: AppSettings) {
        settings = s
        s.save()
        if recent.count > s.maxRecent {
            recent.removeLast(recent.count - s.maxRecent)
            UserDefaults.standard.set(recent, forKey: "recentHosts")
        }
    }

    // MARK: - Details, copy, export

    func openDetails(_ i: Int) {
        guard i >= 0 && i < hops.count else { return }
        detail = HopRef(id: i, count: hops.count, hop: hops[i])
    }

    func openSelectedDetails() {
        guard !hops.isEmpty else {
            status = "Run a trace first, then pick a hop."
            return
        }
        openDetails(selection ?? hops.count - 1)
    }

    func report(_ f: ReportFormat) -> String {
        Report.build(f, hops: engine.snapshot().hops, target: target, mode: traceMode, started: started)
    }

    func copy(_ f: ReportFormat) {
        Clipboard.copy(report(f), html: f == .html)
        status = "Copied to clipboard."
    }

    func export(_ f: ReportFormat) {
        let panel = NSSavePanel()
        switch f {
        case .text: panel.allowedContentTypes = [.plainText]
        case .csv: panel.allowedContentTypes = [.commaSeparatedText]
        case .html: panel.allowedContentTypes = [.html]
        }
        panel.nameFieldStringValue = Report.defaultFileName(target: target, started: started, format: f)
        guard panel.runModal() == .OK, let url = panel.url else { return }
        do {
            try report(f).write(to: url, atomically: true, encoding: .utf8)
            status = "Saved \(url.path)"
        } catch {
            status = "Could not save: \(error.localizedDescription)"
        }
    }
}
