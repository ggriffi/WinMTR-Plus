import SwiftUI
import MTRCore

struct ContentView: View {
    @EnvironmentObject var model: TraceModel

    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            targetBar
            actionBar
            HopTableView()
                .frame(minHeight: 170)
            HStack(spacing: 10) {
                TimelineChart(hop: model.graphHop.map { model.hops[$0] },
                              index: model.graphHop,
                              isDestination: model.graphHop.map { model.hops[$0].address == model.targetAddress } ?? false)
                RouteChart(hops: model.hops, selected: model.selection) { i in
                    model.selection = i
                }
                .frame(maxWidth: 440)
            }
            .frame(height: 240)
            Text(model.status)
                .font(.callout)
                .foregroundStyle(.secondary)
                .lineLimit(1)
                .truncationMode(.middle)
        }
        .padding(12)
        .frame(minWidth: 940, minHeight: 600)
        .sheet(item: $model.detail) { ref in
            HopDetailView(ref: ref)
        }
        .sheet(isPresented: $model.showOptions) {
            OptionsView()
                .environmentObject(model)
        }
        .onAppear { model.appeared() }
    }

    private var busy: Bool { model.running || model.starting }

    private var targetBar: some View {
        HStack(spacing: 8) {
            Text("Host:")
            TextField("host name or IPv4 address", text: $model.host)
                .textFieldStyle(.roundedBorder)
                .frame(width: 260)
                .onSubmit { model.startStop() }
                .disabled(busy)
            Menu {
                ForEach(model.recent, id: \.self) { h in
                    Button(h) { model.host = h }
                }
                Divider()
                Button("Clear History") { model.clearRecent() }
            } label: {
                Image(systemName: "clock.arrow.circlepath")
            }
            .menuStyle(.borderlessButton)
            .frame(width: 34)
            .help("Recent hosts")
            .disabled(busy || model.recent.isEmpty)

            Text("Mode:")
                .padding(.leading, 8)
            Picker("Mode", selection: $model.mode) {
                ForEach(TraceMode.allCases) { m in
                    Text(m.title).tag(m)
                }
            }
            .pickerStyle(.segmented)
            .labelsHidden()
            .frame(width: 250)
            .disabled(busy)

            Button(model.running ? "Stop" : "Start") { model.startStop() }
                .buttonStyle(.borderedProminent)
                .keyboardShortcut(.defaultAction)
                .frame(minWidth: 70)
                .disabled(model.starting)

            Spacer()

            Button("Options") { model.showOptions = true }
                .disabled(busy)
        }
    }

    private var actionBar: some View {
        HStack(spacing: 8) {
            Button("Copy Text") { model.copy(.text) }
            Button("Copy HTML") { model.copy(.html) }
            Button("Hop Details / WHOIS") { model.openSelectedDetails() }
                .keyboardShortcut("i", modifiers: .command)
            Spacer()
            Menu("Export") {
                Button("Text (.txt)") { model.export(.text) }
                Button("CSV (.csv)") { model.export(.csv) }
                Button("HTML (.html)") { model.export(.html) }
            }
            .frame(width: 100)
        }
    }
}

struct HopRow: Identifiable {
    let id: Int
    let hop: HopStats
}

func hopColor(_ h: HopStats) -> Color {
    if h.xmit > 0 && h.address == 0 { return Color(nsColor: .secondaryLabelColor) }
    if h.loss >= 20 { return .red }
    if h.loss > 0 { return .orange }
    return Color(nsColor: .labelColor)
}

struct HopTableView: View {
    @EnvironmentObject var model: TraceModel

    private func cell(_ r: HopRow, _ text: String, right: Bool = false) -> some View {
        Text(text)
            .monospacedDigit()
            .foregroundStyle(hopColor(r.hop))
            .lineLimit(1)
            .frame(maxWidth: .infinity, alignment: right ? .trailing : .leading)
    }

    private func num(_ d: Double) -> String { String(format: "%.1f", d) }

    var body: some View {
        let rows = model.hops.enumerated().map { HopRow(id: $0.offset, hop: $0.element) }
        Table(rows, selection: $model.selection) {
            Group {
                TableColumn("Hostname") { r in cell(r, r.hop.displayName) }
                    .width(min: 110, ideal: 170)
                TableColumn("Nr") { r in cell(r, "\(r.id + 1)", right: true) }
                    .width(28)
                TableColumn("ASN") { r in cell(r, r.hop.asn.column) }
                    .width(66)
                TableColumn("Network") { r in cell(r, r.hop.asn.network) }
                    .width(min: 100, ideal: 150)
                TableColumn("Loss %") { r in cell(r, num(r.hop.loss), right: true) }
                    .width(50)
                TableColumn("Sent") { r in cell(r, "\(r.hop.xmit)", right: true) }
                    .width(40)
                TableColumn("Recv") { r in cell(r, "\(r.hop.returned)", right: true) }
                    .width(40)
            }
            Group {
                TableColumn("Best") { r in cell(r, num(r.hop.best), right: true) }
                    .width(46)
                TableColumn("Avrg") { r in cell(r, num(r.hop.avg), right: true) }
                    .width(46)
                TableColumn("Worst") { r in cell(r, num(r.hop.worst), right: true) }
                    .width(46)
                TableColumn("Last") { r in cell(r, num(r.hop.last), right: true) }
                    .width(46)
                TableColumn("StDev") { r in cell(r, num(r.hop.stdev), right: true) }
                    .width(46)
                TableColumn("Jitter") { r in cell(r, num(r.hop.jitter), right: true) }
                    .width(46)
            }
        }
        .contextMenu(forSelectionType: Int.self) { ids in
            if let i = ids.first {
                Button("Hop Details / WHOIS") { model.openDetails(i) }
            }
        } primaryAction: { ids in
            if let i = ids.first { model.openDetails(i) }
        }
    }
}
