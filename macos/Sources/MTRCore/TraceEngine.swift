import Foundation
import CMTR

public enum EngineError: Error, CustomStringConvertible {
    case socket(String)

    public var description: String {
        switch self {
        case .socket(let msg): return "Could not open an ICMP socket: \(msg)"
        }
    }
}

/// ICMP trace engine.
///
/// One unprivileged ICMP socket carries every probe. A sender thread sends
/// rounds of echo requests with increasing TTLs (or a single full-TTL ping);
/// a receiver thread matches replies and "time exceeded" errors to probes by
/// identifier and sequence number. Reverse DNS and ASN lookups run on
/// background queues. All state is guarded by `lock`; the UI polls
/// `snapshot()`.
public final class TraceEngine: @unchecked Sendable {
    public struct Config: Sendable {
        public var mode: TraceMode = .mtr
        public var interval: Double = 1.0
        public var payload: Int = 64
        public var resolveNames = true
        public var lookupASN = true
        /// MTR/ping: stop after this many rounds (0 = until stopped).
        public var rounds = 0
        public init() {}
    }

    public struct Snapshot: Sendable {
        public var hops: [HopStats]
        public var running: Bool
        public var completed: Bool      // ended on its own rather than by stop()
        public var mode: TraceMode
        public var error: String?
    }

    private struct Probe {
        let hop: Int
        let sent: UInt64
    }

    private let lock = NSLock()
    private var hops = [HopStats](repeating: HopStats(), count: Limits.maxHops)
    private var destHop: Int?
    private var target: UInt32 = 0
    private var config = Config()
    private var outstanding: [UInt16: Probe] = [:]
    private var nextSeq: UInt16 = 1
    private let ident = UInt16.random(in: 1...UInt16.max)
    private var generation = 0
    private var running = false
    private var completed = false
    private var stopRequested = false
    private var senderDone = false
    private var errorText: String?
    private var lookups = 0

    private static let asnQueue = DispatchQueue(label: "winmtrplus.asn")

    public init() {}

    @discardableResult
    private func locked<T>(_ body: () throws -> T) rethrows -> T {
        lock.lock()
        defer { lock.unlock() }
        return try body()
    }

    private static func now() -> UInt64 { DispatchTime.now().uptimeNanoseconds }

    // MARK: - Public API

    public var isRunning: Bool { locked { running } }

    /// Reverse-DNS and ASN lookups still in flight.
    public var lookupsInFlight: Int { locked { lookups } }

    /// Starts a trace to `target` (host byte order). Returns at once.
    public func start(target: UInt32, config: Config) throws {
        try locked {
            guard !running else { return }
            let fd = cmtr_icmp_open()
            guard fd >= 0 else { throw EngineError.socket(String(cString: strerror(errno))) }

            generation += 1
            hops = [HopStats](repeating: HopStats(), count: Limits.maxHops)
            destHop = nil
            outstanding = [:]
            self.target = target
            var cfg = config
            cfg.interval = min(max(cfg.interval, Limits.minInterval), Limits.maxInterval)
            cfg.payload = min(max(cfg.payload, Limits.minPayload), Limits.maxPayload)
            self.config = cfg
            running = true
            completed = false
            stopRequested = false
            senderDone = false
            errorText = nil

            let gen = generation
            Thread.detachNewThread { [self] in self.receiveLoop(fd: fd, gen: gen) }
            Thread.detachNewThread { [self] in self.sendLoop(fd: fd) }
        }
    }

    /// Asks the trace to stop; `isRunning` turns false shortly after.
    public func stop() {
        locked { stopRequested = true }
    }

    public func snapshot() -> Snapshot {
        locked {
            Snapshot(hops: Array(hops.prefix(visibleCount())), running: running,
                     completed: completed, mode: config.mode, error: errorText)
        }
    }

    // MARK: - Sending

    private var stopped: Bool { locked { stopRequested } }

    private func send(fd: Int32, hop: Int, ttl: Int32, payload: Int) {
        let seq: UInt16 = locked {
            let s = nextSeq
            nextSeq = nextSeq == UInt16.max ? 1 : nextSeq + 1
            hops[hop].xmit += 1
            hops[hop].pending += 1
            outstanding[s] = Probe(hop: hop, sent: Self.now())
            return s
        }
        if cmtr_icmp_send(fd, target.bigEndian, ttl, ident, seq, Int32(payload)) != 0 {
            let msg = String(cString: strerror(errno))
            locked {
                if outstanding.removeValue(forKey: seq) != nil {
                    hops[hop].pending -= 1
                    hops[hop].recordLoss()
                    hops[hop].status = "Send failed: \(msg)"
                }
            }
        }
    }

    private func sendRound(fd: Int32, payload: Int) {
        let maxTTL = locked { destHop.map { $0 + 1 } ?? Limits.maxHops }
        for ttl in 1...maxTTL {
            send(fd: fd, hop: ttl - 1, ttl: Int32(ttl), payload: payload)
        }
    }

    /// Times out probes that have waited longer than Limits.replyTimeout.
    private func expire() {
        let now = Self.now()
        let limit = UInt64(Limits.replyTimeout * 1e9)
        locked {
            for (seq, p) in outstanding where now &- p.sent > limit {
                outstanding.removeValue(forKey: seq)
                hops[p.hop].pending -= 1
                hops[p.hop].recordLoss()
            }
        }
    }

    /// Sleeps in short slices, expiring probes, until `seconds` pass or stop().
    private func pause(_ seconds: Double) {
        let end = Self.now() + UInt64(max(0, seconds) * 1e9)
        while !stopped {
            expire()
            let n = Self.now()
            if n >= end { break }
            Thread.sleep(forTimeInterval: min(0.05, Double(end - n) / 1e9))
        }
    }

    /// Waits for every probe in flight to be answered or to time out.
    private func drain() {
        while !stopped && locked({ !outstanding.isEmpty }) {
            expire()
            Thread.sleep(forTimeInterval: 0.05)
        }
    }

    private func finishedOnItsOwn() {
        locked { if !stopRequested { completed = true } }
    }

    private func sendLoop(fd: Int32) {
        let cfg = locked { config }

        switch cfg.mode {
        case .traceroute:
            for _ in 0..<Limits.traceProbes {
                if stopped { break }
                sendRound(fd: fd, payload: cfg.payload)
                pause(0.25)
            }
            drain()
            finishedOnItsOwn()

        case .mtr, .ping:
            var rounds = 0
            while !stopped {
                let start = Self.now()
                if cfg.mode == .ping {
                    send(fd: fd, hop: 0, ttl: Limits.pingTTL, payload: cfg.payload)
                } else {
                    sendRound(fd: fd, payload: cfg.payload)
                }
                rounds += 1
                if cfg.rounds > 0 && rounds >= cfg.rounds {
                    drain()
                    finishedOnItsOwn()
                    break
                }
                let elapsed = Double(Self.now() - start) / 1e9
                pause(cfg.interval - elapsed)
            }
        }

        // Stopped by the user: probes still in flight were never answered or
        // timed out, so they don't count as sent.
        locked {
            for (_, p) in outstanding {
                hops[p.hop].xmit -= 1
                hops[p.hop].pending -= 1
            }
            outstanding.removeAll()
            senderDone = true
        }
    }

    // MARK: - Receiving

    private func receiveLoop(fd: Int32, gen: Int) {
        var reply = cmtr_reply()
        while !locked({ senderDone }) {
            let r = cmtr_icmp_recv(fd, 100, &reply)
            if r == 1 {
                handle(reply, at: Self.now(), gen: gen)
            } else if r < 0 {
                let msg = String(cString: strerror(errno))
                locked { errorText = "Receive error: \(msg)" }
                Thread.sleep(forTimeInterval: 0.1)
            }
        }
        cmtr_close(fd)
        locked { running = false }
    }

    private static func unreachableText(_ code: Int32) -> String {
        switch code {
        case 0: return "Destination network unreachable"
        case 1: return "Destination host unreachable"
        case 2: return "Destination protocol unreachable"
        case 3: return "Destination port unreachable"
        case 4: return "Fragmentation needed"
        case 9, 10, 13: return "Communication administratively prohibited"
        default: return "Destination unreachable (code \(code))"
        }
    }

    private func handle(_ r: cmtr_reply, at now: UInt64, gen: Int) {
        guard r.ident == ident else { return }      // another process's ping
        var newAddress: (hop: Int, addr: UInt32, cfg: Config)?

        locked {
            guard let p = outstanding.removeValue(forKey: r.seq) else { return }
            hops[p.hop].pending -= 1
            let from = UInt32(bigEndian: r.from)

            switch r.type {
            case 0, 11:     // echo reply / TTL exceeded in transit
                hops[p.hop].recordReply(Double(now &- p.sent) / 1e6)
                if hops[p.hop].address == 0 {
                    hops[p.hop].address = from
                    if config.lookupASN { hops[p.hop].asn.state = .pending }
                    newAddress = (p.hop, from, config)
                }
                if r.type == 0 && from == target && config.mode != .ping {
                    destHop = min(destHop ?? p.hop, p.hop)
                }
            default:
                hops[p.hop].recordLoss()
                hops[p.hop].status = Self.unreachableText(r.code)
            }
        }

        if let n = newAddress {
            startLookups(hop: n.hop, addr: n.addr, gen: gen, cfg: n.cfg)
        }
    }

    // MARK: - Lookups

    private func startLookups(hop: Int, addr: UInt32, gen: Int, cfg: Config) {
        if cfg.resolveNames {
            locked { lookups += 1 }
            DispatchQueue.global(qos: .utility).async { [self] in
                let name = IPv4.reverse(addr) ?? IPv4.string(addr)
                locked {
                    if generation == gen && hops[hop].address == addr { hops[hop].name = name }
                    lookups -= 1
                }
            }
        }
        if cfg.lookupASN {
            locked { lookups += 1 }
            Self.asnQueue.async { [self] in
                let info = Asn.lookup(addr)
                locked {
                    if generation == gen && hops[hop].address == addr { hops[hop].asn = info }
                    lookups -= 1
                }
            }
        }
    }

    // MARK: - Rows to show

    private func visibleCount() -> Int {
        if config.mode == .ping { return hops[0].xmit > 0 ? 1 : 0 }
        if let d = destHop { return d + 1 }
        var last = -1
        for i in 0..<Limits.maxHops where hops[i].address != 0 || !hops[i].status.isEmpty {
            last = i
        }
        return last + 1
    }
}
