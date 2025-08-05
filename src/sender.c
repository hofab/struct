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

const bool IF_CRC = false;

typedef struct {
    uint32_t crc32;
} rpdsFooter_t;

typedef int scaled_t;

typedef enum __attribute__((packed)) {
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

// packed so we can use struct.h
typedef struct __attribute__((packed)) {
    uint8_t subCmd;
    scaled_t azimuth;
    scaled_t elevation;
} mcbs_subCmdStructure_t;





typedef struct {
    uint64_t timestamp;           /**< ms [0, 2^64 = 1] */
    double latitude;              /**< degrees [-90.0, 89.999999916] */
    double longitude;             /**< degrees [-180.0, 179.99999992] */
    double mslAltitude;           /**< ft [-2,097,152.0, 2,097,151.99902344] */
    double haeAltitude;           /**< ft [-2,097,152.0, 2,097,151.99902344] */
    double northSpeed;            /**< ft/s [-8,192.0, 8,191.99999619] */
    double eastSpeed;             /**< ft/s [-8,192.0, 8,191.99999619] */
    double downSpeed;             /**< ft/s [-8,192.0, 8,191.99999619] */
    double northAcceleration;     /**< ft/s^2 [-1,024.0, 1,023.96875] */
    double eastAcceleration;      /**< ft/s^2 [-1,024.0, 1,023.96875] */

    double downAcceleration;      /**< ft/s^2 [-1,024.0, 1,023.96875] */
    double pitchAngle;            /**< degrees [-90.0, 89.999999916] */
    double rollAngle;             /**< degrees [-180.0, 179.99450684] */
    double yawRate;               /**< degrees/s [-720.0, 719.97802734] */
    double pitchRate;             /**< degrees/s [-720.0, 719.97802734] */
    double rollRate;              /**< degrees/s [-720.0, 719.97802734] */
    double trueHeading;           /**< degrees [0, 359.9945] */
    double magneticHeading;       /**< degrees [0, 359.9945] */
    double stdDeviationLatitude;  /**< feet [0, 23275.853] */

    double stdDeviationLongitude; /**< feet [0, 23275.853] */
    double stdDeviationAltitude;  /**< feet [0, 23275.853] */
    double stdDeviationHeading;   /**< degrees [0, 180] */
    double stdDeviationPitch;     /**< degrees [0, 180] */
    double stdDeviationRoll;      /**< degrees [0, 180] */
    double stdDeviationNorthSpeed;/**< ft/s [0, 13.123] */
    double stdDeviationEastSpeed; /**< ft/s [0, 13.123] */
    double stdDeviationDownSpeed; /**< ft/s [0, 13.123] */
    uint64_t UTC;                 /**< ms -> look at ICD */
    double xAxisLeverArm;         /**< inches TBD */

    double yAxisLeverArm;         /**< inches TBD */
    double zAxisLeverArm;         /**< inches TBD */
    int16_t UtcOffset;            /**< seconds */
    uint8_t operatingEnvironment; /**< enum 0=unknown/1=ground/2=air */
    uint8_t chosenEgi;            /**< enum */
    uint8_t navigationQuality;    /**< enum */
} rpdsPositionReport_t;

typedef struct {
    uint16_t sync;      /**< Sync Bytes: Value is 0x47AB */
    uint16_t version;   /**< Enumeration: RPDS_REV_A */
    uint32_t cmdId;     /**< Message Type Identifier: in [1,14] */
    uint32_t data_size; /**< Data size in bytes. [0,2^32) */
    uint32_t crc32;     /**< Header Checksum: CRC32 */
} rpdsHeader_t;

const char HEADER_FORMAT[]         = "!HHIII";
const size_t NUM_HEADER_VARIABLES  = 5;
const size_t HEADER_LENGTH_IN_BYTE = 16;
/* includes crc32 */
const size_t POSITION_REPORT_MSG_LENGTH = 265;

static int rpdsExtractHeader(const uint8_t *const dataPtr, const size_t headerLength, rpdsHeader_t *const headerPtr)
{
    int retVal = 0;
    if (!dataPtr || !headerLength || !headerPtr) {
        retVal = -1;
    }

    retVal = unpack(HEADER_FORMAT, dataPtr, headerLength, NUM_HEADER_VARIABLES, &headerPtr->sync, &headerPtr->version,
                    &headerPtr->cmdId, &headerPtr->data_size, &headerPtr->crc32);
    return retVal;
}

const unsigned HEADER_LENGTH = 16;
const unsigned CRC_LENGTH    = 4;
const size_t RPDS_SIZE       = 281;

static rpdsHeader_t msgHeader       = {.sync = 0x47AB, .version = 2, .cmdId = 1, .data_size = 265, .crc32 = 0};
rpdsPositionReport_t positionReportMsg = {0};
rpdsFooter_t msgFooter = {.crc32 = 0};

static int logTheRawMsgData(const uint8_t *const msgBuffer, const size_t msgLength)
{
    printf("%x %x\n", msgBuffer[0], msgBuffer[1]);
    printf("%x %x\n", msgBuffer[2], msgBuffer[3]);
    printf("%x %x %x %x\n", msgBuffer[4], msgBuffer[5], msgBuffer[6], msgBuffer[7]);
    printf("%x %x %x %x\n", msgBuffer[8], msgBuffer[9], msgBuffer[10], msgBuffer[11]);
    printf("%x %x %x %x\n", msgBuffer[12], msgBuffer[13], msgBuffer[14], msgBuffer[15]);

    return EXIT_SUCCESS;
}

static void addFakeAidingInformation(rpdsPositionReport_t *const positionReportMsg)
{
    /* add lat,long,alt from Shauns code */
    /* timetag needs to be renewd every time */
    /* standard deviaton should be between 0 and 3 ? */
    struct timespec spec;

    clock_gettime(CLOCK_REALTIME, &spec);

    positionReportMsg->timestamp = (spec.tv_sec *1000 + (spec.tv_nsec / 1000));

    positionReportMsg->latitude    = 43.1952f;
    positionReportMsg->longitude   = -79.5033f;
    positionReportMsg->haeAltitude = 1000.0f;

    positionReportMsg->stdDeviationLatitude  = (double) (rand() % 10) / 10000;
    positionReportMsg->stdDeviationLongitude = (double) (rand() % 10) / 10000;
    positionReportMsg->stdDeviationAltitude   = (double) (rand() % 10) / 10000;

    /* pitch, yaw, heading */
    /* what about the pitch angles? */
    positionReportMsg->trueHeading = 0; /* true north */
    /* between 0 and 0.9 degree */
    positionReportMsg->pitchAngle  = (double) (rand() % 10) / 10;
    positionReportMsg->rollAngle   = (double) (rand() % 10) / 10;

    /* std deviation 0.0 - 0.09 */
    positionReportMsg->stdDeviationPitch   = (double) (rand() % 10) / 100;
    positionReportMsg->stdDeviationRoll    = (double) (rand() % 10) / 100;
    positionReportMsg->stdDeviationHeading = (double) (rand() % 10) / 100;

    /* north / east / down speed */
    /* 100km/h = 91.13444 ft/s */
    /* in m/s */
    positionReportMsg->northSpeed = 91.1344f;
    positionReportMsg->eastSpeed  = 91.1344f / 20.0f;
    positionReportMsg->downSpeed  = 91.1344f / 100.0f;

    positionReportMsg->stdDeviationNorthSpeed    = (double) (rand() % 10) / 1000;
    positionReportMsg->stdDeviationEastSpeed     = (double) (rand() % 10) / 1000;
    positionReportMsg->stdDeviationDownSpeed     = (double) (rand() % 10) / 1000;

    printf("---------------- Timetag: %lu ---------------\n", positionReportMsg->timestamp);
    printf("lat: %0.4f+%0.4f long: %0.4f+-%0.4f alt: %0.4f+-%0.4f \n", positionReportMsg->latitude,
           positionReportMsg->stdDeviationLatitude, positionReportMsg->longitude, positionReportMsg->stdDeviationLongitude,
           positionReportMsg->haeAltitude, positionReportMsg->stdDeviationAltitude);
    printf("heading: %0.3f+-%0.2f pitch: %0.3f+-%0.2f roll: %0.3f+-%0.2f\n", positionReportMsg->trueHeading,
           positionReportMsg->stdDeviationHeading, positionReportMsg->pitchAngle, positionReportMsg->stdDeviationPitch,
           positionReportMsg->rollAngle, positionReportMsg->stdDeviationRoll);
    printf("northSpeed: %0.3f+-%0.3f eastSpeed: %0.3f+-%0.3f downSpeed: %0.3f+-%0.3f\n\n", positionReportMsg->northSpeed,
           positionReportMsg->stdDeviationNorthSpeed, positionReportMsg->eastSpeed, positionReportMsg->stdDeviationEastSpeed,
           positionReportMsg->downSpeed, positionReportMsg->stdDeviationDownSpeed);
}

static void printAllHeaderCrc(const uint8_t *const buffer, rpdsHeader_t *const msgHeader)
{
    uint32_t crc32 = 0;
    int retVal     = 0;
    pack(HEADER_FORMAT,
         (void *)buffer,
         HEADER_LENGTH_IN_BYTE,
         NUM_HEADER_VARIABLES,
         &msgHeader->sync,
         &msgHeader->version,
         &msgHeader->cmdId,
         &msgHeader->data_size,
         &msgHeader->crc32);

    logTheRawMsgData(buffer, HEADER_LENGTH_IN_BYTE);
    // print crc32 - 12 bytes
    calcCrc32(&buffer[0], (HEADER_LENGTH_IN_BYTE - CRC_LENGTH), &crc32);
    printf("crc32-12: %x\n", crc32);
    // print crc32c - 12 bytes
    /* crc32 = 0xc8918066; */
    crc32 = 0;
    printf("crc32c-12: %x\n", calculate_crc32c(crc32, &buffer[0], (HEADER_LENGTH_IN_BYTE - CRC_LENGTH)));
    // print crc32 - 16 bytes
    calcCrc32(&buffer[0], (HEADER_LENGTH_IN_BYTE), &crc32);
    printf("crc32-16: %x\n", crc32);
    // print crc32c - 16 bytes
    crc32 = 0;
    printf("crc32c-16: %x\n", calculate_crc32c(crc32, &buffer[0], (HEADER_LENGTH_IN_BYTE)));
}

static int packHeader(const uint8_t *const buffer)
{

    static rpdsHeader_t msgHeader       = {.sync = 0x47AB, .version = 2, .cmdId = 1, .data_size = 265, .crc32 = 0};

    int retVal = 0;
    pack(HEADER_FORMAT,
         (void *)buffer,
         HEADER_LENGTH_IN_BYTE,
         NUM_HEADER_VARIABLES,
         msgHeader.sync,
         msgHeader.version,
         msgHeader.cmdId,
         msgHeader.data_size,
         msgHeader.crc32);

    uint32_t vcrc32 = 0;

    if(IF_CRC) {
        calcCrc32(&buffer[0], (HEADER_LENGTH_IN_BYTE - CRC_LENGTH), &vcrc32);
    }
    else {
//      vcrc32 = calculateCrc32c(&buffer[0], (HEADER_LENGTH_IN_BYTE - CRC_LENGTH));
        for (unsigned i = 0; i < (HEADER_LENGTH_IN_BYTE - CRC_LENGTH); vcrc32 += buffer[i], i++);
    }
    vcrc32 = htonl(vcrc32);

    memcpy((void *)&buffer[HEADER_LENGTH-CRC_LENGTH], &vcrc32, sizeof(vcrc32));

    return retVal;
}
static int unpackData(uint8_t *const buffer, rpdsFooter_t *const msgFooter, rpdsPositionReport_t *const positionReportMsg)
{
    const size_t msgLength                   = 261;
    const size_t NUM_POSITION_REPORT_VAR     = 37;
    static const char positionReportFormat[] = "!QdddddddddddddddddddddddddddQdddhBBBI";
    const size_t packLength                = msgLength + sizeof(rpdsFooter_t);
    int retVal                               = EXIT_SUCCESS;

    retVal = unpack(positionReportFormat,
                  buffer,
                  packLength,
                  NUM_POSITION_REPORT_VAR,
                  &positionReportMsg->timestamp,
                  &positionReportMsg->latitude,
                  &positionReportMsg->longitude,
                  &positionReportMsg->mslAltitude,
                  &positionReportMsg->haeAltitude,

                  &positionReportMsg->northSpeed,
                  &positionReportMsg->eastSpeed,
                  &positionReportMsg->downSpeed,
                  &positionReportMsg->northAcceleration,
                  &positionReportMsg->eastAcceleration,

                  &positionReportMsg->downAcceleration,
                  &positionReportMsg->pitchAngle,
                  &positionReportMsg->rollAngle,
                  &positionReportMsg->yawRate,
                  &positionReportMsg->pitchRate,

                  &positionReportMsg->rollRate,
                  &positionReportMsg->trueHeading,
                  &positionReportMsg->magneticHeading,
                  &positionReportMsg->stdDeviationLatitude,

                  &positionReportMsg->stdDeviationLongitude,
                  &positionReportMsg->stdDeviationAltitude,
                  &positionReportMsg->stdDeviationHeading,
                  &positionReportMsg->stdDeviationPitch,
                  &positionReportMsg->stdDeviationRoll,

                  &positionReportMsg->stdDeviationNorthSpeed,
                  &positionReportMsg->stdDeviationEastSpeed,
                  &positionReportMsg->stdDeviationDownSpeed,
                  &positionReportMsg->UTC,
                  &positionReportMsg->xAxisLeverArm,

                  &positionReportMsg->yAxisLeverArm,
                  &positionReportMsg->zAxisLeverArm,
                  &positionReportMsg->UtcOffset,
                  &positionReportMsg->operatingEnvironment,
                  &positionReportMsg->chosenEgi,

                  &positionReportMsg->navigationQuality,
                  &msgFooter->crc32);

    return retVal;
}

static int packData(uint8_t *const buffer, rpdsFooter_t *const msgFooter, rpdsPositionReport_t *const positionReportMsg)
{
    const size_t msgLength                   = 261;
    const size_t NUM_POSITION_REPORT_VAR     = 37;
    static const char positionReportFormat[] = "!QdddddddddddddddddddddddddddQdddhBBBI";
    const size_t packLength                = msgLength + sizeof(rpdsFooter_t);
    int retVal                               = EXIT_SUCCESS;
    uint32_t vcrc32                          = 0;

    addFakeAidingInformation(positionReportMsg);

    retVal = pack(positionReportFormat,
                  buffer,
                  packLength,
                  NUM_POSITION_REPORT_VAR,
                  &positionReportMsg->timestamp,
                  &positionReportMsg->latitude,
                  &positionReportMsg->longitude,
                  &positionReportMsg->mslAltitude,
                  &positionReportMsg->haeAltitude,

                  &positionReportMsg->northSpeed,
                  &positionReportMsg->eastSpeed,
                  &positionReportMsg->downSpeed,
                  &positionReportMsg->northAcceleration,
                  &positionReportMsg->eastAcceleration,

                  &positionReportMsg->downAcceleration,
                  &positionReportMsg->pitchAngle,
                  &positionReportMsg->rollAngle,
                  &positionReportMsg->yawRate,
                  &positionReportMsg->pitchRate,

                  &positionReportMsg->rollRate,
                  &positionReportMsg->trueHeading,
                  &positionReportMsg->magneticHeading,
                  &positionReportMsg->stdDeviationLatitude,

                  &positionReportMsg->stdDeviationLongitude,
                  &positionReportMsg->stdDeviationAltitude,
                  &positionReportMsg->stdDeviationHeading,
                  &positionReportMsg->stdDeviationPitch,
                  &positionReportMsg->stdDeviationRoll,

                  &positionReportMsg->stdDeviationNorthSpeed,
                  &positionReportMsg->stdDeviationEastSpeed,
                  &positionReportMsg->stdDeviationDownSpeed,
                  &positionReportMsg->UTC,
                  &positionReportMsg->xAxisLeverArm,

                  &positionReportMsg->yAxisLeverArm,
                  &positionReportMsg->zAxisLeverArm,
                  &positionReportMsg->UtcOffset,
                  &positionReportMsg->operatingEnvironment,
                  &positionReportMsg->chosenEgi,

                  &positionReportMsg->navigationQuality,
                  &msgFooter->crc32);

    if(IF_CRC) {
        calcCrc32(&buffer[0], (RPDS_SIZE - HEADER_LENGTH_IN_BYTE - CRC_LENGTH), &vcrc32);
    }
    else {
//      vcrc32 = calculateCrc32c(&buffer[0], (RPDS_SIZE - HEADER_LENGTH_IN_BYTE - CRC_LENGTH));
        for (unsigned i = 0; i < (RPDS_SIZE - HEADER_LENGTH_IN_BYTE - CRC_LENGTH); vcrc32 += buffer[i], i++);
    }
    vcrc32 = htonl(vcrc32);

    memcpy(&buffer[RPDS_SIZE - HEADER_LENGTH_IN_BYTE - CRC_LENGTH], &vcrc32, sizeof(vcrc32));

    return retVal;
}

int main(int argc, char *argv[])
{
    uint8_t buffer[RPDS_SIZE];

    mcbs_subCmdStructure_t subMsg = { .subCmd = MCBS_SUBCMD_LOCK_INTO_POS,
                                        .azimuth = 0xff,
                                        .elevation = 0x11};


    int retVal = pack(mcbs_subcmd_lock_into_pos_format,
                  buffer,
                  sizeof(mcbs_subCmdStructure_t),
                  3,
                  &subMsg.subCmd,
                  &subMsg.azimuth,
                  &subMsg.elevation);

    return 0;

    if (argc != 3) {
       printf("Command line args should be multicast group and port\n");
       printf("(e.g. for SSDP, `sender 239.255.255.250 1900`)\n");
       return 1;
    }

    char* group = argv[1]; // e.g. 239.255.255.250 for SSDP
    int port = atoi(argv[2]); // 0 if error, which is an invalid port

    // !!! If test requires, make these configurable via args
    const int delay_secs = 1;

#ifdef _WIN32
    //
    // Initialize Windows Socket API with given VERSION.
    //
    WSADATA wsaData;
    if (WSAStartup(0x0101, &wsaData)) {
        perror("WSAStartup");
        return 1;
    }
#endif

    // create what looks like an ordinary UDP socket
    //
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        perror("socket");
        return 1;
    }

    // set up destination address
    //
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = inet_addr(group);
    addr.sin_port = htons(port);
    u_int yes = 1;
    setsockopt(fd, IPPROTO_IP, IP_MULTICAST_LOOP, &yes, sizeof(yes));

      // now just sendto() our destination!
    //
    printAllHeaderCrc(buffer, &msgHeader);

    while (1) {
        packHeader(buffer);
        packData(&buffer[HEADER_LENGTH_IN_BYTE], &msgFooter, &positionReportMsg);

        int nbytes = sendto(
            fd,
            buffer,
            sizeof(buffer),
            0,
            (struct sockaddr*) &addr,
            sizeof(addr)
        );
        if (nbytes < 0) {
            perror("sendto");
            return 1;
        }

     #ifdef _WIN32
          Sleep(delay_secs * 1000); // Windows Sleep is milliseconds
     #else
          sleep(delay_secs); // Unix sleep is seconds
     #endif
     }

#ifdef _WIN32
    //
    // Program never actually gets here due to infinite loop that has to be
    // canceled, but since people on the internet wind up using examples
    // they find at random in their own code it's good to show what shutting
    // down cleanly would look like.
    //
    WSACleanup();
#endif

    return 0;
}
