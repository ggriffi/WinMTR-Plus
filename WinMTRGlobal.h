//*****************************************************************************
// FILE:            WinMTRGlobal.h
//
//
// DESCRIPTION:
//   
//
// NOTES:
//    
//
//*****************************************************************************

#ifndef GLOBAL_H_
#define GLOBAL_H_

#ifndef  _WIN64
#define  _USE_32BIT_TIME_T
#endif

#define VC_EXTRALEAN

#include <afxwin.h>
#include <afxext.h>
#include <afxdisp.h>
#include <afxdtctl.h>

#ifndef _AFX_NO_AFXCMN_SUPPORT
  #include <afxcmn.h>
#endif 
#include <afxsock.h>

#include <process.h>
#include <stdio.h>
#include <io.h> 
#include <time.h>
#include <fcntl.h>
#include <ctype.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <memory.h>
#include <math.h>
#include <sys/types.h>
#include <sys/timeb.h>
#include <sys/stat.h>

#include "resource.h"

// Common Controls v6: visual styles, double-buffered list view, dark themes.
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

//-----------------------------------------------------------------------------
// Branding: change these to rename the app. Everything visible
// (title bar, status bar, reports, About/Help) is built from them.
// Keep the "Based on" credit: GPL v2 requires preserving original notices.
//-----------------------------------------------------------------------------
#define APP_NAME		"WinMTR+"
#define APP_AUTHOR		"ggrif"
#define APP_VERSION		"1.1.0"
#define APP_BASED_ON	"Based on WinMTR 0.92 by Appnor MSP / V. L. Stanimir (GPL v2)"

#define WINMTR_VERSION	APP_VERSION
#define WINMTR_LICENSE	"GPL v2 - GNU General Public License"
#define WINMTR_COPYRIGHT APP_NAME " " APP_VERSION " by " APP_AUTHOR ". " APP_BASED_ON
#define WINMTR_HOMEPAGE	"https://github.com/WinMTR/WinMTR-Official"

#ifdef _WIN64
#define APP_ARCH "64-bit"
#else
#define APP_ARCH "32-bit"
#endif

#define DEFAULT_PING_SIZE	64
#define DEFAULT_INTERVAL	1.0
#define DEFAULT_MAX_LRU		128
#define DEFAULT_DNS			TRUE

#define MIN_PING_SIZE		0
#define MAX_PING_SIZE		8192	// size of the request buffer in WinMTRNet
#define MIN_INTERVAL		0.1
#define MAX_INTERVAL		60.0

#define SAVED_PINGS 100
#define GRAPH_SAMPLES 120	// per-hop RTT history kept for the timeline graph
#define MaxHost 256
//#define MaxSequence 65536
#define MaxSequence 32767
//#define MaxSequence 5

#define MAXPACKET 4096
#define MINPACKET 64

#define MaxTransit 4

 
#define ICMP_ECHO		8
#define ICMP_ECHOREPLY		0

#define ICMP_TSTAMP		13
#define ICMP_TSTAMPREPLY	14

#define ICMP_TIME_EXCEEDED	11

#define ICMP_HOST_UNREACHABLE 3

#define MAX_UNKNOWN_HOSTS 10

#define IP_HEADER_LENGTH   20


// Run modes, selectable on the main window (and --mode on the command line)
enum TraceMode {
	MODE_MTR = 0,		// continuous per-hop statistics (classic MTR)
	MODE_PING = 1,		// continuous ping of the destination only
	MODE_TRACE = 2		// one traceroute pass, TRACE_PROBES per hop, then stop
};
#define MODE_COUNT		3
#define DEFAULT_MODE	MODE_MTR
#define DEFAULT_ASN		TRUE
#define TRACE_PROBES	3		// probes per hop in traceroute mode (like tracert)
#define TRACE_TIMEOUT	3000	// ms per probe in traceroute mode
#define PING_TTL		128		// TTL used in ping mode

const char MODE_NAMES[MODE_COUNT][12] = { "MTR", "Ping", "Traceroute" };

// Hop list columns
enum {
	COL_HOST, COL_NR, COL_ASN, COL_NETWORK, COL_LOSS, COL_SENT, COL_RECV,
	COL_BEST, COL_AVG, COL_WORST, COL_LAST, COL_STDEV, COL_JITTER,
	MTR_NR_COLS
};

const char MTR_COLS[ MTR_NR_COLS ][10] = {
		"Hostname",
		"Nr",
		"ASN",
		"Network",
		"Loss %",
		"Sent",
		"Recv",
		"Best",
		"Avrg",
		"Worst",
		"Last",
		"StDev",
		"Jitter"
};

const int MTR_COL_LENGTH[ MTR_NR_COLS ] = {
		190, 30, 66, 150, 54, 44, 44, 44, 50, 50, 44, 50, 50
};

int gettimeofday(struct timeval* tv, struct timezone *tz);

#endif // ifndef GLOBAL_H_
