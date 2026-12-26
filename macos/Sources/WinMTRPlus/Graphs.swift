import SwiftUI
import Charts
import MTRCore

struct Card: ViewModifier {
    func body(content: Content) -> some View {
        content
            .padding(10)
            .background(RoundedRectangle(cornerRadius: 8).fill(Color(nsColor: .controlBackgroundColor)))
            .overlay(RoundedRectangle(cornerRadius: 8).stroke(Color(nsColor: .separatorColor)))
    }
}

private func msAxis() -> some AxisContent {
    AxisMarks(position: .leading) { value in
        AxisGridLine()
        AxisValueLabel {
            if let d = value.as(Double.self) { Text("\(Int(d)) ms") }
        }
    }
}

struct TimelinePoint: Identifiable {
    let id: Int
    let rtt: Double     // -1 = lost
}

/// Latency over time for one hop.
struct TimelineChart: View {
    let hop: HopStats?
    let index: Int?
    let isDestination: Bool

    private var title: String {
        guard let hop, let index else { return "Latency over time" }
        return "Hop \(index + 1)  \(hop.displayName)" + (isDestination ? "  (destination)" : "")
    }

    private var points: [TimelinePoint] {
        guard let hop else { return [] }
        let offset = Limits.historySize - hop.history.count
        return hop.history.enumerated().map { TimelinePoint(id: offset + $0.offset, rtt: $0.element) }
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            HStack(alignment: .firstTextBaseline) {
                Text(title).font(.headline).lineLimit(1)
                Spacer()
                if let hop, hop.returned > 0 {
                    Text(String(format: "avg %.1f ms   jitter %.1f ms   loss %.1f%%", hop.avg, hop.jitter, hop.loss))
                        .font(.caption)
                        .foregroundStyle(.secondary)
                }
            }
            if points.isEmpty {
                Text("Start a trace to see latency over time.")
                    .foregroundStyle(.secondary)
                    .frame(maxWidth: .infinity, maxHeight: .infinity)
            } else {
                Chart {
                    ForEach(points) { p in
                        if p.rtt >= 0 {
                            AreaMark(x: .value("Sample", p.id), y: .value("RTT", p.rtt))
                                .foregroundStyle(Color.accentColor.opacity(0.18))
                            LineMark(x: .value("Sample", p.id), y: .value("RTT", p.rtt))
                                .foregroundStyle(Color.accentColor)
                        } else {
                            RuleMark(x: .value("Sample", p.id))
                                .foregroundStyle(Color.red.opacity(0.6))
                        }
                    }
                    if let hop, hop.returned > 0 {
                        RuleMark(y: .value("Average", hop.avg))
                            .foregroundStyle(Color.orange)
                            .lineStyle(StrokeStyle(lineWidth: 1, dash: [4, 3]))
                    }
                }
                .chartXScale(domain: 0...(Limits.historySize - 1))
                .chartXAxis(.hidden)
                .chartYAxis { msAxis() }
            }
        }
        .modifier(Card())
    }
}

struct RouteBar: Identifiable {
    let id: Int
    let label: String
    let hop: HopStats
}

/// One bar per hop: average RTT, colored by loss, with a best-to-worst whisker.
struct RouteChart: View {
    let hops: [HopStats]
    let selected: Int?
    let onSelect: (Int) -> Void

    private var bars: [RouteBar] {
        hops.enumerated().map { RouteBar(id: $0.offset, label: "\($0.offset + 1)", hop: $0.element) }
    }

    private func barColor(_ h: HopStats) -> Color {
        h.loss >= 20 ? .red : (h.loss > 0 ? .orange : .green)
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            HStack(alignment: .firstTextBaseline) {
                Text("Route overview").font(.headline)
                Spacer()
                Text("bar = avg, line = best to worst").font(.caption).foregroundStyle(.secondary)
            }
            Chart {
                ForEach(bars) { b in
                    if b.hop.returned > 0 {
                        BarMark(x: .value("Hop", b.label), y: .value("Avg", b.hop.avg))
                            .foregroundStyle(barColor(b.hop))
                            .opacity(selected == nil || selected == b.id ? 1.0 : 0.45)
                        RuleMark(x: .value("Hop", b.label),
                                 yStart: .value("Best", b.hop.best),
                                 yEnd: .value("Worst", b.hop.worst))
                            .foregroundStyle(Color.gray)
                    }
                }
            }
            .chartXScale(domain: bars.map(\.label))
            .chartYAxis { msAxis() }
            .chartOverlay { proxy in
                GeometryReader { geo in
                    Rectangle()
                        .fill(Color.clear)
                        .contentShape(Rectangle())
                        .gesture(SpatialTapGesture().onEnded { value in
                            guard let plot = proxy.plotFrame else { return }
                            let x = value.location.x - geo[plot].origin.x
                            if let label: String = proxy.value(atX: x), let n = Int(label) {
                                onSelect(n - 1)
                            }
                        })
                }
            }
        }
        .modifier(Card())
    }
}
