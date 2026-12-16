#include <conio.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <windows.h>

#include "../bridge/midi.h"
#include "../bridge/osc.h"
#include "../bridge/rack.h"
#include "../capture/capture.h"
#include "../core/clock.h"
#include "../core/log.h"
#include "../engine/engine.h"

//----------------------------------------------------------------------
typedef struct _APP_OPTIONS
{
    ENGINE_OPTIONS engine;
    char           host[0x40];
    char           rack[0x104];
    int            port;
    double         seconds;
    bool           osc;
    bool           list;
    bool           help;
} APP_OPTIONS, *PAPP_OPTIONS;
//----------------------------------------------------------------------
static const char* const APP_HOST  = "127.0.0.1";
static const char* const APP_SCORE = "sweetly.txt";

enum
{
    APP_PORT   = 0x1B58,
    APP_FRAME  = 0x10000,
    APP_STATUS = 0x1000
};

static volatile LONG gAppStop = 0x00;

static BOOL WINAPI ConsoleHandler(DWORD type)
{
    if (type == CTRL_C_EVENT || type == CTRL_CLOSE_EVENT || type == CTRL_BREAK_EVENT)
    {
        InterlockedExchange(&gAppStop, 0x01);
        return TRUE;
    }

    return FALSE;
}

static void Usage(void)
{
    printf("usage: netorch.exe [options]\n");
    printf("  --simulate              play simulated traffic instead of npcap capture\n");
    printf("  --midi <name|index>     extra midi output (vcv rack listens on osc 127.0.0.1:7001)\n");
    printf("  --midi none             disable the vcv rack link\n");
    printf("  --hear                  also play the built-in orchestra (default: vcv rack only)\n");
    printf("  --volume <0..1>         built-in orchestra volume (default 0.8)\n");
    printf("  --score <path>          score text file (default: sweetly.txt next to the exe)\n");
    printf("  --osc <host:port>       send frames to touchdesigner (default 127.0.0.1:7000)\n");
    printf("  --no-osc                do not send frames\n");
    printf("  --rack <path>           write the vcv rack patch and exit\n");
    printf("  --seconds <n>           stop after n seconds\n");
    printf("  --list                  list capture devices and midi outputs\n");
    printf("  --help                  show this help\n");
}

static bool HostParse(APP_OPTIONS* options, const char* text)
{
    const char* colon = strrchr(text, ':');

    if (colon == NULL)
    {
        Log("[app] osc target must be host:port");
        return false;
    }

    snprintf(options->host, sizeof(options->host), "%.*s", (int)(colon - text), text);
    options->port = atoi(colon + 0x01);
    return true;
}

static bool ArgumentParse(APP_OPTIONS* options, int argc, char** argv)
{
    EngineDefaults(&options->engine);
    snprintf(options->host, sizeof(options->host), "%s", APP_HOST);

    options->rack[0x00]   = 0x00;
    options->port         = APP_PORT;
    options->seconds      = 0.0;
    options->osc          = true;
    options->list         = false;
    options->help         = false;

    for (int i = 0x01; i < argc; i++)
    {
        const char* arg  = argv[i];
        const char* next = (i + 0x01 < argc) ? argv[i + 0x01] : NULL;

        if      (strcmp(arg, "--simulate") == 0x00) options->engine.simulate = true;
        else if (strcmp(arg, "--hear"    ) == 0x00) options->engine.audible  = true;
        else if (strcmp(arg, "--no-osc"  ) == 0x00) options->osc             = false;
        else if (strcmp(arg, "--list"    ) == 0x00) options->list            = true;
        else if (strcmp(arg, "--help"    ) == 0x00) options->help            = true;
        else if (next == NULL)
        {
            Log("[app] missing value for %s", arg);
            return false;
        }
        else if (strcmp(arg, "--midi"   ) == 0x00) snprintf(options->engine.midi,  sizeof(options->engine.midi ), "%s", argv[++i]);
        else if (strcmp(arg, "--score"  ) == 0x00) snprintf(options->engine.score, sizeof(options->engine.score), "%s", argv[++i]);
        else if (strcmp(arg, "--volume" ) == 0x00) options->engine.volume = (float)atof(argv[++i]);
        else if (strcmp(arg, "--seconds") == 0x00) options->seconds       = atof(argv[++i]);
        else if (strcmp(arg, "--osc"    ) == 0x00)
        {
            if (HostParse(options, argv[++i]) == false)
                return false;
        }
        else if (strcmp(arg, "--rack") == 0x00)
        {
            snprintf(options->rack, sizeof(options->rack), "%s", argv[++i]);
        }
        else
        {
            Log("[app] unknown option: %s", arg);
            return false;
        }
    }

    return true;
}

static void DefaultPath(char* target, size_t size, const char* name)
{
    char folder[MAX_PATH];

    if (target[0x00] != 0x00)
        return;

    const DWORD length = GetModuleFileNameA(NULL, folder, sizeof(folder));
    if (length == 0x00 || length >= sizeof(folder))
        return;

    char* slash = strrchr(folder, '\\');
    if (slash != NULL)
        *slash = 0x00;

    snprintf(target, size, "%s\\%s", folder, name);

    if (GetFileAttributesA(target) == INVALID_FILE_ATTRIBUTES)
        target[0x00] = 0x00;
}

static void List(void)
{
    char text[APP_STATUS];

    printf("capture devices:\n");
    if (CaptureList(text, sizeof(text)) <= 0x00)
        printf("  (none, npcap missing or not permitted)\n");
    else
        printf("%s", text);

    printf("midi outputs:\n");
    if (MidiList(text, sizeof(text)) <= 0x00)
        printf("  (none, install loopMIDI and create a port)\n");
    else
        printf("%s", text);
}

static void ConsolePrepare(void)
{
    HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD  mode   = 0x00;

    if (GetConsoleMode(output, &mode))
        SetConsoleMode(output, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);

    SetConsoleCtrlHandler(ConsoleHandler, TRUE);
}

static int Run(const APP_OPTIONS* options)
{
    static char frame[APP_FRAME];
    char        status[APP_STATUS];
    OSC         osc;
    double      shown = 0.0;

    if (EngineStart(&options->engine) == false)
    {
        Log("[app] engine failed to start");
        return EXIT_FAILURE;
    }

    if (options->osc && OscInit(&osc, options->host, options->port) == false)
        Log("[app] osc disabled");

    const double start = ClockNow();

    while (gAppStop == 0x00)
    {
        Sleep(0x21);

        const double now = ClockNow();

        if (options->osc)
        {
            const int length = EngineFrame(frame, sizeof(frame));
            if (length > 0x00)
                OscSendText(&osc, "/netorch/frame", frame);
        }

        if (now - shown >= 0.25)
        {
            shown = now;
            EngineStatus(status, sizeof(status));
            fputs("\x1b[H", stdout);
            for (char* line = status; *line != 0x00; line++)
            {
                if (*line == '\n')
                    fputs("\x1b[K", stdout);

                fputc(*line, stdout);
            }

            fputs("\x1b[K\n press q or ctrl+c to stop\x1b[K\x1b[J", stdout);
            fflush(stdout);
        }

        if (_kbhit() && (_getch() | 0x20) == 'q')
            break;

        if (options->seconds > 0.0 && now - start >= options->seconds)
            break;
    }

    if (options->osc)
        OscFree(&osc);

    EngineStop();
    return EXIT_SUCCESS;
}
//----------------------------------------------------------------------
int main(int argc, char** argv)
{
    APP_OPTIONS options;

    if (ArgumentParse(&options, argc, argv) == false)
    {
        Usage();
        return EXIT_FAILURE;
    }

    if (options.help)
    {
        Usage();
        return EXIT_SUCCESS;
    }

    if (options.list)
    {
        List();
        return EXIT_SUCCESS;
    }

    if (options.rack[0x00] != 0x00)
        return RackExport(options.rack) ? EXIT_SUCCESS : EXIT_FAILURE;

    DefaultPath(options.engine.score, sizeof(options.engine.score), APP_SCORE);
    snprintf(options.engine.song, sizeof(options.engine.song), "none");

    ConsolePrepare();
    return Run(&options);
}