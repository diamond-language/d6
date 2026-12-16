/* C functions that take and return structs and unions by value, built by test.sh with
 * this platform's own compiler, so ffi_test.d6 checks libffi and FFI::Layout against
 * the C ABI itself and not only against each other. */
#include <stdint.h>

struct Packed { unsigned a:3; unsigned b:5; unsigned c:24; unsigned char d; };
struct Straddle { short s:9; short t:9; int i:20; double d; };
struct Tagged { int8_t tag; double value; };
struct Big { double a, b, c, d; int64_t e; };
struct Point { float x, y; };
union Real { float f; double d; };
union Number { int64_t i; double d; uint8_t bytes[8]; };

struct Packed abi_packed(struct Packed in) {
    in.a = (in.a + 1) & 7;
    in.c = in.c + 1;
    in.d = (unsigned char)(in.d + 1);
    return in;
}

struct Straddle abi_straddle(struct Straddle in, double scale) {
    in.i = in.i - 1;
    in.s = (short)(in.s + 1);
    in.d = in.d * scale;
    return in;
}

struct Tagged abi_tagged(struct Tagged in) {
    in.tag = (int8_t)(in.tag * 2);
    in.value = in.value + 0.25;
    return in;
}

struct Big abi_big(struct Big in) {
    struct Big out = {in.e, in.d, in.c, in.b, (int64_t)in.a};
    return out;
}

union Real abi_real(union Real in) {
    in.d = in.d * 2;
    return in;
}

union Number abi_number(union Number in) {
    in.i = in.i + 1;
    return in;
}

/* Calls a d6 callback with a struct by value and returns what it gives back. */
float abi_call_point(struct Point (*callback)(struct Point, int), struct Point point) {
    struct Point result = callback(point, 3);
    return result.x + result.y;
}

/* All fields the same floating type: a homogeneous floating-point aggregate on arm64. */
union Floats { float one; float two[2]; };

union Floats abi_floats(union Floats in) {
    in.two[1] = in.two[1] + in.two[0];
    return in;
}

/* 64-bit bit-fields, one of them sharing its unit with an int. */
struct Wide { int a; uint64_t b:20; uint64_t c:44; int64_t d:64; };

struct Wide abi_wide(struct Wide in) {
    in.a = in.a * 2;
    in.b = in.b + 1;
    in.c = in.c - 1;
    in.d = in.d + 1;
    return in;
}
