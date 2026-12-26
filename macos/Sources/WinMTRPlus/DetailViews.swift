import SwiftUI
import AppKit
import MTRCore

/// Statistics, ASN breakdown and WHOIS for one hop.
struct HopDetailView: View {
    let ref: HopRef
    @State private var asn: AsnInfo
    @State private var whois: WhoisResult?
    @Environment(\.dismiss) private var dismiss

    init(ref: HopRef) {
        self.ref = ref
        _asn = State(initialValue: ref.hop.asn)
    }

    private var text: String {
        HopDetails.render(index: ref.id, count: ref.count, hop: ref.hop, asn: asn, whois: whois)
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            Text("Hop \(ref.id + 1) details").font(.title3.bold())
            ScrollView([.vertical, .horizontal]) {
                Text(text)
                    .font(.system(size: 12, design: .monospaced))
                    .textSelection(.enabled)
                    .fixedSize()
                    .padding(12)
                    .frame(maxWidth: .infinity, alignment: .topLeading)
            }
            .background(RoundedRectangle(cornerRadius: 8).fill(Color(nsColor: .textBackgroundColor)))
            HStack {
                Button("Copy") { Clipboard.copy(text) }
                Button("Open in bgp.he.net") { openBGP() }
                    .disabled(ref.hop.address == 0)
                Spacer()
                Button("Close") { dismiss() }
                    .keyboardShortcut(.defaultAction)
            }
        }
        .padding(16)
        .frame(minWidth: 680, idealWidth: 760, minHeight: 540, idealHeight: 640)
        .task { await load() }
    }

    private func load() async {
        let addr = ref.hop.address
        guard addr != 0 else { return }
        let known = asn
        let result = await Task.detached { () -> (AsnInfo, WhoisResult) in
            // the trace may not have looked it up (option off, or still pending)
            var a = known
            if a.state != .done && a.state != .special { a = Asn.lookup(addr) }
            if a.state == .special {
                return (a, WhoisResult(server: "", text: "No public WHOIS record: \(a.name) address space."))
            }
            return (a, Whois.lookup(addr, registry: a.registry))
        }.value
        asn = result.0
        whois = result.1
    }

    private func openBGP() {
        let path = asn.state == .done && !asn.asn.isEmpty ? "AS\(asn.asn)" : "ip/\(ref.hop.ip)"
        if let url = URL(string: "https://bgp.he.net/\(path)") {
            NSWorkspace.shared.open(url)
        }
    }
}

struct OptionsView: View {
    @EnvironmentObject var model: TraceModel
    @Environment(\.dismiss) private var dismiss

    @State private var interval = ""
    @State private var payload = ""
    @State private var maxRecent = ""
    @State private var names = true
    @State private var asn = true
    @State private var error: String?

    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            Text("Options").font(.title2.bold())
            Form {
                TextField("Interval (seconds):", text: $interval)
                TextField("Ping size (bytes):", text: $payload)
                TextField("Hosts kept in history:", text: $maxRecent)
                Toggle("Resolve host names", isOn: $names)
                Toggle("Look up AS numbers and network owners (Team Cymru DNS)", isOn: $asn)
            }
            if let error {
                Text(error).foregroundStyle(.red)
            }
            Text("\(AppInfo.name) \(AppInfo.version) for macOS by \(AppInfo.author)\n\(AppInfo.basedOn)")
                .font(.caption)
                .foregroundStyle(.secondary)
            HStack {
                Spacer()
                Button("Cancel") { dismiss() }
                    .keyboardShortcut(.cancelAction)
                Button("OK") { save() }
                    .keyboardShortcut(.defaultAction)
            }
        }
        .padding(20)
        .frame(width: 480)
        .onAppear {
            let s = model.settings
            interval = String(format: "%.1f", s.interval)
            payload = "\(s.payload)"
            maxRecent = "\(s.maxRecent)"
            names = s.resolveNames
            asn = s.lookupASN
        }
    }

    private func save() {
        guard let i = Double(interval.trimmingCharacters(in: .whitespaces)),
              i >= Limits.minInterval, i <= Limits.maxInterval else {
            error = "Interval must be between \(Limits.minInterval) and \(Int(Limits.maxInterval)) seconds."
            return
        }
        guard let p = Int(payload.trimmingCharacters(in: .whitespaces)),
              p >= Limits.minPayload, p <= Limits.maxPayload else {
            error = "Ping size must be between \(Limits.minPayload) and \(Limits.maxPayload) bytes."
            return
        }
        guard let r = Int(maxRecent.trimmingCharacters(in: .whitespaces)), r >= 1, r <= 1000 else {
            error = "History must be between 1 and 1000 hosts."
            return
        }
        var s = model.settings
        s.interval = i
        s.payload = p
        s.maxRecent = r
        s.resolveNames = names
        s.lookupASN = asn
        model.apply(s)
        dismiss()
    }
}
