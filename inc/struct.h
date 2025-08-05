#ifndef STRUCT_H_
#define STRUCT_H_

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Struct - a C-implementation of Python's struct module
 *
 * Only a subset of Python's features are supported here. Specifically,
 * the '=', '<', '>', and '!' formatters are supported but there is no native
 * alignment operator, '@'.
 *
 * Additionally, 'x', 'c', 'b', 'B', '?', 'h', 'H', 'i', 'I', 'l', 'L', 'q',
 * 'Q', 'f', 'd', and 's'.
 *
 * A count prefix is also supported (e.g. "6s" for "hello\0").
 *
 * Only ISO standard C types are supported. I.e. please use stdint.h and
 * stdbool.h types that correspond to the correct number of bytes for each type
 * code listed above.
 *
 * This library does not accept count-specifiers of zero.
 *
 * For more information, visit
 *
 * https://docs.python.org/3.8/library/struct.html
 */

typedef enum {
    STRUCT_BO_NATIVE = '=',  /// Native byte order
    STRUCT_BO_LE     = '<',  /// Little-endian byte order
    STRUCT_BO_BE     = '>',  /// Big-endian byte order
    STRUCT_BO_NET    = '!',  /// Network (big-endian) byte order
} struct_bo_t;

typedef enum {
    STRUCT_TYPE_PADBYTE = 'x',  /// an empty byte (write: zero, read: skip)
    STRUCT_TYPE_CHAR    = 'c',  /// char
    STRUCT_TYPE_S8      = 'b',  /// int8_t signed char
    STRUCT_TYPE_U8      = 'B',  /// uint8_t unsigned char
    STRUCT_TYPE_BOOL    = '?',  /// bool
    STRUCT_TYPE_S16     = 'h',  /// int16_t signed short
    STRUCT_TYPE_U16     = 'H',  /// uint16_t unsigned short
    STRUCT_TYPE_S32     = 'i',  /// int32_t signed int
    STRUCT_TYPE_U32     = 'I',  /// uint32_t unsigned int
    STRUCT_TYPE_S32x    = 'l',  /// int32_t signed long
    STRUCT_TYPE_U32x    = 'L',  /// uint32_t unsigned long
    STRUCT_TYPE_S64     = 'q',  /// int64_t signed long long
    STRUCT_TYPE_U64     = 'Q',  /// uint64_t unsigned long long
    STRUCT_TYPE_F32     = 'f',  /// float float
    STRUCT_TYPE_F64     = 'd',  /// double double
    STRUCT_TYPE_STRING  = 's',  /// char[] (note: not implicitly nul-terminated)
} struct_t;

/**
 * Serialize data using a specified format
 *
 * @param format        description of how to serialize the data
 * @param buffer        the destination buffer
 * @param bufferLength  length of the destination buffer
 * @param nvarargs      the number of variable-length arguments
 *
 * @return 0 on success (EXIT_SUCCESS from stdlib.h)
 * @return a negative errno.h value on failure
 *
 * Example:
 *
 * #include <stdbool.h>
 * #include <stdint.h>
 *
 * int8_t foo = -128;
 * bool bar = true;
 * char *baz = "Hi!";
 * uint16_t banana = 0x1234;
 *
 * uint8_t buffer[8];
 *
 * int result = pack("<c?4sH", buffer, sizeof(buffer), foo, bar, baz, banana);
 * in hex, buffer = 00 01 48 69 21 00 34 12
 */
int pack(const char *format, void *buffer, size_t bufferLength, size_t nvarargs, ...);

/**
 * Deserialize data using a specified format
 *
 * @param format        description of how to deserialize the data
 * @param buffer        the source buffer
 * @param bufferLength  length of the source buffer
 * @param nvarargs      the number of variable arguments
 *
 * @return 0 on success (EXIT_SUCCESS from stdlib.h)
 * @return a negative errno.h value on failure
 *
 * Example:
 *
 * #include <stdbool.h>
 * #include <stdint.h>
 *
 * int8_t foo;
 * bool bar;
 * char baz[4];
 * uint16_t banana;
 *
 * uint8_t buffer[8] = { 0x00, 0x01, 0x48, 0x69, 0x21, 0x00, 0x34, 0x12 };
 *
 * int result = unpack("!c?4sH", buffer, sizeof(buffer), numNvargs, &foo, &bar, baz, &banana);
 * foo = -128, bar = true, baz = {'H', 'i', '!', '\0'}, banana = 0x3412
 * Note, that ! specifies that banana is deserialized in network byte order.
 */
int unpack(const char *format, const void *buffer, size_t bufferLength, size_t nvarargs, ...);

#ifdef __cplusplus
}
#endif

#endif /* STRUCT_H_ */
