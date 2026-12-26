# WinMTR+

WinMTR+ 1.1.0 is ggrif's fork of WinMTR 0.92. It fixes crashes and memory-safety bugs and adds MTR/Ping/Traceroute modes, ASN and WHOIS lookups, live graphs, a dark theme, jitter/StDev statistics and CSV export. The original README follows the changes section.

## macOS version

A native macOS app (SwiftUI, macOS 14 Sonoma or later, Apple Silicon and Intel) lives in [`macos/`](macos). It has the same features as the Windows build:
- **Run modes:** MTR, Ping and Traceroute.
- **Lookups:** ASN/Network columns and Hop Details / WHOIS.
- **Graphs:** latency over time and a route overview.
- **Reports:** text, CSV and HTML, to copy or export.
- **Appearance:** a dark theme.

It needs no root or admin rights, because macOS allows unprivileged ICMP sockets.

**Install:** download `WinMTR-Plus-<version>-macOS.dmg` from the Releases page and drag WinMTR+ to Applications. The app is ad-hoc signed but not notarized, so the first launch is blocked. To allow it, either:
- open **System Settings > Privacy & Security**, then click **Open Anyway** for WinMTR+, or
- run `xattr -dr com.apple.quarantine /Applications/WinMTR+.app`.

**Command line:** the same binary prints a report without opening a window:

```
/Applications/WinMTR+.app/Contents/MacOS/WinMTRPlus --report --mode trace 1.1.1.1
/Applications/WinMTR+.app/Contents/MacOS/WinMTRPlus --report --mode ping --count 20 --csv example.com
```

Run it with `--help` for all options. `open -a WinMTR+ --args --mode ping 8.8.8.8` opens the app and starts pinging.

**Build from source** (Xcode 16 or later): `cd macos && swift test && ./build-app.sh`. The results go to `macos/dist/`. GitHub Actions builds and tests it on every change to `macos/`; see `.github/workflows/macos.yml`.

## What's new in WinMTR+ 1.1.0

- **Three run modes**, picked from the **Mode** box next to Host (it is remembered), or with `--mode mtr|ping|trace` on the command line:
  - *MTR*: the classic continuous per-hop statistics.
  - *Ping*: continuous ping of the destination only, with the same stats and graphs.
  - *Traceroute*: one pass with 3 probes per hop (like `tracert`), which stops by itself and shows the AS path in the status bar.
- **ASN columns:** every hop shows its origin AS and network owner (for example `AS13335  CLOUDFLARENET - Cloudflare, Inc. [AU]`), looked up through Team Cymru's DNS-based IP-to-ASN service. Private, CGNAT, loopback and link-local addresses are labeled instead of looked up. Turn this off in Options.
- **Hop Details / WHOIS:** double-click a hop, or select it and click **Hop Details / WHOIS** (with no hop selected it opens the destination). The window shows:
  - the hop's statistics;
  - the ASN breakdown: ASN, AS name, announced prefix, country, registry and allocation date;
  - a WHOIS summary: net name, organization, range, CIDR, country, abuse contact and last update;
  - the full WHOIS record from the right regional registry. It follows IANA and ARIN referrals and runs in the background.

  It has **Copy** and **Open in bgp.he.net** buttons. It replaces the old Host Properties dialog.
- **Reports** (text, CSV, HTML) now include the mode, the AS path and ASN/Network columns. CSV also has Prefix and Country.

ASN lookups are DNS queries to `asn.cymru.com`. WHOIS uses TCP port 43 to `whois.iana.org` and the registries. Some corporate networks block port 43.

## What's new in WinMTR+ 1.0.0

**New features**
- **Dark theme** throughout: title bar, buttons, inputs, list, header, status bar and every dialog.
- **Live graphs** below the hop list:
  - *Latency over time*: RTT for the selected hop over its last 120 pings, with timeouts marked in red and the average as a dotted line. It follows the destination until you pick a hop.
  - *Route overview*: one bar per hop showing average RTT, colored green, orange or red by loss, with a best-to-worst whisker. Click a bar to select that hop.
- **StDev and Jitter columns:** standard deviation of RTT and mean jitter (the average change between consecutive replies), shown in the list, the hop details and every export.
- **Decimal precision:** Loss % and Avg are shown to 0.1 instead of being rounded down to whole numbers.
- **Color-coded hops:** red for 20%+ loss, orange for some loss, gray for no reply.
- **CSV export:** **Export TXT/CSV** saves either format; choose `.csv` in the save dialog.
- **Better reports:** every report includes the target and start time. Exported files get a default name like `winmtr-github.com-20261226-142500.txt`. HTML reports are styled, and hostnames in them are escaped.
- **List view:** full-row select, grid lines and flicker-free refresh.
- **Faster stop:** Stop and Exit respond within about 100 ms instead of waiting out the full ping interval.
- **Options validation:** interval 0.1-60 s, ping size 0-8192 bytes, history 1-1000.

**Bug fixes**
- Ping sizes over 8192 bytes overflowed a stack buffer.
- Copy and export built reports with `strcat` into a fixed 25 KB stack buffer, which could overflow.
- The command-line parser wrote past the end of the process's command-line buffer and could overflow a 1 KB value buffer.
- A failed DNS lookup when a trace started dereferenced a null pointer and crashed.
- Trace threads were waited on through `_beginthread` handles, which can close before the wait; they now use `_beginthreadex`.
- A trace thread spun at 100% CPU when `IcmpSendEcho` failed immediately.
- The DNS resolver context leaked when name resolution was off.
- Registry handles leaked, the `value_size` read size was never initialized, and the history trim deleted one entry too many.
- The timer released a mutex it did not own, and the trace start had a race between threads.
- Text exports were written with doubled line endings (`\r\r\n`).
- The host field was trimmed on the left twice and never on the right.
- `UACUIAccess=true` stopped the unsigned exe from launching on modern Windows.
- The ICMP API now loads from `IPHLPAPI.DLL`, with `ICMP.DLL` as a fallback.

**Build:** Visual Studio 2022 (v143) with the **C++ MFC** component. Open `WinMTR.sln` or run
`msbuild WinMTR.sln /p:Configuration=Release /p:Platform=x64`.

**Rebranding:** the name, author and version are defined in `WinMTRGlobal.h` (`APP_NAME`, `APP_AUTHOR`, `APP_VERSION`). A few strings in `WinMTR.rc` repeat them: the Options, Help and License dialogs, the status bar text and the version info.

---

# Original README (WinMTR 0.92)

Thank you for downloading WinMTR v0.92!

## About

WinMTR is a free Microsoft Windows visual application that combines the functionality of the traceroute and ping in a single network diagnostic tool. WinMTR is Open Source Software, (barely) maintained by Dragos Manac.

It was started in 2000 by Vasile Laurentiu Stanimir as a clone for the popular Matt's Traceroute (hence MTR) Linux/UNIX utility.

## License & Redistribution

WinMTR is offered as Open Source Software under GPL v2.

- [Read more about the licensing conditions](http://www.gnu.org/licenses/gpl-2.0.html)
- [Download the code](https://github.com/WinMTR/WinMTR-Official)

## Installation

You will get a `.zip` archive containing two folders: `WinMTR-32` and `WinMTR-64`. Both contain two files: `WinMTR.exe` and `README.md`.

Just extract the `WinMTR.exe` for your platform (32 or 64 bit) and click to run it. If you don't know what version you need, just click on both files and see which one works ;-)

As you can see, WinMTR requires no other installation effort.

**Tip:** You can copy `WinMTR.exe` to `Windows/System32` so it's accessible via the command line (cmd).

## Usage

### Visual

1. Start WinMTR
2. Write the name or IP of the host (e.g. `github.com`)
3. Press the **Options** button to configure ping size, maximum hops and ping interval (the defaults are OK)
4. Push the **Start** button and wait
5. Copy or export the results in text or HTML format — useful if you want to document or file a complaint with your ISP
6. Click on **Clear History** to remove the hosts you have previously traced

### Command Line
```
winmtr --help        # See available options
winmtr github.com    # Trace a host
```

## Troubleshooting

**I type in the address and nothing happens.**
Usually this has to do with antivirus or firewall applications. Disable them when debugging or using WinMTR, or configure them properly.

**I get an error saying the program cannot be executed.**
You are running the 64-bit version on a 32-bit platform. Try the `WinMTR.exe` in the `WinMTR_x32` folder.

**I get an error not listed here.**
Please report it to us to make sure it's not a bug in the application.

## Changelog

| Date | Version | Changes |
|------|---------|---------|
| 2025-11-26 | — | Homepage moved to WinMTR.net and development repository to GitHub. Still looking for developers. |
| 2011-01-31 | v0.92 | Fixed reporting errors for very slow connections |
| 2011-01-11 | v0.91 | Released under GPL v2 by popular request |
| 2010-12-24 | v0.9 | Support for 32 and 64 bit OS. Works on Windows 7 as regular user. Various bug fixes. |
| 2002-01-20 | — | Last entered hosts and options now stored in registry. Moved to SourceForge. |
| 2001-09-05 | v0.7 | Combo box for host history. Fixed memory leak causing crashes. |
| 2000-11-27 | v0.6 | Added resizing support and flat buttons |
| 2000-11-26 | v0.5 | Copy to clipboard, save as text/HTML |
| 2000-08-03 | v0.4 | Double-click host for detailed info |
| 2000-08-02 | v0.3 | Fixed ICMP error codes handling |
| 2000-08-01 | v0.2 | Full command-line support |
| 2000-07-28 | v0.1 | First release |

## Bug Reports

Let us know if you identify bugs. Please include:

- WinMTR version
- Operating System and setup details

Before submitting, make sure it's not related to your specific configuration (antivirus, firewalls, etc.).

## Feature Requests

If you need functionality that others could also benefit from, let us know. We'll try to integrate it in future releases.

If you're a developer planning to extend the code, please reach out so we can integrate it into the official tree.

## Contact

Email: contact AT winmtr DOT net
