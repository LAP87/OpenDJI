/* A stand-in for libMediaRecorderClient.so: the real function behind the PLT.
 * Writes the clip path where the 0900 server does (param + 0x54). */
#include <stdint.h>
#include <string.h>

static int calls;
static const char *clip = "7.mov";

int media_recorder_get_param(void *handle, void *param)
{
    (void)handle;
    calls++;
    if (param) strcpy((char *)param + 0x54, clip);
    return 0;
}

int fake_calls(void) { return calls; }
