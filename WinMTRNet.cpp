//*****************************************************************************
// FILE:            WinMTRNet.cpp
//
//*****************************************************************************
#include "WinMTRGlobal.h"
#include "WinMTRNet.h"
#include "WinMTRDialog.h"
#include <iostream>
#include <sstream>

#define TRACE_MSG(msg)										\
	{														\
	std::ostringstream dbg_msg(std::ostringstream::out);	\
	dbg_msg << msg << std::endl;							\
	OutputDebugString(dbg_msg.str().c_str());				\
	}

#define IPFLAG_DONT_FRAGMENT	0x02

struct trace_thread {
	int			address;
	WinMTRNet	*winmtr;
	int			ttl;
	int			hop;		// row the results go to (ttl - 1, or 0 in ping mode)
	int			probes;		// stop after this many probes; 0 = until stopped
	DWORD		timeout;	// ms to wait for each reply
	bool		pastDest;	// stop once the destination answers at a lower TTL
};

// Context for the reverse-DNS and ASN helper threads.
struct hop_helper_thread {
	int			index;
	__int32		addr;		// network byte order, as stored in s_nethost
	LONG		gen;
	WinMTRNet	*winmtr;
};

static unsigned __stdcall TraceThread(void *p);
static void DnsResolverThread(void *p);
static void AsnResolverThread(void *p);

WinMTRNet::WinMTRNet(WinMTRDialog *wp) {

	ghMutex = CreateMutex(NULL, FALSE, NULL);
	tracing = false;
	completed = false;
	mode = MODE_MTR;
	generation = 0;
	helpers = 0;
	initialized = false;
	wsaStarted = false;
	wmtrdlg = wp;
	last_remote_addr = 0;
	hICMP = INVALID_HANDLE_VALUE;
	hICMP_DLL = NULL;
	lpfnIcmpCreateFile = NULL;
	lpfnIcmpCloseHandle = NULL;
	lpfnIcmpSendEcho = NULL;

	ResetHops();

	WSADATA wsaData;
	if( WSAStartup(MAKEWORD(2, 2), &wsaData) ) {
		AfxMessageBox("Failed initializing windows sockets library!");
		return;
	}
	wsaStarted = true;

	// The ICMP API lives in IPHLPAPI.DLL on every supported Windows version;
	// ICMP.DLL is only a legacy forwarder, kept as a fallback.
	hICMP_DLL = LoadLibrary(_T("IPHLPAPI.DLL"));
	if (hICMP_DLL == NULL)
		hICMP_DLL = LoadLibrary(_T("ICMP.DLL"));
	if (hICMP_DLL == NULL) {
		AfxMessageBox("Failed: unable to load the ICMP library (IPHLPAPI.DLL)!");
		return;
	}

	lpfnIcmpCreateFile  = (LPFNICMPCREATEFILE)GetProcAddress(hICMP_DLL,"IcmpCreateFile");
	lpfnIcmpCloseHandle = (LPFNICMPCLOSEHANDLE)GetProcAddress(hICMP_DLL,"IcmpCloseHandle");
	lpfnIcmpSendEcho    = (LPFNICMPSENDECHO)GetProcAddress(hICMP_DLL,"IcmpSendEcho");
	if ((!lpfnIcmpCreateFile) || (!lpfnIcmpCloseHandle) || (!lpfnIcmpSendEcho)) {
		AfxMessageBox("The ICMP system library is missing required functions!");
		return;
	}

	hICMP = (HANDLE) lpfnIcmpCreateFile();
	if (hICMP == INVALID_HANDLE_VALUE) {
		AfxMessageBox("Error opening an ICMP handle!");
		return;
	}

	initialized = true;
}

WinMTRNet::~WinMTRNet()
{
	// DNS/ASN threads hold a pointer to us; give them a moment to finish.
	for(int waited = 0; InterlockedCompareExchange(&helpers, 0, 0) > 0 && waited < 3000; waited += 50)
		Sleep(50);

	if(hICMP != INVALID_HANDLE_VALUE && lpfnIcmpCloseHandle)
		lpfnIcmpCloseHandle(hICMP);
	if(hICMP_DLL)
		FreeLibrary(hICMP_DLL);
	if(wsaStarted)
		WSACleanup();
	if(ghMutex)
		CloseHandle(ghMutex);
}

void WinMTRNet::ResetHops()
{
	WaitForSingleObject(ghMutex, INFINITE);
	InterlockedIncrement(&generation);
	for(int i = 0; i < MaxHost;i++) {
		host[i].addr = 0;
		host[i].xmit = 0;
		host[i].returned = 0;
		host[i].total = 0;
		host[i].last = 0;
		host[i].best = 0;
		host[i].worst = 0;
		host[i].sumsq = 0.0;
		host[i].jitter_total = 0;
		host[i].jitter_count = 0;
		host[i].histCount = 0;
		host[i].histPos = 0;
		memset(host[i].name,0,sizeof(host[i].name));
		memset(&host[i].asn,0,sizeof(host[i].asn));
	}
	ReleaseMutex(ghMutex);
}

void WinMTRNet::DoTrace(int address, int traceMode)
{
	HANDLE hThreads[MAX_HOPS];
	int nThreads = 0;

	if(!initialized) return;

	ResetHops();
	mode = traceMode;
	last_remote_addr = address;
	completed = false;
	tracing = true;

	// Ping: one thread, full TTL, results in row 0.
	// MTR/traceroute: one thread per TTL value. _beginthreadex (not
	// _beginthread) so the handles stay valid until we close them.
	int count = (mode == MODE_PING) ? 1 : MAX_HOPS;
	for(int i = 0; i < count; i++) {
		trace_thread *current = new trace_thread;
		current->address = address;
		current->winmtr = this;
		current->ttl = (mode == MODE_PING) ? PING_TTL : i + 1;
		current->hop = i;
		current->probes = (mode == MODE_TRACE) ? TRACE_PROBES : 0;
		current->timeout = (mode == MODE_TRACE) ? TRACE_TIMEOUT : ECHO_REPLY_TIMEOUT;
		current->pastDest = (mode != MODE_PING);
		uintptr_t h = _beginthreadex(NULL, 0, TraceThread, current, 0, NULL);
		if(h == 0) {
			delete current;
			continue;
		}
		hThreads[nThreads++] = (HANDLE)h;
	}

	if(nThreads > 0)
		WaitForMultipleObjects(nThreads, hThreads, TRUE, INFINITE);

	for(int i = 0; i < nThreads; i++)
		CloseHandle(hThreads[i]);

	completed = tracing;	// still set = nobody pressed Stop
	tracing = false;
}

void WinMTRNet::StopTrace()
{
	tracing = false;
}

static const char *IcmpStatusText(ULONG status)
{
	switch(status) {
		case IP_BUF_TOO_SMALL:			return "Reply buffer too small.";
		case IP_DEST_NET_UNREACHABLE:	return "Destination network unreachable.";
		case IP_DEST_HOST_UNREACHABLE:	return "Destination host unreachable.";
		case IP_DEST_PROT_UNREACHABLE:	return "Destination protocol unreachable.";
		case IP_DEST_PORT_UNREACHABLE:	return "Destination port unreachable.";
		case IP_NO_RESOURCES:			return "Insufficient IP resources were available.";
		case IP_BAD_OPTION:				return "Bad IP option was specified.";
		case IP_HW_ERROR:				return "Hardware error occurred.";
		case IP_PACKET_TOO_BIG:			return "Packet was too big.";
		case IP_REQ_TIMED_OUT:			return "Request timed out.";
		case IP_BAD_REQ:				return "Bad request.";
		case IP_BAD_ROUTE:				return "Bad route.";
		case IP_TTL_EXPIRED_REASSEM:	return "The time to live expired during fragment reassembly.";
		case IP_PARAM_PROBLEM:			return "Parameter problem.";
		case IP_SOURCE_QUENCH:			return "Datagrams are arriving too fast to be processed and datagrams may have been discarded.";
		case IP_OPTION_TOO_BIG:			return "An IP option was too big.";
		case IP_BAD_DESTINATION:		return "Bad destination.";
		default:						return "General failure.";
	}
}

static unsigned __stdcall TraceThread(void *p)
{
	trace_thread* current = (trace_thread*)p;
	WinMTRNet *wmtrnet = current->winmtr;
	const int hop = current->hop;
	int sent = 0;
	TRACE_MSG("Thread with TTL=" << current->ttl << " started.");

	IPINFO			stIPInfo;
	DWORD			dwReplyCount;
	char			achReqData[MAX_PING_SIZE];
	// reply = ICMP_ECHO_REPLY + echoed data + room for an ICMP error header
	char			achRepData[sizeof(ICMPECHO) + MAX_PING_SIZE + 64];

	// Clamp the payload: values above the buffer size used to overflow the stack.
	int nDataLen = wmtrnet->wmtrdlg->pingsize;
	if(nDataLen < MIN_PING_SIZE) nDataLen = MIN_PING_SIZE;
	if(nDataLen > MAX_PING_SIZE) nDataLen = MAX_PING_SIZE;

	stIPInfo.Ttl			= (UCHAR)current->ttl;
	stIPInfo.Tos			= 0;
	stIPInfo.Flags			= IPFLAG_DONT_FRAGMENT;
	stIPInfo.OptionsSize	= 0;
	stIPInfo.OptionsData	= NULL;

	memset(achReqData, ' ', sizeof(achReqData));

	while(wmtrnet->tracing) {

		// The ICMP API does not report the reply TTL, so stop threads that
		// are past the destination hop.
		if( current->pastDest && current->ttl > wmtrnet->GetMax() ) break;
		if( current->probes && sent >= current->probes ) break;
		sent++;

		ULONGLONG start = GetTickCount64();

		// NOTE: some routers rate-limit "TTL expired" replies, so a hop in the
		// middle can show loss even when the destination has none.
		dwReplyCount = wmtrnet->lpfnIcmpSendEcho(wmtrnet->hICMP, current->address, achReqData, (WORD)nDataLen,
												&stIPInfo, achRepData, sizeof(achRepData), current->timeout);

		PICMPECHO icmp_echo_reply = (PICMPECHO)achRepData;

		wmtrnet->AddXmit(hop);
		if (dwReplyCount != 0) {
			TRACE_MSG("TTL " << current->ttl << " Status " << icmp_echo_reply->Status << " Reply count " << dwReplyCount);

			switch(icmp_echo_reply->Status) {
				case IP_SUCCESS:
				case IP_TTL_EXPIRED_TRANSIT:
					wmtrnet->RecordReply(hop, (int)icmp_echo_reply->RoundTripTime);
					wmtrnet->SetAddr(hop, icmp_echo_reply->Address);
				break;
				default:
					wmtrnet->SetName(hop, IcmpStatusText(icmp_echo_reply->Status));
					wmtrnet->RecordLoss(hop);
			}
		} else {
			wmtrnet->RecordLoss(hop);
		}

		// Wait out the rest of the interval in short slices, so Stop/Exit is
		// quick. The old code skipped the wait when no reply came back, which
		// spun at 100% CPU if IcmpSendEcho failed immediately.
		// Traceroute sends its probes back to back, like tracert.
		ULONGLONG intervalMs = current->probes ? 100 : (ULONGLONG)(wmtrnet->wmtrdlg->interval * 1000.0);
		ULONGLONG elapsed = GetTickCount64() - start;
		while(wmtrnet->tracing && elapsed < intervalMs) {
			ULONGLONG left = intervalMs - elapsed;
			Sleep((DWORD)(left < 100 ? left : 100));
			elapsed = GetTickCount64() - start;
		}

	} /* end ping loop */

	TRACE_MSG("Thread with TTL=" << current->ttl << " stopped.");

	delete current;
	return 0;
}

int WinMTRNet::GetAddr(int at)
{
	WaitForSingleObject(ghMutex, INFINITE);
	int addr = ntohl(host[at].addr);
	ReleaseMutex(ghMutex);
	return addr;
}

int WinMTRNet::GetName(int at, char *n)
{
	WaitForSingleObject(ghMutex, INFINITE);
	if(host[at].name[0] == '\0') {
		int addr = ntohl(host[at].addr);
		if(addr == 0)
			n[0] = '\0';
		else
			sprintf(n, "%d.%d.%d.%d", (addr >> 24) & 0xff, (addr >> 16) & 0xff, (addr >> 8) & 0xff, addr & 0xff);
	} else {
		strcpy(n, host[at].name);	// name[] is always NUL-terminated within 255
	}
	ReleaseMutex(ghMutex);
	return 0;
}

int WinMTRNet::GetBest(int at)
{
	WaitForSingleObject(ghMutex, INFINITE);
	int ret = host[at].best;
	ReleaseMutex(ghMutex);
	return ret;
}

int WinMTRNet::GetWorst(int at)
{
	WaitForSingleObject(ghMutex, INFINITE);
	int ret = host[at].worst;
	ReleaseMutex(ghMutex);
	return ret;
}

int WinMTRNet::GetAvg(int at)
{
	WaitForSingleObject(ghMutex, INFINITE);
	int ret = host[at].returned == 0 ? 0 : host[at].total / host[at].returned;
	ReleaseMutex(ghMutex);
	return ret;
}

double WinMTRNet::GetAvgF(int at)
{
	WaitForSingleObject(ghMutex, INFINITE);
	double ret = host[at].returned == 0 ? 0.0 : (double)host[at].total / host[at].returned;
	ReleaseMutex(ghMutex);
	return ret;
}

double WinMTRNet::GetStDev(int at)
{
	WaitForSingleObject(ghMutex, INFINITE);
	double ret = 0.0;
	int n = host[at].returned;
	if(n > 1) {
		double mean = (double)host[at].total / n;
		double var = host[at].sumsq / n - mean * mean;
		ret = var > 0.0 ? sqrt(var) : 0.0;
	}
	ReleaseMutex(ghMutex);
	return ret;
}

double WinMTRNet::GetJitter(int at)
{
	WaitForSingleObject(ghMutex, INFINITE);
	double ret = host[at].jitter_count == 0 ? 0.0 : (double)host[at].jitter_total / host[at].jitter_count;
	ReleaseMutex(ghMutex);
	return ret;
}

int WinMTRNet::GetPercent(int at)
{
	WaitForSingleObject(ghMutex, INFINITE);
	int ret = (host[at].xmit == 0) ? 0 : (100 - (100 * host[at].returned / host[at].xmit));
	ReleaseMutex(ghMutex);
	return ret;
}

double WinMTRNet::GetPercentF(int at)
{
	WaitForSingleObject(ghMutex, INFINITE);
	double ret = (host[at].xmit == 0) ? 0.0 : 100.0 - (100.0 * host[at].returned / host[at].xmit);
	if(ret < 0.0) ret = 0.0;
	ReleaseMutex(ghMutex);
	return ret;
}

int WinMTRNet::GetLast(int at)
{
	WaitForSingleObject(ghMutex, INFINITE);
	int ret = host[at].last;
	ReleaseMutex(ghMutex);
	return ret;
}

int WinMTRNet::GetReturned(int at)
{
	WaitForSingleObject(ghMutex, INFINITE);
	int ret = host[at].returned;
	ReleaseMutex(ghMutex);
	return ret;
}

int WinMTRNet::GetXmit(int at)
{
	WaitForSingleObject(ghMutex, INFINITE);
	int ret = host[at].xmit;
	ReleaseMutex(ghMutex);
	return ret;
}

int WinMTRNet::GetMax()
{
	if(mode == MODE_PING)
		return 1;

	WaitForSingleObject(ghMutex, INFINITE);
	int max = MAX_HOPS;

	// first match: traced address responds on ping requests, and the address is in the hosts list
	for(int i = 0; i < MAX_HOPS; i++) {
		if(host[i].addr == last_remote_addr) {
			max = i + 1;
			break;
		}
	}

	// second match:  traced address doesn't responds on ping requests
	if(max == MAX_HOPS) {
		while((max > 1) && (host[max - 1].addr == host[max - 2].addr) && (host[max - 1].addr != 0) ) max--;
	}

	ReleaseMutex(ghMutex);
	return max;
}

void WinMTRNet::SetAddr(int at, __int32 addr)
{
	WaitForSingleObject(ghMutex, INFINITE);
	if(host[at].addr == 0 && addr != 0) {
		TRACE_MSG("New address " << addr << " at hop " << at);
		host[at].addr = addr;

		// Resolver contexts are only allocated when used (one leaked before).
		void (*helpers_fn[2])(void *) = { NULL, NULL };
		if(wmtrdlg->useDNS) helpers_fn[0] = DnsResolverThread;
		if(wmtrdlg->useASN) {
			helpers_fn[1] = AsnResolverThread;
			host[at].asn.state = AsnInfo::PENDING;
		}
		for(int k = 0; k < 2; k++) {
			if(!helpers_fn[k]) continue;
			hop_helper_thread *t = new hop_helper_thread;
			t->index = at;
			t->addr = addr;
			t->gen = generation;
			t->winmtr = this;
			InterlockedIncrement(&helpers);
			if(_beginthread(helpers_fn[k], 0, t) == (uintptr_t)-1L) {
				InterlockedDecrement(&helpers);
				delete t;
			}
		}
	}
	ReleaseMutex(ghMutex);
}

bool WinMTRNet::StoreName(int at, __int32 addr, LONG gen, const char *n)
{
	WaitForSingleObject(ghMutex, INFINITE);
	bool current = (gen == generation && host[at].addr == addr);
	if(current) {
		strncpy(host[at].name, n, sizeof(host[at].name) - 1);
		host[at].name[sizeof(host[at].name) - 1] = '\0';
	}
	ReleaseMutex(ghMutex);
	return current;
}

bool WinMTRNet::StoreAsn(int at, __int32 addr, LONG gen, const AsnInfo &info)
{
	WaitForSingleObject(ghMutex, INFINITE);
	bool current = (gen == generation && host[at].addr == addr);
	if(current)
		host[at].asn = info;
	ReleaseMutex(ghMutex);
	return current;
}

void WinMTRNet::GetAsn(int at, AsnInfo &out)
{
	WaitForSingleObject(ghMutex, INFINITE);
	out = host[at].asn;
	ReleaseMutex(ghMutex);
}

void WinMTRNet::SetName(int at, const char *n)
{
	WaitForSingleObject(ghMutex, INFINITE);
	strncpy(host[at].name, n, sizeof(host[at].name) - 1);
	host[at].name[sizeof(host[at].name) - 1] = '\0';
	ReleaseMutex(ghMutex);
}

void WinMTRNet::RecordReply(int at, int rtt)
{
	WaitForSingleObject(ghMutex, INFINITE);
	s_nethost &h = host[at];
	if(h.returned > 0) {
		h.jitter_total += (unsigned long)abs(rtt - h.last);
		h.jitter_count++;
	}
	if(h.returned == 0 || rtt < h.best)
		h.best = rtt;
	if(rtt > h.worst)
		h.worst = rtt;
	h.last = rtt;
	h.total += rtt;
	h.sumsq += (double)rtt * rtt;
	h.returned++;
	h.hist[h.histPos] = rtt;
	h.histPos = (h.histPos + 1) % GRAPH_SAMPLES;
	if(h.histCount < GRAPH_SAMPLES) h.histCount++;
	ReleaseMutex(ghMutex);
}

void WinMTRNet::RecordLoss(int at)
{
	WaitForSingleObject(ghMutex, INFINITE);
	s_nethost &h = host[at];
	h.hist[h.histPos] = -1;
	h.histPos = (h.histPos + 1) % GRAPH_SAMPLES;
	if(h.histCount < GRAPH_SAMPLES) h.histCount++;
	ReleaseMutex(ghMutex);
}

int WinMTRNet::GetHistory(int at, int *out, int max)
{
	WaitForSingleObject(ghMutex, INFINITE);
	const s_nethost &h = host[at];
	int n = h.histCount < max ? h.histCount : max;
	int start = (h.histPos - n + GRAPH_SAMPLES) % GRAPH_SAMPLES;
	for(int i = 0; i < n; i++)
		out[i] = h.hist[(start + i) % GRAPH_SAMPLES];
	ReleaseMutex(ghMutex);
	return n;
}

void WinMTRNet::AddXmit(int at)
{
	WaitForSingleObject(ghMutex, INFINITE);
	host[at].xmit++;
	ReleaseMutex(ghMutex);
}

static void DnsResolverThread(void *p)
{
	TRACE_MSG("DNS resolver thread started.");
	hop_helper_thread *t = (hop_helper_thread*)p;

	int addr = ntohl(t->addr);
	char buf[100];
	sprintf(buf, "%d.%d.%d.%d", (addr >> 24) & 0xff, (addr >> 16) & 0xff, (addr >> 8) & 0xff, addr & 0xff);

	__int32 haddr = t->addr;
	struct hostent *phent = gethostbyaddr( (const char*)&haddr, sizeof(haddr), AF_INET);

	t->winmtr->StoreName(t->index, t->addr, t->gen, (phent && phent->h_name) ? phent->h_name : buf);
	t->winmtr->HelperDone();
	delete t;
	TRACE_MSG("DNS resolver thread stopped.");
}

static void AsnResolverThread(void *p)
{
	hop_helper_thread *t = (hop_helper_thread*)p;

	AsnInfo info;
	Asn::Lookup((unsigned long)ntohl(t->addr), info);
	t->winmtr->StoreAsn(t->index, t->addr, t->gen, info);
	t->winmtr->HelperDone();
	delete t;
}
