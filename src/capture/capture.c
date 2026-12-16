#include "capture.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <winsock2.h>
#include <ws2tcpip.h>

#include "../core/clock.h"
#include "../core/log.h"
#include "../core/section.h"
#include "packet.h"

//----------------------------------------------------------------------
typedef struct _PCAP_ADDRESS
{
    struct _PCAP_ADDRESS* next;
    struct sockaddr*      addr;
    struct sockaddr*      netmask;
    struct sockaddr*      broadaddr;
    struct sockaddr*      dstaddr;
} PCAP_ADDRESS, *PPCAP_ADDRESS;

typedef struct _PCAP_DEVICE
{
    struct _PCAP_DEVICE* next;
    char*                name;
    char*                description;
    PCAP_ADDRESS*        addresses;
    uint32_t             flags;
} PCAP_DEVICE, *PPCAP_DEVICE;

typedef struct _PCAP_HEADER
{
    long     seconds;
    long     micros;
    uint32_t caplen;
    uint32_t len;
} PCAP_HEADER, *PPCAP_HEADER;
//----------------------------------------------------------------------
typedef int   (*PCAP_FINDALLDEVS)(PCAP_DEVICE** devices, char* error);
typedef void  (*PCAP_FREEALLDEVS)(PCAP_DEVICE* devices);
typedef void* (*PCAP_OPEN_LIVE  )(const char* device, int snaplen, int promisc, int timeout, char* error);
typedef int   (*PCAP_NEXT_EX    )(void* handle, PCAP_HEADER** header, const uint8_t** data);
typedef void  (*PCAP_CLOSE      )(void* handle);
typedef int   (*PCAP_DATALINK   )(void* handle);
//----------------------------------------------------------------------
static const char* const CAPTURE_LIBRARY = "C:\\Windows\\System32\\Npcap\\wpcap.dll";
static const double      SIMULATE_RATES[PROTOCOL_COUNT] = { 80.0, 70.0, 30.0, 60.0, 12.0, 6.0,  4.0,  3.0,  2.0,  1.0,  3.0,  0.5,  0.3,  15.0, 4.0,  2.0  };
static const double      SIMULATE_SPEED[PROTOCOL_COUNT] = { 0.11, 0.07, 0.09, 0.13, 0.05, 0.08, 0.15, 0.06, 0.10, 0.12, 0.14, 0.04, 0.09, 0.07, 0.12, 0.05 };

enum
{
    CAPTURE_SNAPLEN   = 0x00000080,
    CAPTURE_TIMEOUT   = 0x00000032,
    CAPTURE_ERROR     = 0x00000100,
    SIMULATE_LOCAL    = 0xC0A80A02,
    SIMULATE_HOSTS    = 0x0000000C,
    SIMULATE_INTERVAL = 0x0000000A
};

static PCAP_FINDALLDEVS gPcapFindAll = NULL;
static PCAP_FREEALLDEVS gPcapFreeAll = NULL;
static PCAP_OPEN_LIVE   gPcapOpen    = NULL;
static PCAP_NEXT_EX     gPcapNext    = NULL;
static PCAP_CLOSE       gPcapClose   = NULL;
static PCAP_DATALINK    gPcapLink    = NULL;
//----------------------------------------------------------------------
static HMODULE LibraryLoad(void)
{
    HMODULE library = LoadLibraryExA(CAPTURE_LIBRARY, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);

    if (library == NULL)
    {
        Log("[capture] npcap wpcap.dll not found");
        return NULL;
    }

    gPcapFindAll = (PCAP_FINDALLDEVS)GetProcAddress(library, "pcap_findalldevs");
    gPcapFreeAll = (PCAP_FREEALLDEVS)GetProcAddress(library, "pcap_freealldevs");
    gPcapOpen    = (PCAP_OPEN_LIVE  )GetProcAddress(library, "pcap_open_live"  );
    gPcapNext    = (PCAP_NEXT_EX    )GetProcAddress(library, "pcap_next_ex"    );
    gPcapClose   = (PCAP_CLOSE      )GetProcAddress(library, "pcap_close"      );
    gPcapLink    = (PCAP_DATALINK   )GetProcAddress(library, "pcap_datalink"   );

    if (gPcapFindAll == NULL
     || gPcapFreeAll == NULL
     || gPcapOpen    == NULL
     || gPcapNext    == NULL
     || gPcapClose   == NULL
     || gPcapLink    == NULL)
    {
        Log("[capture] npcap exports missing");
        FreeLibrary(library);
        return NULL;
    }

    return library;
}

static void LocalAdd(CAPTURE* capture, uint32_t address)
{
    if (capture->local_count >= CAPTURE_MAXIMUM_LOCALS)
        return;

    capture->locals[capture->local_count] = address;
    capture->local_count++;
}

static bool LocalHas(const CAPTURE* capture, uint32_t address)
{
    for (int i = 0x00; i < capture->local_count; i++)
    {
        if (capture->locals[i] == address)
            return true;
    }

    return false;
}

static void LocalCollect(CAPTURE* capture, const PCAP_DEVICE* device)
{
    for (const PCAP_ADDRESS* entry = device->addresses; entry != NULL; entry = entry->next)
    {
        if (entry->addr == NULL)
            continue;

        if (entry->addr->sa_family == AF_INET)
        {
            const struct sockaddr_in* inet = (const struct sockaddr_in*)entry->addr;
            LocalAdd(capture, PacketLong((const uint8_t*)&inet->sin_addr));
        }
        else if (entry->addr->sa_family == AF_INET6)
        {
            const struct sockaddr_in6* inet = (const struct sockaddr_in6*)entry->addr;
            LocalAdd(capture, PacketHash((const uint8_t*)&inet->sin6_addr, 0x10));
        }
    }
}
//----------------------------------------------------------------------
static DWORD WINAPI DeviceThread(LPVOID context)
{
    CAPTURE_DEVICE* device  = (CAPTURE_DEVICE*)context;
    CAPTURE*        capture = device->owner;

    while (capture->running != 0x00)
    {
        PCAP_HEADER*   header = NULL;
        const uint8_t* data   = NULL;
        PACKET_EVENT   event;

        const int result = gPcapNext(device->handle, &header, &data);
        if (result == 0x00)
            continue;

        if (result < 0x00)
        {
            Log("[capture] device read stopped: %s", device->name);
            break;
        }

        if (PacketClassify(data, header->caplen, device->link, &event) == false)
            continue;

        event.length   = header->len;
        event.outbound = LocalHas(capture, event.source);
        QueuePush(capture->queue, &event);
    }

    return 0x00;
}

static DWORD WINAPI SimulatorThread(LPVOID context)
{
    CAPTURE*     capture = (CAPTURE*)context;
    uint32_t     seed    = GetTickCount() | 0x01;
    const double start   = ClockNow();
    double       carry[PROTOCOL_COUNT];

    memset(carry, 0x00, sizeof(carry));

    while (capture->running != 0x00)
    {
        const double time = ClockNow() - start;

        for (int s = 0x00; s < PROTOCOL_COUNT; s++)
        {
            const double wave  = sin(time * SIMULATE_SPEED[s] + (double)s * 1.7);
            const double swell = (wave > 0.0) ? pow(wave, 1.5) : 0.0;
            const double burst = (ClockUniform(&seed) < 0.002f) ? 25.0 : 0.0;
            const double rate  = SIMULATE_RATES[s] * (0.08 + 1.4 * swell) + burst * SIMULATE_RATES[s];

            carry[s] += rate * (double)SIMULATE_INTERVAL / 1000.0;

            while (carry[s] >= 1.0)
            {
                PACKET_EVENT event;
                const uint32_t host = 0x5DB8D800 + (uint32_t)s * 0x100 + (ClockRandom(&seed) % SIMULATE_HOSTS);

                memset(&event, 0x00, sizeof(event));
                event.protocol = s;
                event.section  = ProtocolSection(s);
                event.outbound = ClockUniform(&seed) < 0.45f;
                event.source   = event.outbound ? SIMULATE_LOCAL : host;
                event.target   = event.outbound ? host : SIMULATE_LOCAL;
                event.length   = 0x40 + (ClockRandom(&seed) % 0x5A0);

                QueuePush(capture->queue, &event);
                carry[s] -= 1.0;
            }
        }

        Sleep(SIMULATE_INTERVAL);
    }

    return 0x00;
}
//----------------------------------------------------------------------
static bool SimulatorStart(CAPTURE* capture)
{
    capture->simulated = true;
    capture->simulator = CreateThread(NULL, 0x00, SimulatorThread, capture, 0x00, NULL);
    if (capture->simulator == NULL)
    {
        Log("[capture] failed to start simulator");
        return false;
    }

    Log("[capture] simulated traffic");
    return true;
}

static int DeviceOpenAll(CAPTURE* capture)
{
    PCAP_DEVICE* devices = NULL;
    char         error[CAPTURE_ERROR];

    if (gPcapFindAll(&devices, error) != 0x00)
    {
        Log("[capture] device list failed: %s", error);
        return 0x00;
    }

    for (PCAP_DEVICE* device = devices; device != NULL; device = device->next)
    {
        LocalCollect(capture, device);
    }

    for (PCAP_DEVICE* device = devices; device != NULL && capture->device_count < CAPTURE_MAXIMUM_DEVICES; device = device->next)
    {
        void* handle = gPcapOpen(device->name, CAPTURE_SNAPLEN, 0x01, CAPTURE_TIMEOUT, error);
        if (handle == NULL)
            continue;

        CAPTURE_DEVICE* slot = &capture->devices[capture->device_count];

        slot->owner  = capture;
        slot->handle = handle;
        slot->link   = gPcapLink(handle);
        slot->thread = NULL;
        snprintf(slot->name, sizeof(slot->name), "%s", (device->description != NULL) ? device->description : device->name);

        capture->device_count++;
    }

    gPcapFreeAll(devices);
    return capture->device_count;
}

bool CaptureInit(CAPTURE* capture, PACKET_QUEUE* queue, bool simulate)
{
    memset(capture, 0x00, sizeof(CAPTURE));

    capture->library      = NULL;
    capture->queue        = queue;
    capture->device_count = 0x00;
    capture->local_count  = 0x00;
    capture->simulator    = NULL;
    capture->running      = 0x01;
    capture->simulated    = false;

    if (simulate)
        return SimulatorStart(capture);

    capture->library = LibraryLoad();
    if (capture->library == NULL)
        return SimulatorStart(capture);

    if (DeviceOpenAll(capture) <= 0x00)
    {
        Log("[capture] no device could be opened");
        return SimulatorStart(capture);
    }

    for (int i = 0x00; i < capture->device_count; i++)
    {
        CAPTURE_DEVICE* device = &capture->devices[i];

        device->thread = CreateThread(NULL, 0x00, DeviceThread, device, 0x00, NULL);
        if (device->thread == NULL)
            Log("[capture] failed to start device thread: %s", device->name);
    }

    Log("[capture] listening on %d devices", capture->device_count);
    return true;
}

void CaptureFree(CAPTURE* capture)
{
    InterlockedExchange(&capture->running, 0x00);

    if (capture->simulator != NULL)
    {
        WaitForSingleObject(capture->simulator, INFINITE);
        CloseHandle(capture->simulator);
        capture->simulator = NULL;
    }

    for (int i = 0x00; i < capture->device_count; i++)
    {
        CAPTURE_DEVICE* device = &capture->devices[i];

        if (device->thread != NULL)
        {
            WaitForSingleObject(device->thread, INFINITE);
            CloseHandle(device->thread);
        }

        gPcapClose(device->handle);
    }

    capture->device_count = 0x00;

    if (capture->library != NULL)
    {
        FreeLibrary(capture->library);
        capture->library = NULL;
    }
}

int CaptureList(char* buffer, size_t size)
{
    PCAP_DEVICE* devices = NULL;
    char         error[CAPTURE_ERROR];
    size_t       used    = 0x00;
    int          count   = 0x00;

    buffer[0x00] = 0x00;

    HMODULE library = LibraryLoad();
    if (library == NULL)
        return 0x00;

    if (gPcapFindAll(&devices, error) != 0x00)
    {
        Log("[capture] device list failed: %s", error);
        FreeLibrary(library);
        return 0x00;
    }

    for (PCAP_DEVICE* device = devices; device != NULL && used < size; device = device->next)
    {
        used += (size_t)snprintf(buffer + used, size - used, "  [%d] %s\n", count, (device->description != NULL) ? device->description : device->name);
        count++;
    }

    gPcapFreeAll(devices);
    FreeLibrary(library);
    return count;
}