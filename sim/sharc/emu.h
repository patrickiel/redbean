// Minimal stand-in for MAME's emu.h, just enough for the ADSP-2106x interpreter and disassembler
// (sharcops.hxx, compute.hxx, sharcdma.hxx, sharc_dasm.cpp are MAME's, BSD-3-Clause, Ville Linde).
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <iterator>
#include <algorithm>
#include <bit>

typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef int8_t s8; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64;
typedef uint32_t offs_t;

#define ATTR_COLD
// hot interpreter helpers the compiler would otherwise leave out of line inside COMPUTE's big switch
// ... and the rare paths (IOP registers, external memory, system registers) that must stay out of the hot handlers
#if defined(_MSC_VER)
#define ATTR_FORCE_INLINE __forceinline
#define ATTR_NOINLINE __declspec(noinline)
#else
#define ATTR_FORCE_INLINE inline __attribute__((always_inline))
#define ATTR_NOINLINE __attribute__((noinline))
#endif
#define ASSERT_LINE 1
#define CLEAR_LINE 0

template <typename T> constexpr T BIT(T x, unsigned n) { return (x >> n) & T(1); }
template <typename T> constexpr T BIT(T x, unsigned n, unsigned w) { return (x >> n) & ((T(1) << w) - 1); }

namespace util {
template <typename T> constexpr T make_bitmask(unsigned n) { return n >= sizeof(T) * 8 ? T(~T(0)) : T((T(1) << n) - 1); }
template <typename T> constexpr int32_t sext(T v, unsigned b) { return int32_t(uint32_t(v) << (32 - b)) >> (32 - b); }
// MAME's formatter takes std::string; snprintf takes only trivial types, so a string goes as its characters
template <typename T> const T &format_arg(const T &v) { return v; }
inline const char *format_arg(const std::string &v) { return v.c_str(); }
template <typename... A> std::string string_format(const char *f, const A &...a)
{
	char b[1024]; snprintf(b, sizeof b, f, format_arg(a)...); return b;
}
inline std::string string_format(const char *f) { return f; }
template <typename... A> void stream_format(std::ostream &s, const char *f, A... a) { s << string_format(f, a...); }
inline void stream_format(std::ostream &s, const char *f) { s << f; }

struct disasm_interface {
	enum { SUPPORTED = 0x80000000, STEP_OVER = 0x20000000, STEP_OUT = 0x40000000, STEP_COND = 0x10000000 };
	static u32 step_over_extra(int n) { return STEP_OVER | n; }
	struct data_buffer { u64 r64(offs_t) const { return 0; } };
	virtual ~disasm_interface() {}
	virtual u32 opcode_alignment() const = 0;
	virtual offs_t disassemble(std::ostream &, offs_t, const data_buffer &, const data_buffer &) = 0;
};
}

struct emu_fatalerror : std::runtime_error {
	template <typename... A> emu_fatalerror(const char *f, A... a) : std::runtime_error(util::string_format(f, a...)) {}
};

struct attotime { static const attotime never; };
inline const attotime attotime::never{};
struct emu_timer { template <typename... A> void adjust(A...) {} };
template <typename T> attotime cycles_to_attotime(T) { return attotime{}; }

template <typename... A> [[noreturn]] void fatalerror(const char *f, A... a) { throw emu_fatalerror(f, a...); }
constexpr int64_t mul_32x32(int32_t a, int32_t b) { return int64_t(a) * int64_t(b); }
constexpr uint64_t mulu_32x32(uint32_t a, uint32_t b) { return uint64_t(a) * uint64_t(b); }
constexpr int32_t mul_32x32_shift(int32_t a, int32_t b, uint8_t shift) { return int32_t((int64_t(a) * int64_t(b)) >> shift); }
