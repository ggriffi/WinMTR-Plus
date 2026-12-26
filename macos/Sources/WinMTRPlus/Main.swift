import SwiftUI
import AppKit
import MTRCore

@main
enum Main {
    static func main() {
        let args = Array(CommandLine.arguments.dropFirst())
        let opts = LaunchOptions.parse(args)
        if opts.report || opts.help {
            exit(CLI.run(opts))
        }
        // AppKit treats a bare argument such as "1.1.1.1" as a file to open,
        // and then skips the main window. The host is ours, not a document.
        UserDefaults.standard.register(defaults: ["NSTreatUnknownArgumentsAsOpen": "NO"])
        WinMTRPlusApp.main()
    }
}

extension Notification.Name {
    static let openHopDetails = Notification.Name("WinMTRPlus.openHopDetails")
}

final class AppDelegate: NSObject, NSApplicationDelegate {
    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { true }

    /// For CI: WINMTR_SCREENSHOT_DIR=<dir> saves PNGs of the app's own windows
    /// (no Screen Recording permission needed), opens Hop Details, saves
    /// again, then quits.
    func applicationDidFinishLaunching(_ notification: Notification) {
        guard let dir = ProcessInfo.processInfo.environment["WINMTR_SCREENSHOT_DIR"] else { return }
        Self.log("hook armed, dir=\(dir)")
        DispatchQueue.main.asyncAfter(deadline: .now() + 15) {
            Self.capture(dir: dir, prefix: "main")
            NotificationCenter.default.post(name: .openHopDetails, object: nil)
        }
        DispatchQueue.main.asyncAfter(deadline: .now() + 30) {
            Self.capture(dir: dir, prefix: "details")
            NSApp.terminate(nil)
        }
    }

    static func log(_ s: String) {
        FileHandle.standardError.write(Data(("[screenshot] " + s + "\n").utf8))
    }

    static func capture(dir: String, prefix: String) {
        log("\(prefix): \(NSApp.windows.count) windows, active=\(NSApp.isActive), policy=\(NSApp.activationPolicy().rawValue)")
        for (i, w) in NSApp.windows.enumerated() {
            log("  #\(i) \(type(of: w)) title='\(w.title)' visible=\(w.isVisible) frame=\(w.frame) content=\(w.contentView.map { "\(type(of: $0))" } ?? "nil")")
        }
        for (i, w) in NSApp.windows.enumerated() where w.contentView != nil && w.frame.width > 200 {
            guard let view = w.contentView?.superview ?? w.contentView,
                  let rep = view.bitmapImageRepForCachingDisplay(in: view.bounds) else { continue }
            view.cacheDisplay(in: view.bounds, to: rep)
            if let data = rep.representation(using: .png, properties: [:]) {
                do {
                    try data.write(to: URL(fileURLWithPath: dir).appendingPathComponent("\(prefix)-\(i).png"))
                    log("  saved \(prefix)-\(i).png")
                } catch {
                    log("  write failed: \(error)")
                }
            }
        }
    }
}

struct WinMTRPlusApp: App {
    @NSApplicationDelegateAdaptor(AppDelegate.self) private var delegate
    @StateObject private var model = TraceModel()

    init() {
        // Dark like the Windows build, whatever the system setting.
        NSApplication.shared.appearance = NSAppearance(named: .darkAqua)
    }

    var body: some Scene {
        Window(AppInfo.name, id: "main") {
            ContentView()
                .environmentObject(model)
        }
        .defaultSize(width: 1120, height: 740)
        .commands {
            CommandGroup(after: .pasteboard) {
                Divider()
                Button("Copy Report as Text") { model.copy(.text) }
                    .keyboardShortcut("c", modifiers: [.command, .shift])
                Button("Copy Report as HTML") { model.copy(.html) }
            }
        }
    }
}

/// Headless mode: `WinMTRPlus --report [options] HOST` prints a report and exits.
enum CLI {
    static let usage = """
    \(AppInfo.name) \(AppInfo.version) for macOS

    Usage: WinMTRPlus --report [options] HOST
           WinMTRPlus [--mode MODE] [HOST]      (opens the app, starts HOST)

    Options:
      -M, --mode mtr|ping|trace   run mode (default mtr)
      -c, --count N               MTR/ping rounds before the report (default 10)
      -i, --interval SECONDS      time between rounds (default 1.0)
      -s, --size BYTES            ping payload size (default 64)
      -n, --numeric               do not resolve host names
          --no-asn                do not look up AS numbers
          --csv | --html          report format (default text)
      -h, --help                  show this help

    Exit status: 0 when the destination answered, 3 when it did not,
    1 on a lookup or socket error, 2 on bad options.
    """

    static func warn(_ s: String) {
        FileHandle.standardError.write(Data((s + "\n").utf8))
    }

    static func run(_ o: LaunchOptions) -> Int32 {
        if o.help {
            print(usage)
            return 0
        }
        if !o.errors.isEmpty || !o.unknown.isEmpty {
            o.errors.forEach(warn)
            o.unknown.forEach { warn("Unknown option \($0)") }
            warn(usage)
            return 2
        }
        guard let host = o.host else {
            warn(usage)
            return 2
        }
        guard let addr = IPv4.resolve(host) else {
            warn("Unable to resolve \(host) (only IPv4 targets are supported).")
            return 1
        }

        var cfg = TraceEngine.Config()
        cfg.mode = o.mode ?? .mtr
        cfg.interval = o.interval ?? 1.0
        cfg.payload = o.payload ?? 64
        cfg.resolveNames = !o.numeric
        cfg.lookupASN = !o.noASN
        cfg.rounds = cfg.mode == .traceroute ? 0 : (o.count ?? 10)

        let engine = TraceEngine()
        do {
            try engine.start(target: addr, config: cfg)
        } catch {
            warn("\(error)")
            return 1
        }
        let started = Date()
        while engine.isRunning { Thread.sleep(forTimeInterval: 0.1) }

        // let the name and ASN lookups land
        let deadline = Date().addingTimeInterval(5)
        while engine.lookupsInFlight > 0 && Date() < deadline { Thread.sleep(forTimeInterval: 0.1) }

        let snap = engine.snapshot()
        print(Report.build(o.format, hops: snap.hops, target: host, mode: cfg.mode, started: started), terminator: "")
        if let e = snap.error { warn(e) }
        guard let last = snap.hops.last, last.returned > 0, last.address == addr else { return 3 }
        return 0
    }
}
