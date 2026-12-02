/*
 * Tests for parser.c: integers in both byte orders, IEEE 11073 SFLOAT and FLOAT (the formats
 * of Bluetooth health profiles, e.g. Health Thermometer), IEEE 754 binary16 and binary32,
 * strings and the date-time characteristic.
 */

#include <math.h>
#include "../binc/parser.h"

static GByteArray *bytes_of(const guint8 *data, guint len) {
    GByteArray *bytes = g_byte_array_new();
    g_byte_array_append(bytes, data, len);
    return bytes;
}

#define PARSER(order, ...)                                                   \
    static const guint8 data_[] = {__VA_ARGS__};                             \
    GByteArray *bytes = bytes_of(data_, sizeof(data_));                      \
    Parser *parser = parser_create(bytes, order)

#define PARSER_END()            \
    parser_free(parser);        \
    g_byte_array_free(bytes, TRUE)

// The value of a 16-bit word in little-endian order.
static double sfloat(guint16 raw) {
    const guint8 data[] = {(guint8) (raw & 0xff), (guint8) (raw >> 8)};
    GByteArray *bytes = bytes_of(data, sizeof(data));
    Parser *parser = parser_create(bytes, LITTLE_ENDIAN);
    const double value = parser_get_sfloat(parser);
    parser_free(parser);
    g_byte_array_free(bytes, TRUE);
    return value;
}

static double half(guint16 raw) {
    const guint8 data[] = {(guint8) (raw & 0xff), (guint8) (raw >> 8)};
    GByteArray *bytes = bytes_of(data, sizeof(data));
    Parser *parser = parser_create(bytes, LITTLE_ENDIAN);
    const double value = parser_get_754half(parser);
    parser_free(parser);
    g_byte_array_free(bytes, TRUE);
    return value;
}

static double float11073(guint32 raw) {
    const guint8 data[] = {(guint8) (raw & 0xff), (guint8) ((raw >> 8) & 0xff), (guint8) ((raw >> 16) & 0xff),
                           (guint8) (raw >> 24)};
    GByteArray *bytes = bytes_of(data, sizeof(data));
    Parser *parser = parser_create(bytes, LITTLE_ENDIAN);
    const double value = parser_get_float(parser);
    parser_free(parser);
    g_byte_array_free(bytes, TRUE);
    return value;
}

static double binary32(guint32 raw) {
    const guint8 data[] = {(guint8) (raw & 0xff), (guint8) ((raw >> 8) & 0xff), (guint8) ((raw >> 16) & 0xff),
                           (guint8) (raw >> 24)};
    GByteArray *bytes = bytes_of(data, sizeof(data));
    Parser *parser = parser_create(bytes, LITTLE_ENDIAN);
    const double value = parser_get_754float(parser);
    parser_free(parser);
    g_byte_array_free(bytes, TRUE);
    return value;
}

static void test_integers_little_endian(void) {
    PARSER(LITTLE_ENDIAN, 0x81, 0x34, 0x12, 0xfe, 0xff, 0x56, 0x34, 0x12, 0x78, 0x56, 0x34, 0x12);
    g_assert_cmpuint(parser_get_uint8(parser), ==, 0x81);
    parser_set_offset(parser, 0);
    g_assert_cmpint(parser_get_sint8(parser), ==, -127);
    g_assert_cmpuint(parser_get_uint16(parser), ==, 0x1234);
    g_assert_cmpint(parser_get_sint16(parser), ==, -2);
    g_assert_cmpuint(parser_get_uint24(parser), ==, 0x123456);
    g_assert_cmpuint(parser_get_uint32(parser), ==, 0x12345678);
    PARSER_END();
}

static void test_integers_big_endian(void) {
    PARSER(BIG_ENDIAN, 0x12, 0x34, 0xff, 0xfe, 0x12, 0x34, 0x56, 0x12, 0x34, 0x56, 0x78, 0xff);
    g_assert_cmpuint(parser_get_uint16(parser), ==, 0x1234);
    g_assert_cmpint(parser_get_sint16(parser), ==, -2);
    g_assert_cmpuint(parser_get_uint24(parser), ==, 0x123456);
    g_assert_cmpuint(parser_get_uint32(parser), ==, 0x12345678);
    // The bytes are unsigned: 0xff is 255, not -1, whatever the byte order.
    g_assert_cmpuint(parser_get_uint8(parser), ==, 0xff);
    PARSER_END();
}

static void test_uint32_high_bit(void) {
    PARSER(LITTLE_ENDIAN, 0xff, 0xff, 0xff, 0xff);
    g_assert_cmpuint(parser_get_uint32(parser), ==, 0xffffffffu);
    PARSER_END();
}

// SFLOAT: 4-bit exponent and 12-bit mantissa, both signed: value = mantissa * 10^exponent.
static void test_sfloat(void) {
    g_assert_cmpfloat_with_epsilon(sfloat(0x0072), 114.0, 1e-9);
    g_assert_cmpfloat_with_epsilon(sfloat(0xF16C), 36.4, 1e-9);   // 364 * 10^-1
    g_assert_cmpfloat_with_epsilon(sfloat(0x0FFB), -5.0, 1e-9);   // mantissa -5
    g_assert_cmpfloat_with_epsilon(sfloat(0x2001), 100.0, 1e-9);  // 1 * 10^2
    g_assert_cmpfloat_with_epsilon(sfloat(0xEFFF), -0.01, 1e-12); // -1 * 10^-2
}

// The reserved SFLOAT values (exponent 0) are not numbers.
static void test_sfloat_special_values(void) {
    g_assert_true(isinf(sfloat(0x07FE)) && sfloat(0x07FE) > 0); // +INFINITY
    g_assert_true(isnan(sfloat(0x07FF)));                        // NaN
    g_assert_true(isnan(sfloat(0x0800)));                        // NRes
    g_assert_true(isnan(sfloat(0x0801)));                        // reserved
    g_assert_true(isinf(sfloat(0x0802)) && sfloat(0x0802) < 0); // -INFINITY
}

// FLOAT: 8-bit exponent and 24-bit mantissa, both signed.
static void test_float(void) {
    g_assert_cmpfloat_with_epsilon(float11073(0xFF00016C), 36.4, 1e-9);  // 364 * 10^-1
    g_assert_cmpfloat_with_epsilon(float11073(0x00000072), 114.0, 1e-9);
    g_assert_cmpfloat_with_epsilon(float11073(0xFFFFFE94), -36.4, 1e-9); // -364 * 10^-1
    g_assert_cmpfloat_with_epsilon(float11073(0x00FFFFFF), -1.0, 1e-9);  // mantissa -1
    g_assert_cmpfloat_with_epsilon(float11073(0x02000005), 500.0, 1e-9);
}

static void test_float_special_values(void) {
    g_assert_true(isinf(float11073(0x007FFFFE)) && float11073(0x007FFFFE) > 0); // +INFINITY
    g_assert_true(isnan(float11073(0x007FFFFF)));                               // NaN
    g_assert_true(isnan(float11073(0x00800000)));                               // NRes
    g_assert_true(isnan(float11073(0x00800001)));                               // reserved
    g_assert_true(isinf(float11073(0x00800002)) && float11073(0x00800002) < 0); // -INFINITY
    // With another exponent the same mantissas are ordinary numbers.
    g_assert_cmpfloat_with_epsilon(float11073(0x017FFFFE), 83886060.0, 1e-3);
}

// IEEE 754 binary16.
static void test_754half(void) {
    g_assert_cmpfloat(half(0x0000), ==, 0.0);
    g_assert_cmpfloat(half(0x3C00), ==, 1.0);
    g_assert_cmpfloat(half(0x3C01), ==, 1.0009765625); // the smallest step above 1
    g_assert_cmpfloat(half(0xC000), ==, -2.0);
    g_assert_cmpfloat(half(0x3555), ==, 0.333251953125);
    g_assert_cmpfloat(half(0x7BFF), ==, 65504.0);     // largest
    g_assert_cmpfloat(half(0x0400), ==, ldexp(1, -14)); // smallest normal
    g_assert_cmpfloat(half(0x0001), ==, ldexp(1, -24)); // smallest subnormal
    g_assert_cmpfloat(half(0x03FF), ==, ldexp(1023, -24));
    g_assert_cmpfloat(half(0x8001), ==, -ldexp(1, -24));
    g_assert_true(isinf(half(0x7C00)) && half(0x7C00) > 0);
    g_assert_true(isinf(half(0xFC00)) && half(0xFC00) < 0);
    g_assert_true(isnan(half(0x7E00)));
}

// IEEE 754 binary32.
static void test_754float(void) {
    g_assert_cmpfloat(binary32(0x00000000), ==, 0.0);
    g_assert_cmpfloat(binary32(0x3F800000), ==, 1.0);
    g_assert_cmpfloat(binary32(0xC0200000), ==, -2.5);
    g_assert_cmpfloat(binary32(0x42C80000), ==, 100.0);
    g_assert_cmpfloat(binary32(0x3DCCCCCD), ==, (double) 0.1f);
    g_assert_cmpfloat(binary32(0x7F7FFFFF), ==, (double) 3.4028234663852886e38f); // largest
    g_assert_cmpfloat(binary32(0x00800000), ==, ldexp(1, -126));                  // smallest normal
    g_assert_cmpfloat(binary32(0x00000001), ==, ldexp(1, -149));                  // smallest subnormal
    g_assert_cmpfloat(binary32(0x007FFFFF), ==, ldexp(0x7FFFFF, -149));
    g_assert_cmpfloat(binary32(0x80000001), ==, -ldexp(1, -149));
    g_assert_true(isinf(binary32(0x7F800000)) && binary32(0x7F800000) > 0);
    g_assert_true(isinf(binary32(0xFF800000)) && binary32(0xFF800000) < 0);
    g_assert_true(isnan(binary32(0x7FC00000)));
}

static void test_754float_big_endian(void) {
    PARSER(BIG_ENDIAN, 0xC0, 0x20, 0x00, 0x00);
    g_assert_cmpfloat(parser_get_754float(parser), ==, -2.5);
    PARSER_END();
}

static void test_string(void) {
    PARSER(LITTLE_ENDIAN, 0x01, 'b', 'i', 'n', 'c');
    parser_set_offset(parser, 1);
    GString *string = parser_get_string(parser);
    g_assert_cmpstr(string->str, ==, "binc");
    g_string_free(string, TRUE);
    PARSER_END();
}

// Date Time (0x2A08): year (little endian), month, day, hours, minutes, seconds.
static void test_date_time(void) {
    PARSER(LITTLE_ENDIAN, 0xEA, 0x07, 12, 2, 20, 45, 30);
    GDateTime *time = parser_get_date_time(parser);
    g_assert_nonnull(time);
    g_assert_cmpint(g_date_time_get_year(time), ==, 2026);
    g_assert_cmpint(g_date_time_get_month(time), ==, 12);
    g_assert_cmpint(g_date_time_get_day_of_month(time), ==, 2);
    g_assert_cmpint(g_date_time_get_hour(time), ==, 20);
    g_assert_cmpint(g_date_time_get_minute(time), ==, 45);
    g_assert_cmpint(g_date_time_get_second(time), ==, 30);
    g_date_time_unref(time);
    PARSER_END();
}

// Current Time (0x2A2B): the Date Time fields, day of week, fractions of 1/256 s, adjust reason.
static void test_current_time(void) {
    GDateTime *before = g_date_time_new_now_local();
    GByteArray *bytes = binc_get_current_time();
    g_assert_cmpuint(bytes->len, ==, 10);

    Parser *parser = parser_create(bytes, LITTLE_ENDIAN);
    GDateTime *time = parser_get_date_time(parser);
    g_assert_cmpint(g_date_time_get_year(time), ==, g_date_time_get_year(before));
    const guint8 day_of_week = parser_get_uint8(parser);
    g_assert_cmpint(day_of_week, >=, 1);
    g_assert_cmpint(day_of_week, <=, 7);
    parser_get_uint8(parser); // fractions
    g_assert_cmpuint(parser_get_uint8(parser), ==, 1);

    g_date_time_unref(time);
    g_date_time_unref(before);
    parser_free(parser);
    g_byte_array_free(bytes, TRUE);
}

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/parser/integers/little-endian", test_integers_little_endian);
    g_test_add_func("/parser/integers/big-endian", test_integers_big_endian);
    g_test_add_func("/parser/integers/uint32-high-bit", test_uint32_high_bit);
    g_test_add_func("/parser/sfloat/values", test_sfloat);
    g_test_add_func("/parser/sfloat/special", test_sfloat_special_values);
    g_test_add_func("/parser/float/values", test_float);
    g_test_add_func("/parser/float/special", test_float_special_values);
    g_test_add_func("/parser/754half", test_754half);
    g_test_add_func("/parser/754float/little-endian", test_754float);
    g_test_add_func("/parser/754float/big-endian", test_754float_big_endian);
    g_test_add_func("/parser/string", test_string);
    g_test_add_func("/parser/date-time", test_date_time);
    g_test_add_func("/parser/current-time", test_current_time);
    return g_test_run();
}
