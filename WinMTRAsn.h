//*****************************************************************************
// FILE:            WinMTRAsn.h
//
// DESCRIPTION:
//   Network ownership lookups for a hop:
//     - ASN, prefix, country, registry and AS name via Team Cymru's DNS
//       service (origin.asn.cymru.com / asn.cymru.com TXT records)
//     - full WHOIS (TCP port 43), following IANA / ARIN referrals
//     - private / reserved address detection
//
//*****************************************************************************

#ifndef WINMTRASN_H_
#define WINMTRASN_H_

struct AsnInfo {
	enum { NONE = 0, PENDING, DONE, FAILED, SPECIAL };
	int  state;
	char asn[16];			// primary origin AS, digits only ("13335")
	char asnAll[64];		// every origin AS when a prefix is multi-homed
	char prefix[48];		// announced prefix ("1.1.1.0/24")
	char cc[8];				// country code of the allocation
	char registry[16];		// arin, ripencc, apnic, lacnic, afrinic
	char allocated[16];		// allocation date
	char asname[128];		// "CLOUDFLARENET" etc.; for SPECIAL, the address class
};

namespace Asn {
	// addr is in host byte order. Returns a label such as "Private (RFC 1918)"
	// for addresses that have no public owner, or NULL for public addresses.
	const char *SpecialRange(unsigned long addr);

	// Synchronous Team Cymru lookup. Fills out and returns true on success.
	bool Lookup(unsigned long addr, AsnInfo &out);

	// Synchronous WHOIS for an IPv4 address. registry is the Cymru registry
	// name when known (skips the IANA referral step), or NULL/"".
	// usedServer receives the server that answered. Returns the raw text,
	// with CRLF line endings, or an error message starting with "Error:".
	CString Whois(unsigned long addr, const char *registry, CString &usedServer);

	// Picks the interesting fields out of a WHOIS answer, one "Field: value"
	// line each, aligned for display.
	CString WhoisSummary(const CString &raw);

	// "AS13335" or "" when unknown.
	CString Label(const AsnInfo &info);
}

#endif // ifndef WINMTRASN_H_
