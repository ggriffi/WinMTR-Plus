//*****************************************************************************
// FILE:            WinMTRAsn.cpp
//
//*****************************************************************************

#include "WinMTRGlobal.h"
#include "WinMTRAsn.h"
#include <ws2tcpip.h>
#include <windns.h>
#include <map>
#include <string>

#pragma comment(lib, "dnsapi.lib")

//*****************************************************************************
// Address classes with no public owner
//*****************************************************************************
const char *Asn::SpecialRange(unsigned long a)
{
	unsigned b1 = (a >> 24) & 0xff, b2 = (a >> 16) & 0xff;
	if(b1 == 10)							return "Private (RFC 1918)";
	if(b1 == 172 && (b2 & 0xf0) == 16)		return "Private (RFC 1918)";
	if(b1 == 192 && b2 == 168)				return "Private (RFC 1918)";
	if(b1 == 100 && (b2 & 0xc0) == 64)		return "Carrier-grade NAT (RFC 6598)";
	if(b1 == 127)							return "Loopback";
	if(b1 == 169 && b2 == 254)				return "Link-local";
	if(b1 == 0)								return "Reserved";
	if(b1 >= 224 && b1 < 240)				return "Multicast";
	if(b1 >= 240)							return "Reserved";
	if(b1 == 198 && (b2 & 0xfe) == 18)		return "Benchmarking (RFC 2544)";
	return NULL;
}


//*****************************************************************************
// Team Cymru DNS
//*****************************************************************************

// First TXT string of a DNS answer, or false.
static bool DnsTxt(const char *name, std::string &out)
{
	PDNS_RECORD rec = NULL;
	DNS_STATUS st = DnsQuery_A(name, DNS_TYPE_TEXT, DNS_QUERY_STANDARD, NULL, &rec, NULL);
	if(st != ERROR_SUCCESS || rec == NULL)
		return false;

	bool found = false;
	for(PDNS_RECORD r = rec; r; r = r->pNext) {
		if(r->wType == DNS_TYPE_TEXT && r->Data.TXT.dwStringCount > 0 && r->Data.TXT.pStringArray[0]) {
			out = (const char *)r->Data.TXT.pStringArray[0];
			found = true;
			break;
		}
	}
	DnsRecordListFree(rec, DnsFreeRecordList);
	return found;
}

static std::string Trim(const std::string &s)
{
	size_t b = s.find_first_not_of(" \t\r\n\"");
	if(b == std::string::npos) return "";
	size_t e = s.find_last_not_of(" \t\r\n\"");
	return s.substr(b, e - b + 1);
}

// Splits "a | b | c" into trimmed fields.
static int SplitPipes(const std::string &s, std::string *fields, int max)
{
	int n = 0;
	size_t start = 0;
	while(n < max) {
		size_t bar = s.find('|', start);
		fields[n++] = Trim(s.substr(start, bar == std::string::npos ? std::string::npos : bar - start));
		if(bar == std::string::npos) break;
		start = bar + 1;
	}
	return n;
}

static void Copy(char *dst, size_t len, const std::string &src)
{
	strncpy(dst, src.c_str(), len - 1);
	dst[len - 1] = '\0';
}

// AS names barely change: cache them across hops and traces. The lock is a
// static object so it exists before any lookup thread starts.
struct CacheLock {
	CRITICAL_SECTION cs;
	CacheLock()  { InitializeCriticalSection(&cs); }
	~CacheLock() { DeleteCriticalSection(&cs); }
};
static CacheLock g_cache;
static std::map<std::string, std::string> g_asNames;

static std::string AsName(const std::string &asn)
{
	EnterCriticalSection(&g_cache.cs);
	std::map<std::string, std::string>::iterator it = g_asNames.find(asn);
	bool hit = it != g_asNames.end();
	std::string name = hit ? it->second : "";
	LeaveCriticalSection(&g_cache.cs);
	if(hit)
		return name;

	// "13335 | US | arin | 2010-07-14 | CLOUDFLARENET, US"
	std::string txt, f[5];
	if(DnsTxt(("AS" + asn + ".asn.cymru.com").c_str(), txt) && SplitPipes(txt, f, 5) == 5) {
		name = f[4];
		// drop the trailing ", CC" that Cymru appends
		size_t comma = name.rfind(", ");
		if(comma != std::string::npos && name.size() - comma == 4)
			name = name.substr(0, comma);
	}

	EnterCriticalSection(&g_cache.cs);
	g_asNames[asn] = name;
	LeaveCriticalSection(&g_cache.cs);
	return name;
}

bool Asn::Lookup(unsigned long a, AsnInfo &out)
{
	memset(&out, 0, sizeof(out));

	const char *special = SpecialRange(a);
	if(special) {
		out.state = AsnInfo::SPECIAL;
		strncpy(out.asname, special, sizeof(out.asname) - 1);
		return true;
	}

	char q[96];
	sprintf(q, "%lu.%lu.%lu.%lu.origin.asn.cymru.com", a & 0xff, (a >> 8) & 0xff, (a >> 16) & 0xff, (a >> 24) & 0xff);

	// "13335 | 1.1.1.0/24 | AU | apnic | 2011-08-11"
	std::string txt, f[5];
	if(!DnsTxt(q, txt) || SplitPipes(txt, f, 5) < 4) {
		out.state = AsnInfo::FAILED;
		return false;
	}

	Copy(out.asnAll, sizeof(out.asnAll), f[0]);
	std::string first = f[0].substr(0, f[0].find(' '));
	Copy(out.asn, sizeof(out.asn), first);
	Copy(out.prefix, sizeof(out.prefix), f[1]);
	Copy(out.cc, sizeof(out.cc), f[2]);
	Copy(out.registry, sizeof(out.registry), f[3]);
	Copy(out.allocated, sizeof(out.allocated), f[4]);
	if(!first.empty())
		Copy(out.asname, sizeof(out.asname), AsName(first));
	out.state = AsnInfo::DONE;
	return true;
}

CString Asn::Label(const AsnInfo &info)
{
	if(info.state == AsnInfo::DONE && info.asn[0])
		return CString("AS") + info.asn;
	return "";
}


//*****************************************************************************
// WHOIS
//*****************************************************************************

// One WHOIS query. Returns false on connection failure.
static bool WhoisQuery(const char *server, const char *query, std::string &out)
{
	out.clear();
	struct addrinfo hints, *res = NULL;
	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	if(getaddrinfo(server, "43", &hints, &res) != 0 || res == NULL)
		return false;

	SOCKET s = INVALID_SOCKET;
	for(struct addrinfo *ai = res; ai; ai = ai->ai_next) {
		s = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
		if(s == INVALID_SOCKET) continue;
		DWORD tmo = 10000;
		setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tmo, sizeof(tmo));
		setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&tmo, sizeof(tmo));
		if(connect(s, ai->ai_addr, (int)ai->ai_addrlen) == 0)
			break;
		closesocket(s);
		s = INVALID_SOCKET;
	}
	freeaddrinfo(res);
	if(s == INVALID_SOCKET)
		return false;

	std::string req = std::string(query) + "\r\n";
	send(s, req.c_str(), (int)req.size(), 0);

	char buf[4096];
	int n;
	while((n = recv(s, buf, sizeof(buf), 0)) > 0 && out.size() < 256 * 1024)
		out.append(buf, n);
	closesocket(s);
	return !out.empty();
}

// Value of the first "key:" line (case-insensitive), trimmed.
static std::string Field(const std::string &text, const char *key)
{
	size_t klen = strlen(key);
	size_t pos = 0;
	while(pos < text.size()) {
		size_t eol = text.find('\n', pos);
		if(eol == std::string::npos) eol = text.size();
		std::string line = text.substr(pos, eol - pos);
		if(line.size() > klen && _strnicmp(line.c_str(), key, klen) == 0 && line[klen] == ':')
			return Trim(line.substr(klen + 1));
		pos = eol + 1;
	}
	return "";
}

static const char *RegistryServer(const char *registry)
{
	if(!registry || !*registry)				return NULL;
	if(_stricmp(registry, "arin") == 0)		return "whois.arin.net";
	if(_stricmp(registry, "ripencc") == 0)	return "whois.ripe.net";
	if(_stricmp(registry, "apnic") == 0)	return "whois.apnic.net";
	if(_stricmp(registry, "lacnic") == 0)	return "whois.lacnic.net";
	if(_stricmp(registry, "afrinic") == 0)	return "whois.afrinic.net";
	return NULL;
}

// "whois://whois.ripe.net:43" -> "whois.ripe.net"; other schemes -> ""
static std::string ReferralHost(const std::string &ref)
{
	std::string r = ref;
	if(_strnicmp(r.c_str(), "whois://", 8) == 0)
		r = r.substr(8);
	else if(r.find("://") != std::string::npos)
		return "";
	size_t colon = r.find_first_of(":/");
	if(colon != std::string::npos) r = r.substr(0, colon);
	return Trim(r);
}

static std::string QueryFor(const std::string &server, const char *ip)
{
	// ARIN: "n" limits the answer to networks (no org/POC search hits).
	if(_stricmp(server.c_str(), "whois.arin.net") == 0)
		return std::string("n + ") + ip;
	return ip;
}

// WHOIS text arrives as UTF-8 (or Latin-1); convert for the ANSI UI and use CRLF.
static CString ToDisplay(const std::string &raw)
{
	CString text;
	int wlen = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, raw.c_str(), (int)raw.size(), NULL, 0);
	if(wlen > 0) {
		std::wstring w(wlen, L'\0');
		MultiByteToWideChar(CP_UTF8, 0, raw.c_str(), (int)raw.size(), &w[0], wlen);
		int alen = WideCharToMultiByte(CP_ACP, 0, w.c_str(), wlen, NULL, 0, "?", NULL);
		std::string a(alen, '\0');
		WideCharToMultiByte(CP_ACP, 0, w.c_str(), wlen, &a[0], alen, "?", NULL);
		text = a.c_str();
	} else {
		text = raw.c_str();
	}
	text.Replace("\r\n", "\n");
	text.Replace("\r", "\n");
	text.Replace("\n", "\r\n");
	return text;
}

CString Asn::Whois(unsigned long a, const char *registry, CString &usedServer)
{
	char ip[32];
	sprintf(ip, "%lu.%lu.%lu.%lu", (a >> 24) & 0xff, (a >> 16) & 0xff, (a >> 8) & 0xff, a & 0xff);

	std::string server;
	const char *reg = RegistryServer(registry);
	if(reg) {
		server = reg;
	} else {
		std::string iana;
		if(!WhoisQuery("whois.iana.org", ip, iana)) {
			usedServer = "whois.iana.org";
			return "Error: could not reach whois.iana.org (TCP port 43 may be blocked).";
		}
		server = Field(iana, "refer");
		if(server.empty()) {
			usedServer = "whois.iana.org";
			return ToDisplay(iana);
		}
	}

	std::string text;
	if(!WhoisQuery(server.c_str(), QueryFor(server, ip).c_str(), text)) {
		usedServer = server.c_str();
		return CString("Error: no answer from ") + server.c_str() + " (TCP port 43 may be blocked).";
	}

	// ARIN hands some blocks to another registry or an ISP's own server.
	std::string ref = ReferralHost(Field(text, "ReferralServer"));
	if(!ref.empty() && _stricmp(ref.c_str(), server.c_str()) != 0) {
		std::string more;
		if(WhoisQuery(ref.c_str(), QueryFor(ref, ip).c_str(), more)) {
			server = ref;
			text = more;
		}
	}

	usedServer = server.c_str();
	return ToDisplay(text);
}

CString Asn::WhoisSummary(const CString &rawC)
{
	std::string raw((LPCSTR)rawC);

	struct { const char *label; const char *keys[6]; } rows[] = {
		{ "Net name",		{ "NetName", "netname", "owner-id", NULL } },
		{ "Organization",	{ "OrgName", "org-name", "owner", "descr", "Organization", NULL } },
		{ "Range",			{ "NetRange", "inetnum", NULL } },
		{ "CIDR",			{ "CIDR", "route", NULL } },
		{ "Country",		{ "Country", "country", NULL } },
		{ "Abuse contact",	{ "OrgAbuseEmail", "abuse-mailbox", "RAbuseEmail", NULL } },
		{ "Updated",		{ "Updated", "last-modified", "changed", NULL } },
	};

	CString out, line;
	for(int i = 0; i < _countof(rows); i++) {
		std::string v;
		for(int k = 0; rows[i].keys[k] && v.empty(); k++)
			v = Field(raw, rows[i].keys[k]);

		// RIPE puts the abuse address in a comment line instead of a field.
		if(v.empty() && i == 5) {
			size_t p = raw.find("Abuse contact for");
			if(p != std::string::npos) {
				size_t q1 = raw.find('\'', raw.find(" is ", p));
				size_t q2 = q1 == std::string::npos ? q1 : raw.find('\'', q1 + 1);
				if(q2 != std::string::npos)
					v = raw.substr(q1 + 1, q2 - q1 - 1);
			}
		}
		if(!v.empty()) {
			line.Format("  %-16s %s\r\n", rows[i].label, v.c_str());
			out += line;
		}
	}
	return out;
}
