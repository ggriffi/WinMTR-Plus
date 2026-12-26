import XCTest
@testable import MTRCore

final class StatsTests: XCTestCase {
    func testReplyAndLossStatistics() {
        var h = HopStats()
        h.xmit = 4
        h.recordReply(10)
        h.recordReply(20)
        h.recordReply(30)
        h.recordLoss()
        XCTAssertEqual(h.returned, 3)
        XCTAssertEqual(h.best, 10)
        XCTAssertEqual(h.worst, 30)
        XCTAssertEqual(h.last, 30)
        XCTAssertEqual(h.avg, 20, accuracy: 1e-9)
        XCTAssertEqual(h.stdev, (200.0 / 3.0).squareRoot(), accuracy: 1e-9)
        XCTAssertEqual(h.jitter, 10, accuracy: 1e-9)
        XCTAssertEqual(h.loss, 25, accuracy: 1e-9)
        XCTAssertEqual(h.history, [10, 20, 30, -1])
    }

    func testProbesInFlightAreNotLoss() {
        var h = HopStats()
        h.xmit = 2
        h.pending = 1
        h.recordReply(5)
        XCTAssertEqual(h.loss, 0)
    }

    func testHistoryIsCapped() {
        var h = HopStats()
        for i in 0..<(Limits.historySize + 30) { h.recordReply(Double(i)) }
        XCTAssertEqual(h.history.count, Limits.historySize)
        XCTAssertEqual(h.history.last, Double(Limits.historySize + 29))
    }
}

final class AddressTests: XCTestCase {
    func testParseAndFormat() {
        XCTAssertEqual(IPv4.parse("1.2.3.4"), 0x0102_0304)
        XCTAssertNil(IPv4.parse("1.2.3"))
        XCTAssertNil(IPv4.parse("1.2.3.256"))
        XCTAssertEqual(IPv4.string(0xC0A8_01FE), "192.168.1.254")
    }

    func testSpecialRanges() {
        XCTAssertEqual(Asn.specialRange(IPv4.parse("10.17.30.1")!), "Private (RFC 1918)")
        XCTAssertEqual(Asn.specialRange(IPv4.parse("172.20.0.1")!), "Private (RFC 1918)")
        XCTAssertNil(Asn.specialRange(IPv4.parse("172.32.0.1")!))
        XCTAssertEqual(Asn.specialRange(IPv4.parse("100.64.0.1")!), "Carrier-grade NAT (RFC 6598)")
        XCTAssertNil(Asn.specialRange(IPv4.parse("100.128.0.1")!))
        XCTAssertEqual(Asn.specialRange(IPv4.parse("127.0.0.1")!), "Loopback")
        XCTAssertNil(Asn.specialRange(IPv4.parse("1.1.1.1")!))
    }
}

final class AsnParseTests: XCTestCase {
    func testOrigin() {
        var info = AsnInfo()
        XCTAssertTrue(Asn.parseOrigin("13335 | 1.1.1.0/24 | AU | apnic | 2011-08-11", into: &info))
        XCTAssertEqual(info.asn, "13335")
        XCTAssertEqual(info.prefix, "1.1.1.0/24")
        XCTAssertEqual(info.cc, "AU")
        XCTAssertEqual(info.registry, "apnic")
        XCTAssertEqual(info.allocated, "2011-08-11")
    }

    func testMultiOrigin() {
        var info = AsnInfo()
        XCTAssertTrue(Asn.parseOrigin("15169 36040 | 8.8.8.0/24 | US | arin | 2023-12-28", into: &info))
        XCTAssertEqual(info.asn, "15169")
        XCTAssertEqual(info.asnAll, "15169 36040")
    }

    func testAsName() {
        XCTAssertEqual(Asn.parseAsName("13335 | US | arin | 2010-07-14 | CLOUDFLARENET, US"), "CLOUDFLARENET")
        XCTAssertEqual(Asn.parseAsName("7018 | US | arin | 2000-03-30 | ATT-INTERNET4 - AT&T Enterprises, LLC, US"),
                       "ATT-INTERNET4 - AT&T Enterprises, LLC")
        XCTAssertEqual(Asn.parseAsName("garbage"), "")
    }

    func testColumns() {
        var a = AsnInfo()
        a.state = .done
        a.asn = "13335"
        a.name = "CLOUDFLARENET"
        a.cc = "US"
        XCTAssertEqual(a.column, "AS13335")
        XCTAssertEqual(a.network, "CLOUDFLARENET [US]")
        a.state = .pending
        XCTAssertEqual(a.column, "...")
    }
}

final class WhoisTests: XCTestCase {
    let arin = """
    NetRange:       8.8.8.0 - 8.8.8.255
    CIDR:           8.8.8.0/24
    NetName:        GOGL
    Updated:        2023-12-28
    OrgName:        Google LLC
    Country:        US
    OrgAbuseEmail:  network-abuse@google.com
    ReferralServer: rwhois://rwhois.example.net:4321
    """

    let ripe = """
    % Abuse contact for '193.0.0.0 - 193.0.7.255' is 'abuse@ripe.net'

    inetnum:        193.0.0.0 - 193.0.7.255
    netname:        RIPE-NCC
    descr:          RIPE Network Coordination Centre
    country:        NL
    last-modified:  2017-12-04T15:04:47Z
    """

    func testArinSummary() {
        let s = Whois.summary(arin)
        XCTAssertEqual(s.first, WhoisField(label: "Net name", value: "GOGL"))
        XCTAssertTrue(s.contains(WhoisField(label: "Organization", value: "Google LLC")))
        XCTAssertTrue(s.contains(WhoisField(label: "Abuse contact", value: "network-abuse@google.com")))
        XCTAssertTrue(s.contains(WhoisField(label: "CIDR", value: "8.8.8.0/24")))
    }

    func testRipeAbuseComment() {
        let s = Whois.summary(ripe)
        XCTAssertTrue(s.contains(WhoisField(label: "Abuse contact", value: "abuse@ripe.net")))
        XCTAssertTrue(s.contains(WhoisField(label: "Organization", value: "RIPE Network Coordination Centre")))
        XCTAssertTrue(s.contains(WhoisField(label: "Country", value: "NL")))
    }

    func testReferrals() {
        XCTAssertEqual(Whois.referralHost("whois://whois.ripe.net:43"), "whois.ripe.net")
        XCTAssertEqual(Whois.referralHost("whois.lacnic.net"), "whois.lacnic.net")
        XCTAssertNil(Whois.referralHost(Whois.field(arin, "ReferralServer")))
        XCTAssertNil(Whois.referralHost(""))
    }
}

final class ReportTests: XCTestCase {
    func sampleHops() -> [HopStats] {
        var a = HopStats()
        a.address = IPv4.parse("192.168.1.254")!
        a.xmit = 1
        a.recordReply(2)
        a.asn.state = .special
        a.asn.name = "Private (RFC 1918)"
        var b = HopStats()
        b.address = IPv4.parse("12.0.0.1")!
        b.xmit = 1
        b.recordReply(8)
        b.asn.state = .done
        b.asn.asn = "7018"
        b.asn.name = "ATT-INTERNET4"
        var c = b
        c.asn.asn = "13335"
        c.asn.name = "CLOUDFLARENET"
        c.name = "one.one.one.one"
        return [a, b, b, c]
    }

    func testAsPath() {
        XCTAssertEqual(Report.asPath(sampleHops()), "AS7018 > AS13335")
    }

    func testTextReport() {
        let t = Report.build(.text, hops: sampleHops(), target: "1.1.1.1", mode: .traceroute, started: Date())
        XCTAssertTrue(t.contains("Mode:    Traceroute"))
        XCTAssertTrue(t.contains("AS path: AS7018 > AS13335"))
        XCTAssertTrue(t.contains("one.one.one.one"))
        XCTAssertTrue(t.contains("Private (RFC 1918)"))
    }

    func testCsvAndHtml() {
        let c = Report.build(.csv, hops: sampleHops(), target: "x", mode: .mtr, started: Date())
        XCTAssertEqual(c.split(separator: "\n").count, 5)
        XCTAssertTrue(c.contains(",AS13335,\"CLOUDFLARENET\","))
        let h = Report.build(.html, hops: [], target: "<b>", mode: .ping, started: Date())
        XCTAssertTrue(h.contains("&lt;b&gt;"))
    }

    func testHopDetails() {
        let hops = sampleHops()
        let pending = HopDetails.render(index: 3, count: 4, hop: hops[3], asn: hops[3].asn, whois: nil)
        XCTAssertTrue(pending.contains("Hop 4 of 4: one.one.one.one (12.0.0.1)"))
        XCTAssertTrue(pending.contains("Querying the registry"))
        let done = HopDetails.render(index: 3, count: 4, hop: hops[3], asn: hops[3].asn,
                                     whois: WhoisResult(server: "whois.arin.net", text: "NetName: TEST\n"))
        XCTAssertTrue(done.contains("WHOIS SUMMARY  (whois.arin.net)"))
        XCTAssertTrue(done.contains("Net name         TEST"))
    }
}

final class LaunchOptionsTests: XCTestCase {
    func testReportOptions() {
        let o = LaunchOptions.parse(["--report", "--mode", "trace", "-c", "5", "--no-asn", "1.1.1.1"])
        XCTAssertTrue(o.report)
        XCTAssertEqual(o.mode, .traceroute)
        XCTAssertEqual(o.count, 5)
        XCTAssertTrue(o.noASN)
        XCTAssertEqual(o.host, "1.1.1.1")
        XCTAssertTrue(o.errors.isEmpty)
    }

    func testSystemArgumentsAreNotTheHost() {
        let o = LaunchOptions.parse(["-NSDocumentRevisionsDebugMode", "YES"])
        XCTAssertNil(o.host)
        XCTAssertEqual(o.unknown, ["-NSDocumentRevisionsDebugMode"])
    }

    func testBadValues() {
        XCTAssertFalse(LaunchOptions.parse(["--mode", "warp"]).errors.isEmpty)
        XCTAssertFalse(LaunchOptions.parse(["--interval", "0"]).errors.isEmpty)
    }
}

/// Sends real ICMP. Loopback always answers, so these run everywhere.
final class EngineTests: XCTestCase {
    func run(_ mode: TraceMode, rounds: Int = 3, to target: UInt32 = 0x7F00_0001) throws -> TraceEngine.Snapshot {
        let engine = TraceEngine()
        var cfg = TraceEngine.Config()
        cfg.mode = mode
        cfg.interval = 0.2
        cfg.rounds = rounds
        cfg.lookupASN = false
        cfg.resolveNames = false
        try engine.start(target: target, config: cfg)
        let deadline = Date().addingTimeInterval(20)
        while engine.isRunning && Date() < deadline { Thread.sleep(forTimeInterval: 0.05) }
        XCTAssertFalse(engine.isRunning, "trace did not finish")
        return engine.snapshot()
    }

    func testPingLoopback() throws {
        let s = try run(.ping)
        XCTAssertNil(s.error)
        XCTAssertTrue(s.completed)
        XCTAssertEqual(s.hops.count, 1)
        XCTAssertEqual(s.hops[0].address, 0x7F00_0001)
        XCTAssertEqual(s.hops[0].xmit, 3)
        XCTAssertGreaterThanOrEqual(s.hops[0].returned, 2)
    }

    func testTracerouteLoopbackIsOneHop() throws {
        let s = try run(.traceroute)
        XCTAssertTrue(s.completed)
        XCTAssertEqual(s.hops.count, 1)
        XCTAssertEqual(s.hops[0].address, 0x7F00_0001)
        XCTAssertGreaterThan(s.hops[0].returned, 0)
    }

    func testMtrLoopback() throws {
        let s = try run(.mtr)
        XCTAssertTrue(s.completed)
        XCTAssertEqual(s.hops.count, 1)
        XCTAssertEqual(s.hops[0].returned, 3)
    }

    /// Internet trace, only when MTR_LIVE=1 (GitHub's runners may block ICMP).
    func testLiveTraceroute() throws {
        try XCTSkipUnless(ProcessInfo.processInfo.environment["MTR_LIVE"] == "1", "set MTR_LIVE=1 to run")
        let s = try run(.traceroute, to: IPv4.parse("1.1.1.1")!)
        print(Report.build(.text, hops: s.hops, target: "1.1.1.1", mode: .traceroute, started: Date()))
        XCTAssertGreaterThan(s.hops.count, 1)
    }
}
