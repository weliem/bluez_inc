/*
 *   Copyright (c) 2022 Martijn van Welie
 *
 *   Permission is hereby granted, free of charge, to any person obtaining a copy
 *   of this software and associated documentation files (the "Software"), to deal
 *   in the Software without restriction, including without limitation the rights
 *   to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 *   copies of the Software, and to permit persons to whom the Software is
 *   furnished to do so, subject to the following conditions:
 *
 *   The above copyright notice and this permission notice shall be included in all
 *   copies or substantial portions of the Software.
 *
 *   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 *   IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 *   FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 *   AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 *   LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 *   OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 *   SOFTWARE.
 *
 */

#include "parser.h"
#include "math.h"
#include <time.h>

// IEEE 11073 Reserved float values
typedef enum {
    MDER_POSITIVE_INFINITY = 0x007FFFFE,
    MDER_NaN = 0x007FFFFF,
    MDER_NRes = 0x00800000,
    MDER_RESERVED_VALUE = 0x00800001,
    MDER_NEGATIVE_INFINITY = 0x00800002
} ReservedFloatValues;

struct parser_instance {
    const GByteArray *bytes;
    guint offset;
    int byteOrder;
};

// What the reserved mantissas mean (with exponent 0), from MDER_POSITIVE_INFINITY on: +INFINITY,
// NaN, NRes (not at this resolution), reserved, -INFINITY.
static const double reserved_float_values[5] = {INFINITY, NAN, NAN, NAN, -INFINITY};

// The same values for SFLOAT, whose 12-bit mantissa has them at 0x07FE..0x0802.
#define SFLOAT_POSITIVE_INFINITY 0x07FE
#define SFLOAT_NEGATIVE_INFINITY 0x0802


#define BINARY32_MASK_SIGN 0x80000000
#define BINARY32_MASK_EXPO 0x7F800000
#define BINARY32_MASK_SNCD 0x007FFFFF
#define BINARY32_IMPLIED_BIT 0x800000
#define BINARY32_SHIFT_EXPO 23

Parser *parser_create(const GByteArray *bytes, int byteOrder) {
    Parser *parser = g_new0(Parser, 1);
    parser->bytes = bytes;
    parser->offset = 0;
    parser->byteOrder = byteOrder;
    return parser;
}

void parser_free(Parser *parser) {
    g_assert(parser != NULL);
    parser->bytes = NULL;
    g_free(parser);
}

void parser_set_offset(Parser *parser, guint offset) {
    g_assert(parser != NULL);
    parser->offset = offset;
}

guint8 parser_get_uint8(Parser *parser) {
    g_assert(parser != NULL);
    g_assert(parser->offset < parser->bytes->len);

    guint8 result = parser->bytes->data[parser->offset];
    parser->offset = parser->offset + 1;
    return result;
}

gint8 parser_get_sint8(Parser *parser) {
    g_assert(parser != NULL);
    g_assert(parser->offset < parser->bytes->len);

    gint8 result = (gint8) parser->bytes->data[parser->offset];
    parser->offset = parser->offset + 1;
    return result;
}

guint16 parser_get_uint16(Parser *parser) {
    g_assert(parser != NULL);
    g_assert((parser->offset + 1) < parser->bytes->len);

    guint8 byte1, byte2;
    byte1 = parser->bytes->data[parser->offset];
    byte2 = parser->bytes->data[parser->offset + 1];
    parser->offset = parser->offset + 2;
    if (parser->byteOrder == G_LITTLE_ENDIAN) {
        return (guint16) ((byte2 << 8) + byte1);
    } else {
        return (guint16) ((byte1 << 8) + byte2);
    }
}

gint16 parser_get_sint16(Parser *parser) {
    g_assert(parser != NULL);
    g_assert((parser->offset + 1) < parser->bytes->len);

    guint8 byte1, byte2;
    byte1 = parser->bytes->data[parser->offset];
    byte2 = parser->bytes->data[parser->offset + 1];
    parser->offset = parser->offset + 2;
    if (parser->byteOrder == G_LITTLE_ENDIAN) {
        return (gint16) ((byte2 << 8) + byte1);
    } else {
        return (gint16) ((byte1 << 8) + byte2);
    }
}

guint32 parser_get_uint24(Parser *parser) {
    g_assert(parser != NULL);
    g_assert((parser->offset + 2) < parser->bytes->len);

    guint8 byte1, byte2, byte3;
    byte1 = parser->bytes->data[parser->offset];
    byte2 = parser->bytes->data[parser->offset+1];
    byte3 = parser->bytes->data[parser->offset+2];
    parser->offset = parser->offset + 3;
    if (parser->byteOrder == G_LITTLE_ENDIAN) {
        return ((guint32) byte3 << 16) | ((guint32) byte2 << 8) | byte1;
    } else {
        return ((guint32) byte1 << 16) | ((guint32) byte2 << 8) | byte3;
    }
}

guint32 parser_get_uint32(Parser *parser) {
    g_assert(parser != NULL);
    g_assert((parser->offset + 3) < parser->bytes->len);

    guint8 byte1, byte2, byte3, byte4;
    byte1 = parser->bytes->data[parser->offset];
    byte2 = parser->bytes->data[parser->offset + 1];
    byte3 = parser->bytes->data[parser->offset + 2];
    byte4 = parser->bytes->data[parser->offset + 3];
    parser->offset = parser->offset + 4;
    if (parser->byteOrder == G_LITTLE_ENDIAN) {
        return ((guint32) byte4 << 24) | ((guint32) byte3 << 16) | ((guint32) byte2 << 8) | byte1;
    } else {
        return ((guint32) byte1 << 24) | ((guint32) byte2 << 16) | ((guint32) byte3 << 8) | byte4;
    }
}

double parser_get_sfloat(Parser *parser) {
    g_assert(parser != NULL);
    g_assert(parser->offset < parser->bytes->len);

    guint16 sfloat = parser_get_uint16(parser);

    int mantissa = sfloat & 0xfff;
    int exponent = sfloat >> 12;
    if (exponent == 0 && mantissa >= SFLOAT_POSITIVE_INFINITY && mantissa <= SFLOAT_NEGATIVE_INFINITY) {
        return reserved_float_values[mantissa - SFLOAT_POSITIVE_INFINITY];
    }
    if (mantissa >= 0x800) {
        mantissa = mantissa - 0x1000;
    }
    if (exponent >= 0x8) {
        exponent = exponent - 0x10;
    }
    return (mantissa * pow(10.0, exponent));
}

/* round number n to d decimal points */
float fround(float n, int d) {
    int rounded = (int) floor(n * pow(10.0f, d) + 0.5f);
    int divider = (int) pow(10.0f, d);
    return (float) rounded / (float) divider;
}

double parser_get_float(Parser *parser) {
    g_assert(parser != NULL);
    guint32 int_data = parser_get_uint32(parser);

    // A signed 24-bit mantissa and a signed 8-bit exponent: mantissa * 10^exponent.
    const guint32 raw_mantissa = int_data & 0xFFFFFF;
    const gint8 exponent = (gint8) (int_data >> 24);

    if (exponent == 0 && raw_mantissa >= MDER_POSITIVE_INFINITY && raw_mantissa <= MDER_NEGATIVE_INFINITY) {
        return reserved_float_values[raw_mantissa - MDER_POSITIVE_INFINITY];
    }

    gint32 mantissa = (gint32) raw_mantissa;
    if (mantissa >= 0x800000) {
        mantissa -= 0x1000000;
    }
    return mantissa * pow(10.0, exponent);
}

double parser_get_754float(Parser *parser) {
    g_assert(parser != NULL);
    guint32 int_data = parser_get_uint32(parser);

    // Sign, 8-bit biased exponent, 23-bit significand.
    const gboolean sign = (int_data & BINARY32_MASK_SIGN) != 0;
    const int biased_expo = (int) ((int_data & BINARY32_MASK_EXPO) >> BINARY32_SHIFT_EXPO);
    guint32 significand = int_data & BINARY32_MASK_SNCD;

    double result;
    if (biased_expo == 0xFF) {
        result = significand ? NAN : INFINITY;   // For simplicity, NaN payload not copied
    } else if (biased_expo == 0) {
        // Subnormal: no implied bit, and the exponent of the smallest normal number.
        result = ldexp((double) significand, -126 - BINARY32_SHIFT_EXPO);
    } else {
        significand |= BINARY32_IMPLIED_BIT;
        result = ldexp((double) significand, biased_expo - 127 - BINARY32_SHIFT_EXPO);
    }

    return sign ? -result : result;
}

double parser_get_754half(Parser *parser) {
    g_assert(parser != NULL);
    g_assert(parser->offset < parser->bytes->len);

    guint16 value = parser_get_uint16(parser);

    // Sign, 5-bit biased exponent, 10-bit fraction.
    const gboolean sign = (value & 0x8000) != 0;
    const int exponent = (value & 0x7C00) >> 10;
    const int fraction = value & 0x03FF;

    double result;
    if (exponent == 0) {
        // Zero or subnormal: no implied bit, and the exponent of the smallest normal number.
        result = ldexp((double) fraction, -14 - 10);
    } else if (exponent == 0x1F) {
        result = fraction == 0 ? INFINITY : NAN;
    } else {
        result = ldexp((double) (fraction | 0x400), exponent - 15 - 10);
    }

    return sign ? -result : result;
}

GString *parser_get_string(Parser *parser) {
    g_assert(parser != NULL);
    g_assert(parser->bytes != NULL);

    return g_string_new_len((const char *) parser->bytes->data + parser->offset,
                            (gssize) (parser->bytes->len - parser->offset));
}

GDateTime *parser_get_date_time(Parser *parser) {
    g_assert(parser != NULL);

    guint16 year = parser_get_uint16(parser);
    guint8 month = parser_get_uint8(parser);
    guint8 day = parser_get_uint8(parser);
    guint8 hour = parser_get_uint8(parser);
    guint8 min = parser_get_uint8(parser);
    guint8 sec = parser_get_uint8(parser);

    return g_date_time_new_local(year, month, day, hour, min, sec);
}

GByteArray *binc_get_current_time(void) {
    GByteArray *byteArray = g_byte_array_new();

    GDateTime *now = g_date_time_new_now_local();
    guint year = (guint) g_date_time_get_year(now);
    guint8 yearLsb = year & 0xFF;
    guint8 yearMsb = (guint8) (year >> 8);
    guint8 month = (guint8) g_date_time_get_month(now);
    guint8 day = (guint8) g_date_time_get_day_of_month(now);
    guint8 hours = (guint8) g_date_time_get_hour(now);
    guint8 minutes = (guint8) g_date_time_get_minute(now);
    guint8 seconds = (guint8) g_date_time_get_second(now);
    guint8 dayOfWeek = (guint8) g_date_time_get_day_of_week(now);
    guint8 miliseconds = (guint8) ((g_date_time_get_microsecond(now) / 1000) * 256 / 1000);
    guint8 reason = 1;
    g_date_time_unref(now);

    g_byte_array_append(byteArray, &yearLsb, 1);
    g_byte_array_append(byteArray, &yearMsb, 1);
    g_byte_array_append(byteArray, &month, 1);
    g_byte_array_append(byteArray, &day, 1);
    g_byte_array_append(byteArray, &hours, 1);
    g_byte_array_append(byteArray, &minutes, 1);
    g_byte_array_append(byteArray, &seconds, 1);
    g_byte_array_append(byteArray, &dayOfWeek, 1);
    g_byte_array_append(byteArray, &miliseconds, 1);
    g_byte_array_append(byteArray, &reason, 1);
    return byteArray;
}

GByteArray *binc_get_date_time(void) {
    GByteArray *byteArray = g_byte_array_new();

    GDateTime *now = g_date_time_new_now_local();
    guint year = (guint) g_date_time_get_year(now);
    guint8 yearLsb = year & 0xFF;
    guint8 yearMsb = (guint8) (year >> 8);
    guint8 month = (guint8) g_date_time_get_month(now);
    guint8 day = (guint8) g_date_time_get_day_of_month(now);
    guint8 hours = (guint8) g_date_time_get_hour(now);
    guint8 minutes = (guint8) g_date_time_get_minute(now);
    guint8 seconds = (guint8) g_date_time_get_second(now);
    g_date_time_unref(now);

    g_byte_array_append(byteArray, &yearLsb, 1);
    g_byte_array_append(byteArray, &yearMsb, 1);
    g_byte_array_append(byteArray, &month, 1);
    g_byte_array_append(byteArray, &day, 1);
    g_byte_array_append(byteArray, &hours, 1);
    g_byte_array_append(byteArray, &minutes, 1);
    g_byte_array_append(byteArray, &seconds, 1);
    return byteArray;
}
