/* Mac OS 9 platform: the connection over Open Transport. One TCP endpoint, made non-blocking and used in synchronous
 * mode: the program asks it what has happened each time round its event loop, so no notifier runs at interrupt time.
 * Open Transport's headers are not in the build's toolchain, so the few calls and structures used are declared here,
 * as OpenTransport.h and OpenTptInternet.h declare them. The program links with Apple's OpenTransportLib and
 * OpenTptInternetLib. */
#include <Multiverse.h>
#include <string.h>
#include "mac.h"

/* ---- Open Transport ---- */
typedef long OTResult;
typedef long OSStatus_t;
typedef void *OTConfigurationRef;
typedef void *EndpointRef;
typedef void *InetSvcRef;
typedef unsigned long InetHost;
typedef struct { unsigned long maxlen, len; unsigned char *buf; } TNetbuf;
typedef struct { TNetbuf addr, opt, udata; long sequence; } TCall;
typedef struct { long addr, options, tsdu, etsdu, connect, discon; unsigned long servtype, flags; } TEndpointInfo;
typedef struct { unsigned short fAddressType; unsigned short fPort; InetHost fHost; unsigned char fUnused[8]; } InetAddress;
typedef struct { char name[256]; InetHost addrs[10]; } InetHostInfo;

enum {
    kOTNoDataErr = -3162, kOTFlowErr = -3161, kOTLookErr = -3158,
    T_LISTEN = 0x0001, T_CONNECT = 0x0002, T_DATA = 0x0004, T_EXDATA = 0x0008, T_DISCONNECT = 0x0010,
    T_ERROR = 0x0020, T_ORDREL = 0x0080, T_GODATA = 0x0100, T_GOEXDATA = 0x0200,
    AF_INET_TYPE = 2
};
#define kDefaultInternetServicesPath ((OTConfigurationRef)-3L)

extern OSStatus InitOpenTransportPriv(unsigned long flags, void *context);
extern void CloseOpenTransportPriv(void *context);
extern OTConfigurationRef OTCreateConfiguration(const char *path);
extern EndpointRef OTOpenEndpointPriv(OTConfigurationRef cfig, unsigned long oflags, TEndpointInfo *info, OSStatus *err, void *ctx);
extern InetSvcRef OTOpenInternetServicesPriv(OTConfigurationRef cfig, unsigned long oflags, OSStatus *err, void *ctx);
extern OSStatus OTCloseProviderPriv(void *ref, void *ctx);
extern OSStatus OTSetNonBlocking(void *ref);
extern OSStatus OTSetSynchronous(void *ref);
extern OSStatus OTBind(EndpointRef ref, void *req, void *ret);
extern OSStatus OTUnbind(EndpointRef ref);
extern OSStatus OTConnect(EndpointRef ref, TCall *snd, TCall *rcv);
extern OSStatus OTRcvConnect(EndpointRef ref, TCall *call);
extern OTResult OTLook(EndpointRef ref);
extern OTResult OTSnd(EndpointRef ref, void *buf, unsigned long n, unsigned long flags);
extern OTResult OTRcv(EndpointRef ref, void *buf, unsigned long n, unsigned long *flags);
extern OSStatus OTRcvDisconnect(EndpointRef ref, void *discon);
extern OSStatus OTRcvOrderlyDisconnect(EndpointRef ref);
extern OSStatus OTSndDisconnect(EndpointRef ref, TCall *call);
extern OSStatus OTSndOrderlyDisconnect(EndpointRef ref);
extern OSStatus OTInetStringToAddress(InetSvcRef ref, char *name, InetHostInfo *info);
extern OSStatus OTSetAsynchronous(void *ref);
extern OSStatus OTInstallNotifier(void *ref, void *notifier, void *context);

static int started;
/* The client's context, which the glue in Apple's own link libraries keeps and the toolchain here does not have: a block that
 * Open Transport fills in when the program starts it, with two cells of the program's own that it points to. It is read
 * from Open Transport's own code, and every call that makes something is given it. */
static unsigned long context_block[16];
static void *client_cell, *global_cell;
#define otctx ((void *)context_block)
static EndpointRef ep;
static int net_state = PM_NET_DOWN;
static int connect_pending;
static InetAddress peer;

/* The lookup of a name is asynchronous, so the program keeps handling events while the resolver works. Open Transport
 * calls the notifier when the answer is there, and the notifier only records it. */
static InetSvcRef svc;
static InetHostInfo host_info;
static volatile int lookup_done;
static volatile long lookup_result;
static int resolving, name_failed;

static void lookup_notify(void *context, unsigned long code, long result, void *cookie) {
    (void)context; (void)code;
    if (cookie == (void *)&host_info) { lookup_result = result; lookup_done = 1; }
}

static void end_lookup(void) {
    if (svc) { OTCloseProviderPriv(svc, otctx); svc = 0; }
    resolving = 0;
}

int pm_ot_start(void) {
    long v = 0;
    if (started) return 1;
    if (Gestalt('otan', &v) || !(v & 1)) return 0;
    context_block[2] = (unsigned long)&client_cell;
    context_block[3] = (unsigned long)&global_cell;
    if (InitOpenTransportPriv(1, otctx)) return 0;
    started = 1;
    return 1;
}

void pm_ot_stop(void) {
    if (started) { CloseOpenTransportPriv(otctx); started = 0; }
}

static void drop(void) {
    if (ep) {
        OTCloseProviderPriv(ep, otctx);
        ep = 0;
    }
    connect_pending = 0;
    end_lookup();
    name_failed = 0;
}

/* "a.b.c.d" as one number, or 0 when the text is a name */
static int dotted_quad(const char *s, InetHost *out) {
    unsigned long v = 0;
    int parts = 0;
    while (parts < 4) {
        unsigned long n = 0;
        int digits = 0;
        while (*s >= '0' && *s <= '9') { n = n * 10 + (unsigned long)(*s++ - '0'); digits++; if (n > 255) return 0; }
        if (!digits) return 0;
        v = (v << 8) | n;
        parts++;
        if (parts < 4) { if (*s != '.') return 0; s++; }
    }
    if (*s) return 0;
    *out = v;
    return 1;
}

/* Connects to an address, which is known. 0 when it started, or -1. */
static int start_connect(InetHost addr, int port) {
    OSStatus err = 0;
    TEndpointInfo info;
    OTConfigurationRef cfig;
    TCall call;
    OSStatus c;
    memset(&peer, 0, sizeof peer);
    peer.fAddressType = AF_INET_TYPE;
    peer.fPort = (unsigned short)port;
    peer.fHost = addr;
    cfig = OTCreateConfiguration("tcp");
    if (!cfig) return -1;
    memset(&info, 0, sizeof info);
    ep = OTOpenEndpointPriv(cfig, 0, &info, &err, otctx);
    if (!ep || err) { ep = 0; return -1; }
    OTSetNonBlocking(ep);
    OTSetSynchronous(ep);
    if (OTBind(ep, 0, 0)) { drop(); return -1; }
    memset(&call, 0, sizeof call);
    call.addr.len = sizeof peer;
    call.addr.maxlen = sizeof peer;
    call.addr.buf = (unsigned char *)&peer;
    c = OTConnect(ep, &call, 0);
    if (c == kOTNoDataErr) connect_pending = 1;
    else if (c == 0) { net_state = PM_NET_UP; return 0; }
    else { drop(); return -1; }
    net_state = PM_NET_CONNECTING;
    return 0;
}

static int wanted_port;
static char name_buf[260];

static int ot_open(const char *host, int port) {
    OSStatus err = 0;
    InetHost addr = 0;
    drop();
    if (!started) return -1;
    wanted_port = port;
    /* the address: four numbers, or a name that the resolver looks up while the program goes on */
    if (dotted_quad(host, &addr)) return start_connect(addr, port);
    svc = OTOpenInternetServicesPriv(kDefaultInternetServicesPath, 0, &err, otctx);
    if (!svc || err) { svc = 0; return -1; }
    memset(&host_info, 0, sizeof host_info);
    lookup_done = 0;
    lookup_result = 0;
    OTSetAsynchronous(svc);
    OTInstallNotifier(svc, (void *)lookup_notify, 0);
    strncpy(name_buf, host, sizeof name_buf - 1);
    name_buf[sizeof name_buf - 1] = 0;
    err = OTInetStringToAddress(svc, name_buf, &host_info);
    if (err) { end_lookup(); return -1; }
    resolving = 1;
    net_state = PM_NET_RESOLVING;
    return 0;
}

/* an event that came while a call was made: a disconnect, or the end of the server's side */
static void handle_look(void) {
    OTResult l = OTLook(ep);
    if (l == T_DISCONNECT) { OTRcvDisconnect(ep, 0); net_state = PM_NET_DOWN; }
    else if (l == T_ORDREL) { OTRcvOrderlyDisconnect(ep); net_state = PM_NET_DOWN; }
    else if (l == T_CONNECT) { TCall c; memset(&c, 0, sizeof c); OTRcvConnect(ep, &c); connect_pending = 0; net_state = PM_NET_UP; }
}

static int ot_state(void) {
    if (resolving) {
        if (lookup_done || host_info.addrs[0]) {
            InetHost addr = host_info.addrs[0];
            int failed = lookup_result != 0 || !addr;
            end_lookup();
            if (failed) { name_failed = 1; return PM_NET_NAME_FAILED; }
            if (start_connect(addr, wanted_port)) return PM_NET_DOWN;
            return net_state;
        }
        return PM_NET_RESOLVING;
    }
    if (name_failed) return PM_NET_NAME_FAILED;
    if (!ep) return PM_NET_DOWN;
    if (connect_pending) {
        OTResult l = OTLook(ep);
        if (l == T_CONNECT) { TCall c; memset(&c, 0, sizeof c); OTRcvConnect(ep, &c); connect_pending = 0; net_state = PM_NET_UP; }
        else if (l == T_DISCONNECT) { OTRcvDisconnect(ep, 0); connect_pending = 0; net_state = PM_NET_DOWN; }
    }
    return net_state;
}

static long ot_send(const char *bytes, long n) {
    OTResult r;
    if (!ep || net_state != PM_NET_UP) return -1;
    r = OTSnd(ep, (void *)bytes, (unsigned long)n, 0);
    if (r >= 0) return r;
    if (r == kOTFlowErr || r == kOTNoDataErr) return 0;
    if (r == kOTLookErr) { handle_look(); return net_state == PM_NET_UP ? 0 : -1; }
    return -1;
}

static long ot_recv(char *bytes, long max) {
    OTResult r;
    unsigned long flags = 0;
    if (!ep || net_state != PM_NET_UP) return -1;
    r = OTRcv(ep, bytes, (unsigned long)max, &flags);
    if (r > 0) return r;
    if (r == kOTNoDataErr || r == 0) return 0;
    if (r == kOTLookErr) { handle_look(); return net_state == PM_NET_UP ? 0 : -1; }
    return -1;
}

static void ot_close(void) {
    if (ep && net_state == PM_NET_UP) OTSndOrderlyDisconnect(ep);
    drop();
    net_state = PM_NET_DOWN;
}

const pm_transport pm_ot = { ot_open, ot_state, ot_send, ot_recv, ot_close };
