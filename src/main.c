//
// Simple sender.c program for UDP
//
// Adapted from:
// http://ntrg.cs.tcd.ie/undergrad/4ba2/multicast/antony/example.html
//
// Changes:
// * Compiles for Windows as well as Linux
// * Takes the port and group on the command line
//
// Note that what this program does should be equivalent to NETCAT:
//
//     echo "Hello World" | nc -u 239.255.255.250 1900

#ifdef _WIN32
    #include <Winsock2.h> // before Windows.h, else Winsock 1 conflict
    #include <Ws2tcpip.h> // needed for ip_mreq definition for multicast
    #include <Windows.h>
#else
    #include <sys/types.h>
    #include <sys/socket.h>
    #include <netinet/in.h>
    #include <arpa/inet.h>
    #include <unistd.h> // for sleep()
    #include <time.h>
#endif

#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>

#include "struct.h"

typedef int scaled_t;

typedef enum {
    MCBS_SUBCMD_NONE,
    MCBS_SUBCMD_LOCK_INTO_POS, /*< turn OFF remote control of axis and slew into provided position
                                   basically locking the gimbal into the desired position */
    MCBS_SUBCMD_UNLOCK_TO_POS, /*< turn ON remote control of axis and slew into provided position
                                   basically "restoring" its original position and give back control
                                   to the operator */
    MCBS_SUBCMD_MAX,
    MCBS_FORCE_8BIT = 0xFF  // force enum to be 1 byte
} mcbs_subCmds_t;

static const char mcbs_subcmd_lock_into_pos_format[] = "!Bii"; // format string for struct to pack and unpack the package
static const char mcbs_subcmd_unlock_to_pos_format[] = "!Bii"; // format string for struct to pack and unpack the package

void printMsg(const uint8_t *const msg)
{
    printf("%x\n", msg[0]);
    printf("%x %x %x %x\n", msg[1], msg[2], msg[3], msg[4]);
    printf("%x %x %x %x\n", msg[5], msg[6], msg[7], msg[8]);
}

// packed so we can use struct.h
typedef struct {
    uint8_t subCmd;
    scaled_t azimuth;
    scaled_t elevation;
} mcbs_subCmdStructure_t;

int main(int argc, char *argv[])
{
    uint8_t buffer[100];

    mcbs_subCmdStructure_t subMsg = { .subCmd = MCBS_SUBCMD_LOCK_INTO_POS,
                                        .azimuth = 0xff112233,
                                        .elevation = 0x99887766};
    printMsg(buffer);

    printf("size:%i\n", sizeof(mcbs_subCmdStructure_t));

    int retVal = pack(mcbs_subcmd_lock_into_pos_format,
                  buffer,
                  sizeof(mcbs_subCmdStructure_t),
                  3,
                  &subMsg.subCmd,
                  &subMsg.azimuth,
                  &subMsg.elevation);
                  // subMsg.subCmd,
                  // subMsg.azimuth,
                  // subMsg.elevation);
    printMsg(buffer);

    return 0;
}
