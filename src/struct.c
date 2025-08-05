#include <errno.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/types.h>
#include <string.h>
#include <stdio.h>

#include "struct.h"

/** struct_typeSizeInBytes
 * Returns size of type in bytes
 *
 * @param  type struct data type
 * @return size in bytes
 */
static size_t struct_typeSizeInBytes(const struct_t type)
{
    switch (type) {
    case STRUCT_TYPE_PADBYTE:
        return sizeof(uint8_t);
    case STRUCT_TYPE_CHAR:
        return sizeof(char);
    case STRUCT_TYPE_S8:
        return sizeof(int8_t);
    case STRUCT_TYPE_U8:
        return sizeof(uint8_t);
    case STRUCT_TYPE_BOOL:
        return sizeof(uint8_t);
    case STRUCT_TYPE_S16:
        return sizeof(int16_t);
    case STRUCT_TYPE_U16:
        return sizeof(uint16_t);
    case STRUCT_TYPE_S32:
        return sizeof(int32_t);
    case STRUCT_TYPE_U32:
        return sizeof(uint32_t);
    case STRUCT_TYPE_S32x:
        return sizeof(int32_t);
    case STRUCT_TYPE_U32x:
        return sizeof(uint32_t);
    case STRUCT_TYPE_S64:
        return sizeof(int64_t);
    case STRUCT_TYPE_U64:
        return sizeof(uint64_t);
    case STRUCT_TYPE_F32:
        return sizeof(float);
    case STRUCT_TYPE_F64:
        return sizeof(double);
    case STRUCT_TYPE_STRING:
        return sizeof(char);
    default:
        return 0;
    }
}

/** struct_determineNativeByteOrder
 *
 * Returns native byte order of device.
 * Either, little endian or big endian.
 *
 * @return NativeByteOrder
 */
static struct_bo_t struct_determineNativeByteOrder(void)
{
    struct_bo_t retVal = STRUCT_BO_LE;
    const uint16_t testBytes = 0xaabb;
    if (((uint8_t *) &testBytes)[0] == 0xaa) {
        retVal = STRUCT_BO_BE;
    }
    return retVal;
}

/** struct_determineByteOrder
 *
 * Determines the byte order of the byte order type
 *
 */
static struct_bo_t struct_determineByteOrder(const struct_bo_t bo)
{
    struct_bo_t retVal = STRUCT_BO_NATIVE;
    switch (bo) {
    case STRUCT_BO_LE:
    case STRUCT_BO_BE:
        retVal = bo;
        break;
    case STRUCT_BO_NET:
        retVal = STRUCT_BO_BE;
        break;
    case STRUCT_BO_NATIVE:
    default:
        retVal = struct_determineNativeByteOrder();
        break;
    }
    return retVal;
}

/** struct_reorderBytes
 *
 * Rorders bytes of data if neccessary
 *
 * @param byteOrder     Desired byte order
 * @param buffer
 * @param element_size  Number of bytes per element
 * @param count         Number of elements
 */
static void struct_reorderBytes(struct_bo_t bo, const void *const _buf,const size_t element_size,const size_t count)
{
    const struct_bo_t native_bo = struct_determineNativeByteOrder();

    bo = struct_determineByteOrder(bo);

    if (!(1 == element_size || bo == native_bo)) {
        uint8_t *buffer = (uint8_t *) _buf;
        uint8_t tmp;
        // this loop iterates over uint16_t *, uint32_t *, uint64_t *, ...
        for (size_t i = 0; i < count; i++) {
            /* this loop swaps the first & last, then the 2nd and 2nd last, ...
             * It's possible that this could just use bswap_16(), bswap_32(),
             * bswap_64(), etc but this also needs to work with unaligned data,
             * and it is not clear whether bswap_NN() handles unaligned data on
             * architectures where unaligned data access generates a fault. */
            uint8_t *buf2 = &buffer[i * element_size];
            for (size_t j = 0; j < element_size / 2; j++) {
                tmp                        = buf2[j];
                buf2[j]                    = buf2[element_size - 1 - j];
                buf2[element_size - 1 - j] = tmp;
            }
        }
    }
}

/** getCountSpecifier
 *
 * Return number of elemnts that are ajacent to each other.
 * e.g. "56c" returns 56
 *
 * @param format Format string
 *
 * @return Number of elements on success
 * @return a negative errno.h value on failure
 */
static int getCountSpecifier(const char **format)
{
    int count = 0;
    int r     = 0;

    if ('0' <= *format[0] && *format[0] <= '9') {
        r = sscanf(*format, "%i" SCNi32, &count);
        if (1 != r) {
            count = -EINVAL;
        }
        for (; ('0' <= *format[0]) && (*format[0] <= '9');) {
            (*format)++;
        }
    }
    else {
        // default to a count of 1 when no count specifier exists
        count = 1;
    }

    if (0 == count) {
        count = -EINVAL;
    }
    return count;
}

/** struct_extractByteOrder
 *
 * Extracts the decired byte order from the format string.
 * e.g. "!56c" => "!" = network byte order see struct.h
 *
 * @param format Format string
 * @return Extracted byte order
 */
static struct_bo_t struct_extractByteOrder(const char **format)
{
    struct_bo_t byteOrder = STRUCT_BO_NATIVE;

    switch (*format[0]) {
    case STRUCT_BO_LE:
    case STRUCT_BO_BE:
    case STRUCT_BO_NET:
    case STRUCT_BO_NATIVE:
        byteOrder = (struct_bo_t) *format[0];
        (*format)++;
        break;
    default:
        break;
    }
    return byteOrder;
}

/** getPtrToNextArg
 *
 * @param type      struct data type
 * @param pack      indicator if data is packed or unpacked
 * @param buffer    address of buffer
 * @param type      enum of data type
 * @param count     number of bytes of data
 * @param ap        pointer to variable arguments list
 *
 * @return Pointer to next argument if successfull
 * @return NULL if unsuccessfull
 */
static void *getPtrToNextArg(const struct_t type, const bool pack, void *const buffer, const int count, va_list *ap)
{
    void *vargPtr = NULL;

    switch (type) {
    case STRUCT_TYPE_PADBYTE:
        if (pack) {
            memset(buffer, 0, count);
        }
        // NOTE: here, we do not simply break, we want to go to the next iteration
        // of the loop. No memcpy is performed!
        break;

    case STRUCT_TYPE_CHAR:
    case STRUCT_TYPE_S8:
    case STRUCT_TYPE_U8:
    case STRUCT_TYPE_BOOL:
    case STRUCT_TYPE_STRING:
        vargPtr = va_arg(*ap, uint8_t *);
        break;

    case STRUCT_TYPE_S16:
    case STRUCT_TYPE_U16:
        vargPtr = va_arg(*ap, uint16_t *);
        break;

    case STRUCT_TYPE_S32:
    case STRUCT_TYPE_U32:
    case STRUCT_TYPE_S32x:
    case STRUCT_TYPE_U32x:
    case STRUCT_TYPE_F32:
        vargPtr = va_arg(*ap, uint32_t *);
        break;

    case STRUCT_TYPE_S64:
    case STRUCT_TYPE_U64:
    case STRUCT_TYPE_F64:
        vargPtr = va_arg(*ap, uint64_t *);
        break;
    default:
        break;
    }

    return vargPtr;
}

/** copyData
 *
 * Copy data from buffer into variable or variable to buffer depending on pack
 *
 * @param vargPtr   variable arguments pointer holding variable address
 * @param buffer    address of buffer
 * @param type      enum of data type
 * @param count     number of bytes of data
 * @param pack      indicator if data is packed or unpacked
 * @param byteOrder byte order of data
 *
 * @return void
 */
static void copyData(void *const vargPtr,
                     void *const buffer,
                     const struct_t type,
                     const size_t count,
                     const bool pack,
                     const struct_bo_t byteOrder)
{
    void *fromAddress = vargPtr;
    void *toAddress   = buffer;

    if (!pack) {
        fromAddress = (void *)buffer;
        toAddress   = (void *)vargPtr;
    }

    memcpy(toAddress, fromAddress, (count * struct_typeSizeInBytes(type)));
    if (sizeof(uint8_t) != struct_typeSizeInBytes(type)) {
        struct_reorderBytes(byteOrder, toAddress, struct_typeSizeInBytes(type), count);
    }
}

static int struct_packUnpack(bool pack, const char *format, void *buffer, size_t bufLength, size_t nvarargs, va_list *ap)
{
    if (!format || !buffer || (bufLength < 1)) {
        return -EINVAL;
    }
    const struct_bo_t byteOrder = struct_extractByteOrder(&format);

    for (size_t requiredLength = 0; 0 != strlen(format); buffer = (uint8_t *) buffer + requiredLength) {
        struct_t type   = STRUCT_TYPE_CHAR;
        const int count = getCountSpecifier(&format);
        void *vargPtr   = NULL;

        if (count < 0){
            /* getCountSpecifier returns errors that are negative */
            return count;
        }

        /* Get the type specifier */
        type = (struct_t) format[0];
        format++;

        // Validate remaining length is OK
        requiredLength = count * struct_typeSizeInBytes(type);
        if (bufLength < requiredLength) {
            return -ENOBUFS;
        }
        bufLength -= requiredLength;

        if (STRUCT_TYPE_PADBYTE != type) {
            // Validate remaining number of varargs is OK
            if (!nvarargs) {
                return -EINVAL;
            }
            nvarargs--;
        }

        /* Get the next vararg from the stack and perform I/O */
        vargPtr = getPtrToNextArg(type, pack, buffer, count, ap);

        if (!vargPtr){
            /* NULL if argument are padbytes, therefore go to next argument without memcpy */
            continue;
        }

        (void) copyData(vargPtr, buffer, type, count, pack, byteOrder);
    }

    if (nvarargs) {
        // should be zero if the correct number was passed in
        return -EINVAL;
    }

    return EXIT_SUCCESS;
}

int pack(const char *format, void *buffer, size_t bufLength, size_t nvarargs, ...)
{
    int retVal = -EINVAL;
    va_list ap;

    va_start(ap, nvarargs);
    retVal = struct_packUnpack(true, format, buffer, bufLength, nvarargs, &ap);
    va_end(ap);

    return retVal;
}

int unpack(const char *format, const void *buffer, size_t bufLength, size_t nvarargs, ...)
{
    int retVal = -EINVAL;
    va_list ap;

    va_start(ap, nvarargs);
    retVal = struct_packUnpack(false, format, (void *) buffer, bufLength, nvarargs, &ap);
    va_end(ap);

    return retVal;
}
