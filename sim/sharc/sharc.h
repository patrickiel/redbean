// license:BSD-3-Clause
// copyright-holders:Ville Linde
#ifndef MAME_CPU_SHARC_SHARC_H
#define MAME_CPU_SHARC_SHARC_H

#pragma once

#include "emu.h"
#include <functional>
#include <memory>

#include <utility>


class sharc_disassembler;


class adsp21062_device
{
public:
	enum sharc_boot_mode
	{
		BOOT_MODE_EPROM,
		BOOT_MODE_HOST,
		BOOT_MODE_LINK,
		BOOT_MODE_NOBOOT
	};


	struct alignas(16) sharc_internal_state;
	adsp21062_device();
	~adsp21062_device();
	void reset(uint32_t pc);
	void run(int cycles);
	void set_irq_line(int bit, bool state);
	void set_flag_input(int flag_num, int state);
	sharc_internal_state *state() { return m_core; }
	uint32_t pc() const;
	uint32_t imask() const;
	uint32_t mode2() const;
	const char *tag() const { return "sharc"; }

	// 21065L memory: IOP regs 0x00-0xFF, block 0 (0x8000) and block 1 (0xC000), short words at 0x10000/0x18000,
	// everything from 0x20000 up is external (callbacks).
	std::function<uint32_t(uint32_t)> ext_r;
	std::function<void(uint32_t, uint32_t)> ext_w;
	std::function<uint32_t(uint32_t, uint32_t)> iop_rd;        // (reg, current value) -> value
	std::function<void(uint32_t, uint32_t)> iop_wr;            // after the register is stored
	std::function<void(int, int)> flag_out;
	std::function<void(uint32_t, uint32_t, uint32_t)> watch;   // debug: (addr, data, pc) for writes in [watch_lo, watch_hi)
	uint32_t watch_lo = 0, watch_hi = 0;
	std::function<void(uint32_t)> trace;   // debug: called before each instruction
	uint32_t idle_pc = 0xffffffff;          // when about to execute this with idle_ok() true, the rest of the slice is skipped
	std::function<bool()> idle_ok;
	uint32_t iop[256] = {};
	uint16_t blk[2][0x6000] = {};                              // 32/16-bit view, short-word granular
	uint32_t vector_base = 0x8000;
	bool sse = false;
	uint64_t pm_peek(uint32_t a) { return pm_read48(a); }
	uint32_t dm_peek(uint32_t a) { return dm_read32(a); }
	void dm_poke(uint32_t a, uint32_t d) { dm_write32(a, d); }
	void pm_poke(uint32_t a, uint64_t d) { pm_write48(a, d); }
	std::string disasm(uint32_t pc);
	uint32_t reg(int i) const;
	uint64_t mrf() const;
	void write_stall(int state);

	uint32_t iop_r(offs_t offset);
	void iop_w(offs_t offset, uint32_t data);

	enum ASTAT_SHIFT
	{
		AZ_SHIFT = 0,
		AV_SHIFT = 1,
		AN_SHIFT = 2,
		AC_SHIFT = 3,
		AS_SHIFT = 4,
		AI_SHIFT = 5,
		MN_SHIFT = 6,
		MV_SHIFT = 7,
		MU_SHIFT = 8,
		MI_SHIFT = 9,
		AF_SHIFT = 10,
		SV_SHIFT = 11,
		SZ_SHIFT = 12,
		SS_SHIFT = 13,
		BTF_SHIFT = 18,
		FLG0_SHIFT = 19,
		FLG1_SHIFT = 20,
		FLG2_SHIFT = 21,
		FLG3_SHIFT = 22
	};

	enum MODE1_DELAY_MODE
	{
		MODE1_WRITE_IMM,
		MODE1_WRITE_REG,
		MODE1_SET,
		MODE1_CLEAR,
		MODE1_TOGGLE,
	};

	enum
	{
		EXCEPTION_INTERRUPT = 0,
		EXCEPTION_COUNT
	};


private:
	// ASTAT flags
	static constexpr uint32_t AZ =              0x0000'0001;    // ALU result zero
	static constexpr uint32_t AV =              0x0000'0002;    // ALU overflow
	static constexpr uint32_t AN =              0x0000'0004;    // ALU result negative
	static constexpr uint32_t AC =              0x0000'0008;    // ALU fixed-point carry
	static constexpr uint32_t AS =              0x0000'0010;    // ALU X input sign
	static constexpr uint32_t AI =              0x0000'0020;    // ALU floating-point invalid operation
	static constexpr uint32_t MN =              0x0000'0040;    // Multiplier result negative
	static constexpr uint32_t MV =              0x0000'0080;    // Multiplier overflow
	static constexpr uint32_t MU =              0x0000'0100;    // Multiplier underflow
	static constexpr uint32_t MI =              0x0000'0200;    // Multiplier floating-point invalid operation
	static constexpr uint32_t AF =              0x0000'0400;    // Last ALU operation was a floating-point operation
	static constexpr uint32_t SV =              0x0000'0800;    // Shifter overflow
	static constexpr uint32_t SZ =              0x0000'1000;    // Shifter result zero
	static constexpr uint32_t SS =              0x0000'2000;    // Shifter input sign
	static constexpr uint32_t BTF =             0x0004'0000;    // Bit Test Flag
	static constexpr uint32_t FLG0 =            0x0008'0000;    // FLAG0
	static constexpr uint32_t FLG1 =            0x0010'0000;    // FLAG1
	static constexpr uint32_t FLG2 =            0x0020'0000;    // FLAG2
	static constexpr uint32_t FLG3 =            0x0040'0000;    // FLAG3

	// STKY flags
	static constexpr uint32_t AUS =             0x0000'0001;    // ALU floating-point underflow
	static constexpr uint32_t AVS =             0x0000'0002;    // ALU floating-point overflow
	static constexpr uint32_t AOS =             0x0000'0004;    // ALU fixed-point overflow
	static constexpr uint32_t AIS =             0x0000'0020;    // ALU floating-point invalid operation
	static constexpr uint32_t MOS =             0x0000'0040;    // Multiplier fixed-point overflow
	static constexpr uint32_t MVS =             0x0000'0080;    // Multiplier floating-point overflow
	static constexpr uint32_t MUS =             0x0000'0100;    // Multiplier underflow
	static constexpr uint32_t MIS =             0x0000'0200;    // Multiplier floating-point invalid operation
	static constexpr uint32_t PCFL =            0x0020'0000;    // PC stack full
	static constexpr uint32_t PCEM =            0x0040'0000;    // PC stack empty
	static constexpr uint32_t SSOV =            0x0080'0000;    // Status stack overflow
	static constexpr uint32_t SSEM =            0x0100'0000;    // Status stack empty
	static constexpr uint32_t LSOV =            0x0200'0000;    // Loop stacks overflow
	static constexpr uint32_t LSEM =            0x0400'0000;    // Loop stacks empty

	// MODE1 flags
	static constexpr uint32_t MODE1_BR8 =       0x0000'0001;    // Bit-reverse for I8
	static constexpr uint32_t MODE1_BR0 =       0x0000'0002;    // Bit-reverse for I0
	static constexpr uint32_t MODE1_SRCU =      0x0000'0004;    // Alternate register select for computational units
	static constexpr uint32_t MODE1_SRD1H =     0x0000'0008;    // DAG alternate register select (7-4)
	static constexpr uint32_t MODE1_SRD1L =     0x0000'0010;    // DAG alternate register select (3-0)
	static constexpr uint32_t MODE1_SRD2H =     0x0000'0020;    // DAG alternate register select (15-12)
	static constexpr uint32_t MODE1_SRD2L =     0x0000'0040;    // DAG alternate register select (11-8)
	static constexpr uint32_t MODE1_SRRFH =     0x0000'0080;    // Register file alternate select for R(15-8)
	static constexpr uint32_t MODE1_SRRFL =     0x0000'0400;    // Register file alternate select for R(7-0)
	static constexpr uint32_t MODE1_NESTM =     0x0000'0800;    // Interrupt nesting enable
	static constexpr uint32_t MODE1_IRPTEN =    0x0000'1000;    // Global interrupt enable
	static constexpr uint32_t MODE1_ALUSAT =    0x0000'2000;    // Enable ALU fixed-point saturation
	static constexpr uint32_t MODE1_SSE =       0x0000'4000;    // Enable short word sign extension
	static constexpr uint32_t MODE1_TRUNCATE =  0x0000'8000;    // (1) Floating-point truncation / (0) round to nearest
	static constexpr uint32_t MODE1_RND32 =     0x0001'0000;    // (1) 32-bit floating-point rounding / (0) 40-bit rounding
	static constexpr uint32_t MODE1_CSEL =      0x0006'0000;    // CSelect

	// MODE2 flags
	static constexpr uint32_t MODE2_IRQ0E =     0x0000'0001;    // IRQ0 (1) Edge sens. / (0) Level sens.
	static constexpr uint32_t MODE2_IRQ1E =     0x0000'0002;    // IRQ1 (1) Edge sens. / (0) Level sens.
	static constexpr uint32_t MODE2_IRQ2E =     0x0000'0004;    // IRQ2 (1) Edge sens. / (0) Level sens.
	static constexpr uint32_t MODE2_CADIS =     0x0000'0010;    // Cache disable
	static constexpr uint32_t MODE2_TIMEN =     0x0000'0020;    // Timer enable
	static constexpr uint32_t MODE2_BUSLK =     0x0000'0040;    // External bus lock
	static constexpr uint32_t MODE2_FLG0O =     0x0000'8000;    // FLAG0 (1) Output / (0) Input
	static constexpr uint32_t MODE2_FLG1O =     0x0001'0000;    // FLAG1 (1) Output / (0) Input
	static constexpr uint32_t MODE2_FLG2O =     0x0002'0000;    // FLAG2 (1) Output / (0) Input
	static constexpr uint32_t MODE2_FLG3O =     0x0004'0000;    // FLAG3 (1) Output / (0) Input
	static constexpr uint32_t MODE2_CAFRZ =     0x0008'0000;    // Cache freeze


	struct cfuncs;

	using opcode_func = void (adsp21062_device::*)();
	// A predecoded instruction: called with its program memory cell, it executes the word there. See sharcfast.hxx.
	struct pm_cell;
	using fast_op = void (*)(adsp21062_device *, pm_cell *);
	struct SHARC_OP
	{
		uint32_t op_mask;
		uint32_t op_bits;
		opcode_func handler;
		fast_op fast;	// the same handler, callable as a fast_op
	};

	// The 48-bit view of block 0 (0x8000-0x9FFF): each word with the handler that executes it as an instruction.
	// A write puts the decoder back, so data and rewritten code cost one more store and nothing else.
	struct pm_cell
	{
		uint64_t word;	// the 48 bits, and above them what the decoder noted (PM_SIMPLE)
		fast_op fn;
	};
	pm_cell pmem[0x2000];
	static constexpr uint64_t PM_SIMPLE = 1ULL << 63;	// the instruction is simple, see decode_fast


	union SHARC_REG
	{
		int32_t r;
		float f;
	};

	struct SHARC_DMA_REGS
	{
		uint32_t control;
		uint32_t int_index;
		uint32_t int_modifier;
		uint32_t int_count;
		uint32_t chain_ptr;
		uint32_t gen_purpose;
		uint32_t ext_index;
		uint32_t ext_modifier;
		uint32_t ext_count;
	};

	struct SHARC_DMA_OP
	{
		uint32_t src;
		uint32_t dst;
		uint32_t chain_ptr;
		int32_t src_modifier;
		int32_t dst_modifier;
		int32_t src_count;
		int32_t dst_count;
		int32_t pmode;
		int32_t chained_direction;
		emu_timer *timer;
		bool active;
		bool chained;
	};




	static const SHARC_OP s_sharc_opcode_table[];
	static const size_t s_num_ops;

	static const uint32_t recips_mantissa_lookup[128];
	static const uint32_t rsqrts_mantissa_lookup[128];



	sharc_internal_state *m_core;

	sharc_boot_mode m_boot_mode;


	struct { void select(int) {} void disable() {} } m_dm_short_view;
	struct flag_cb { adsp21062_device *d; int n; void operator()(int v) const { if (d->flag_out) d->flag_out(n, v); } } m_flag_out_cb[4];

	opcode_func m_sharc_op[512];
	fast_op m_sharc_fast[512];	// m_sharc_op as fast_ops: what an instruction without a specialised handler decodes to

	std::unique_ptr<sharc_internal_state> m_heap_core;
	uint8_t m_flag_pending_val[4];
	bool m_write_stalled_pending_val;
	bool m_flag_pending[4];
	bool m_write_stalled_pending;
	bool m_input_update_pending;
	bool m_enable_drc = false;

	static std::string disassemble_one(uint32_t pc, uint64_t opcode) ATTR_COLD;
	void build_opcode_table() ATTR_COLD;


	inline void CHANGE_PC(uint32_t newpc);
	inline void CHANGE_PC_DELAYED(uint32_t newpc);
	void sharc_iop_delayed_w(uint32_t reg, uint32_t data, int cycles);
	// Internal RAM (block 0 normal words: the upper 32 bits of a 48-bit word; block 1 normal words: two short words) is
	// handled inline: almost every DSP instruction reads or writes it, and the out-of-line decode cost more than the
	// instruction itself. Everything else (IOP registers, short words, external memory) goes through the *_slow path.
	uint32_t pm_read32(uint32_t address) { return dm_read32(address); }
	void pm_write32(uint32_t address, uint32_t data) { dm_write32(address, data); }
	ATTR_NOINLINE uint64_t pm_read48(uint32_t address);
	ATTR_NOINLINE void pm_write48(uint32_t address, uint64_t data);
	uint32_t dm_read32(uint32_t a)
	{
		if (const uint32_t o = a - 0xC000; o < 0x2000)
			return blk[1][o * 2] | (uint32_t(blk[1][o * 2 + 1]) << 16);
		if (const uint32_t o = a - 0x8000; o < 0x2000)
			return uint32_t(pmem[o].word >> 16);
		return dm_read32_slow(a);
	}
	void dm_write32(uint32_t a, uint32_t d)
	{
		if (a < watch_lo || a >= watch_hi)
		{
			if (const uint32_t o = a - 0xC000; o < 0x2000)
			{
				blk[1][o * 2] = uint16_t(d);
				blk[1][o * 2 + 1] = uint16_t(d >> 16);
				return;
			}
			if (const uint32_t o = a - 0x8000; o < 0x2000)
			{
				pmem[o].word = (pmem[o].word & 0xffff) | (uint64_t(d) << 16);
				pmem[o].fn = &adsp21062_device::fop_decode;
				return;
			}
		}
		dm_write32_slow(a, d);
	}
	ATTR_NOINLINE uint32_t dm_read32_slow(uint32_t address);
	ATTR_NOINLINE void dm_write32_slow(uint32_t address, uint32_t data);
	void schedule_chained_dma_op(int channel, uint32_t dma_chain_ptr, int chained_direction);
	void schedule_dma_op(int channel, uint32_t src, uint32_t dst, int src_modifier, int dst_modifier, int src_count, int dst_count, int pmode);
	void dma_op(int channel);
	void sharc_dma_callback(int param);
	void sharc_dma_exec(int channel);
	void dma_run_cycle(int channel);
	void add_systemreg_write_latency_effect(int sysreg, uint32_t data, uint32_t prev_data);
	void systemreg_write_latency_effect();
	inline uint32_t GET_UREG(int ureg);	// R0-R15 inline, the rest in *_slow
	inline void SET_UREG(int ureg, uint32_t data);
	ATTR_NOINLINE uint32_t GET_UREG_slow(int ureg);
	ATTR_NOINLINE void SET_UREG_slow(int ureg, uint32_t data);
	void SHIFT_OPERATION_IMM(int shiftop, int data, int rn, int rx);
	ATTR_NOINLINE void COMPUTE(uint32_t opcode);
	ATTR_FORCE_INLINE void compute_fast(uint32_t opcode);	// the float multiply/add forms inline, the rest in COMPUTE
	void check_interrupts();
	void PUSH_PC();
	uint32_t POP_PC();
	uint32_t TOP_PC();
	void PUSH_LOOP();
	void POP_LOOP();
	void PUSH_STATUS_STACK();
	void POP_STATUS_STACK();
	inline int IF_CONDITION_CODE(int cond);	// TRUE (the usual case) inline, the rest in *_slow
	ATTR_NOINLINE int IF_CONDITION_CODE_slow(int cond);
	int DO_CONDITION_CODE(int cond);
	void sharcop_compute_dreg_dm_dreg_pm();
	void sharcop_compute();
	void sharcop_compute_ureg_dmpm_premod();
	void sharcop_compute_ureg_dmpm_postmod();
	void sharcop_compute_dm_to_dreg_immmod();
	void sharcop_compute_dreg_to_dm_immmod();
	void sharcop_compute_pm_to_dreg_immmod();
	void sharcop_compute_dreg_to_pm_immmod();
	void sharcop_compute_ureg_to_ureg();
	void sharcop_imm_shift_dreg_dmpm();
	void sharcop_imm_shift();
	void sharcop_compute_modify();
	void sharcop_direct_call();
	void sharcop_direct_jump();
	void sharcop_relative_call();
	void sharcop_relative_jump();
	void sharcop_indirect_jump();
	void sharcop_indirect_call();
	void sharcop_relative_jump_compute();
	void sharcop_relative_call_compute();
	void sharcop_indirect_jump_compute_dreg_dm();
	void sharcop_relative_jump_compute_dreg_dm();
	void sharcop_rts();
	void sharcop_rti();
	void sharcop_do_until_counter_imm();
	void sharcop_do_until_counter_ureg();
	void sharcop_do_until();
	void sharcop_dm_to_ureg_direct();
	void sharcop_ureg_to_dm_direct();
	void sharcop_pm_to_ureg_direct();
	void sharcop_ureg_to_pm_direct();
	void sharcop_dm_to_ureg_indirect();
	void sharcop_ureg_to_dm_indirect();
	void sharcop_pm_to_ureg_indirect();
	void sharcop_ureg_to_pm_indirect();
	void sharcop_imm_to_dmpm();
	void sharcop_imm_to_ureg();
	void sharcop_sysreg_bitop();
	void sharcop_modify();
	void sharcop_bit_reverse();
	void sharcop_push_pop_stacks();
	void sharcop_nop();
	void sharcop_idle();
	[[noreturn]] void sharcop_unimplemented() ATTR_COLD;

	// Predecoded handlers (sharcfast.hxx)
	template <auto F> static void fop_old(adsp21062_device *d, pm_cell *cell);	// a sharcop_* handler as a fast_op
	template <auto F> static void fop_call(adsp21062_device *d, pm_cell *cell);	// a fop_* member as a fast_op
	static void fop_decode(adsp21062_device *d, pm_cell *cell);
	static void fop_unimplemented(adsp21062_device *d, pm_cell *cell);
	fast_op decode_fast(uint64_t op, bool &_simple) const;
	template <int K> ATTR_FORCE_INLINE void compute_k(uint32_t opcode);
	template <int K, bool T> ATTR_FORCE_INLINE void fop_compute(uint64_t op);
	template <int K, bool DMD, bool PMD> ATTR_FORCE_INLINE void fop_dm_pm(uint64_t op);
	template <int K, bool POST, bool G, bool D, bool DREG> ATTR_FORCE_INLINE void fop_ureg_dmpm(uint64_t op);
	template <int K, bool PM, bool WR, bool U> ATTR_FORCE_INLINE void fop_immmod(uint64_t op);
	template <int K, bool SD, bool DD> ATTR_FORCE_INLINE void fop_ureg2ureg(uint64_t op);
	// ... and their leaf forms: data registers, internal RAM and the inline compute operations only
	ATTR_FORCE_INLINE uint32_t ram_read(uint32_t a) const;
	ATTR_FORCE_INLINE void ram_write(uint32_t a, uint32_t v);
	static ATTR_FORCE_INLINE bool fmul_plain(uint32_t x, uint32_t y, uint32_t &r, uint32_t &a);
	template <bool Sub> static ATTR_FORCE_INLINE bool faddsub_plain(uint32_t x, uint32_t y, uint32_t &r, uint32_t &a);
	template <int K> static ATTR_FORCE_INLINE bool compute_plain(sharc_internal_state &c, uint32_t opcode);
	template <class DAG> static ATTR_FORCE_INLINE void post_modify(DAG &dag, int i, uint32_t mod);
	template <int K> static void lop_compute(adsp21062_device *d, pm_cell *cell);
	template <int K, bool DMD, bool PMD> static void lop_dm_pm(adsp21062_device *d, pm_cell *cell);
	template <int K, bool POST, bool G, bool D> static void lop_dreg_dmpm(adsp21062_device *d, pm_cell *cell);
	template <int K, bool PM, bool WR, bool U> static void lop_immmod(adsp21062_device *d, pm_cell *cell);
	template <int K> static void lop_dreg2dreg(adsp21062_device *d, pm_cell *cell);
	ATTR_NOINLINE bool run_simple();

	// Float add/subtract/multiply without side effects: return the result and OR the ASTAT/STKY bits they raise into
	// _a/_s, so the hot compute forms update ASTAT/STKY once per instruction instead of once per flag.
	template <bool Sub> static ATTR_FORCE_INLINE uint32_t faddsub_bits(uint32_t _x, uint32_t _y, bool _trunc, uint32_t &_a, uint32_t &_s);
	static ATTR_FORCE_INLINE uint32_t fmul_bits(uint32_t _x, uint32_t _y, uint32_t &_a, uint32_t &_s);
	ATTR_FORCE_INLINE void set_flags(uint32_t _clear, uint32_t _a, uint32_t _s);

	// ALU helpers
	inline SHARC_REG FADD(int fx, int fy);
	inline SHARC_REG FSUB(int fx, int fy);
	inline SHARC_REG FAVG(int fx, int fy);
	inline SHARC_REG FABS(int fx);
	inline SHARC_REG FMIN(int fx, int fy);
	inline SHARC_REG FMAX(int fx, int fy);
	inline std::pair<SHARC_REG, SHARC_REG> FADD_FSUB(int fx, int fy);
	inline uint32_t SCALB(SHARC_REG fx, int ry);

	// Multiplier helpers
	inline SHARC_REG FMUL(int fx, int fy);

	// ALU fixed-point
	inline void compute_add(int rn, int rx, int ry);
	inline void compute_sub(int rn, int rx, int ry);
	inline void compute_add_ci(int rn, int rx, int ry);
	inline void compute_sub_ci(int rn, int rx, int ry);
	inline void compute_comp(int rx, int ry);
	inline void compute_add_ci(int rn, int rx);
	inline void compute_sub_ci(int rn, int rx);
	inline void compute_inc(int rn, int rx);
	inline void compute_dec(int rn, int rx);
	inline void compute_neg(int rn, int rx);
	inline void compute_abs(int rn, int rx);
	inline void compute_pass(int rn, int rx);
	inline void compute_and(int rn, int rx, int ry);
	inline void compute_or(int rn, int rx, int ry);
	inline void compute_xor(int rn, int rx, int ry);
	inline void compute_not(int rn, int rx);
	inline void compute_min(int rn, int rx, int ry);
	inline void compute_max(int rn, int rx, int ry);
	inline void compute_clip(int rn, int rx, int ry);

	// ALU floating-point
	ATTR_FORCE_INLINE void compute_fadd(int fn, int fx, int fy);
	ATTR_FORCE_INLINE void compute_fsub(int fn, int fx, int fy);
	inline void compute_fadd_abs(int fn, int fx, int fy);
	inline void compute_fsub_abs(int fn, int fx, int fy);
	inline void compute_favg(int fn, int fx, int fy);
	inline void compute_fcomp(int fx, int fy);
	inline void compute_fneg(int fn, int fx);
	inline void compute_fabs(int fn, int fx);
	inline void compute_fpass(int fn, int fx);
	inline void compute_scalb(int fn, int fx, int ry);
	inline void compute_logb(int rn, int fx);
	inline void compute_fix_scaled(int rn, int fx, int ry);
	inline void compute_fix(int rn, int fx);
	inline void compute_float_scaled(int fn, int rx, int ry);
	inline void compute_float(int fn, int rx);
	inline void compute_recips(int fn, int fx);
	inline void compute_rsqrts(int fn, int fx);
	inline void compute_fcopysign(int fn, int fx, int fy);
	inline void compute_fmin(int fn, int fx, int fy);
	inline void compute_fmax(int fn, int fx, int fy);
	inline void compute_fclip(int fn, int fx, int fy);

	// Multiplier
	inline void compute_mul_uuin(int rn, int rx, int ry);
	inline void compute_mul_ssin(int rn, int rx, int ry);
	inline uint32_t compute_mrf_plus_mul_ssin(int rx, int ry);
	inline uint32_t compute_mrb_plus_mul_ssin(int rx, int ry);
	ATTR_FORCE_INLINE void compute_fmul(int fn, int fx, int fy);
	void compute_mul_generic(int op, int rn, int rx, int ry);
	void compute_multi_fixed(int multiop, int rm, int rxm, int rym, int ra, int rxa, int rya);
	void compute_avg_fixed(int rn, int rx, int ry);
	void compute_trunc(int rn, uint32_t fbits, bool);
	void compute_rnd(int rn, int rx);
	void compute_mant(int rn, int rx);

	// Dual add/subtract
	inline void compute_dual_add_sub(int ra, int rs, int rx, int ry);
	inline void compute_dual_fadd_fsub(int fa, int fs, int fx, int fy);

	// Fixed-Point multiply/accumulate and add, subtract or average
	inline void compute_mul_ssfr_add(int rm, int rxm, int rym, int ra, int rxa, int rya);
	inline void compute_mul_ssfr_sub(int rm, int rxm, int rym, int ra, int rxa, int rya);

	// Floating-Point multiplication and ALU operation
	ATTR_FORCE_INLINE void compute_fmul_fadd(int fm, int fxm, int fym, int fa, int fxa, int fya);
	ATTR_FORCE_INLINE void compute_fmul_fsub(int fm, int fxm, int fym, int fa, int fxa, int fya);
	inline void compute_fmul_float_scaled(int fm, int fxm, int fym, int fa, int rxa, int rya);
	inline void compute_fmul_fix_scaled(int fm, int fxm, int fym, int ra, int fxa, int rya);
	inline void compute_fmul_favg(int fm, int fxm, int fym, int fa, int fxa, int fya);
	inline void compute_fmul_fabs(int fm, int fxm, int fym, int fa, int fxa);
	inline void compute_fmul_fmax(int fm, int fxm, int fym, int fa, int fxa, int fya);
	inline void compute_fmul_fmin(int fm, int fxm, int fym, int fa, int fxa, int fya);

	// Multiplication and dual add/subtract
	inline void compute_fmul_dual_fadd_fsub(int fm, int fxm, int fym, int fa, int fs, int fxa, int fya);

	inline void compute_multi_mr_to_reg(int ai, int rk);
	inline void compute_multi_reg_to_mr(int ai, int rk);

};


#endif

