//*****************************************************************************
// FILE:            WinMTRNet.h
//
// DESCRIPTION:
//   ICMP trace engine: one worker thread per TTL (a single thread in ping
//   mode), plus reverse-DNS and ASN lookup threads.
//   All per-hop statistics are guarded by ghMutex.
//
//*****************************************************************************

#ifndef WINMTRNET_H_
#define WINMTRNET_H_

#include "WinMTRAsn.h"


class WinMTRDialog;

typedef ip_option_information IPINFO, *PIPINFO, FAR *LPIPINFO;

#ifdef _WIN64
typedef icmp_echo_reply32 ICMPECHO, *PICMPECHO, FAR *LPICMPECHO;
#else
typedef icmp_echo_reply ICMPECHO, *PICMPECHO, FAR *LPICMPECHO;
#endif

#define ECHO_REPLY_TIMEOUT 5000
#define MAX_HOPS 30

struct s_nethost {
  __int32 addr;			// IP as a decimal, big endian
  int xmit;				// number of PING packets sent
  int returned;			// number of ICMP echo replies received
  unsigned long total;	// total time
  int last;				// last time
  int best;				// best time
  int worst;			// worst time
  double sumsq;			// sum of squared RTTs, for standard deviation
  unsigned long jitter_total;	// sum of |rtt - previous rtt|
  int jitter_count;		// number of jitter samples
  int hist[GRAPH_SAMPLES];	// ring buffer of recent RTTs, -1 = no reply
  int histCount;
  int histPos;
  char name[255];
  AsnInfo asn;			// network owner, filled in by a lookup thread
};

//*****************************************************************************
// CLASS:  WinMTRNet
//
//
//*****************************************************************************

class WinMTRNet {
	typedef HANDLE (WINAPI *LPFNICMPCREATEFILE)(VOID);
	typedef BOOL  (WINAPI *LPFNICMPCLOSEHANDLE)(HANDLE);
	typedef DWORD (WINAPI *LPFNICMPSENDECHO)(HANDLE, u_long, LPVOID, WORD, LPVOID, LPVOID, DWORD, DWORD);

public:

	WinMTRNet(WinMTRDialog *wp);
	~WinMTRNet();
	void	DoTrace(int address, int mode);	// blocks until the trace ends
	void	ResetHops();
	void	StopTrace();

	int		GetAddr(int at);
	int		GetName(int at, char *n);	// n must hold at least 255 chars
	int		GetBest(int at);
	int		GetWorst(int at);
	int		GetAvg(int at);
	double	GetAvgF(int at);
	double	GetStDev(int at);
	double	GetJitter(int at);
	int		GetPercent(int at);
	double	GetPercentF(int at);
	int		GetLast(int at);
	int		GetReturned(int at);
	int		GetXmit(int at);
	int		GetMax();

	void	SetAddr(int at, __int32 addr);
	void	SetName(int at, const char *n);
	void	RecordReply(int at, int rtt);	// last/best/worst/avg/stdev/jitter/returned, atomically
	void	RecordLoss(int at);			// no reply: adds a timeout to the graph history
	void	AddXmit(int at);
	int		GetHistory(int at, int *out, int max);	// oldest first; returns count
	void	GetAsn(int at, AsnInfo &out);

	// Helper threads (DNS, ASN) carry the generation they were started in and
	// drop their result if a new trace has begun since.
	bool	StoreName(int at, __int32 addr, LONG gen, const char *n);
	bool	StoreAsn(int at, __int32 addr, LONG gen, const AsnInfo &info);
	void	HelperDone()	{ InterlockedDecrement(&helpers); }

	WinMTRDialog		*wmtrdlg;
	__int32				last_remote_addr;
	volatile bool		tracing;
	volatile bool		completed;		// last trace ended on its own (traceroute mode)
	int					mode;			// TraceMode of the current/last trace
	bool				initialized;
	HANDLE				hICMP;
	LPFNICMPCREATEFILE	lpfnIcmpCreateFile;
	LPFNICMPCLOSEHANDLE lpfnIcmpCloseHandle;
	LPFNICMPSENDECHO	lpfnIcmpSendEcho;
private:
	HINSTANCE			hICMP_DLL;
	bool				wsaStarted;

	struct s_nethost	host[MaxHost];
	HANDLE				ghMutex;
	volatile LONG		generation;		// bumped by ResetHops
	volatile LONG		helpers;		// DNS/ASN threads still running
};

#endif	// ifndef WINMTRNET_H_
