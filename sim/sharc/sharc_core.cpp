// Standalone ADSP-21065L core built from MAME's ADSP-2106x interpreter (BSD-3-Clause, Ville Linde).
// This file replaces MAME's device glue (sharc.cpp): memory map, reset, run loop and interrupts.
#include "emu.h"
#include "sharc.h"
#include "sharc_dasm.h"
#include "sharcinternal.ipp"

adsp21062_device::adsp21062_device()
	: m_boot_mode(BOOT_MODE_NOBOOT)
{
	m_heap_core = std::make_unique<sharc_internal_state>();
	m_core = m_heap_core.get();
	memset(m_core, 0, sizeof(sharc_internal_state));
	for (int i = 0; i < 4; i++) m_flag_out_cb[i] = { this, i };
	for (auto &op : m_core->dma_op) op.timer = new emu_timer;
	m_core->delayed_iop_timer = new emu_timer;
	m_core->fp_const.k0_0 = 0.0F;
	m_core->fp_const.k0_5 = 0.5F;
	m_core->fp_const.k1_0 = 1.0F;
	m_core->fp_const.k2_0 = 2.0F;
	m_flag_pending[0] = m_flag_pending[1] = m_flag_pending[2] = m_flag_pending[3] = false;
	m_write_stalled_pending = m_input_update_pending = false;
	for (auto &cell : pmem) cell = { 0, &adsp21062_device::fop_decode };
	build_opcode_table();
}

adsp21062_device::~adsp21062_device()
{
	for (auto &op : m_core->dma_op) delete op.timer;
	delete m_core->delayed_iop_timer;
}

uint32_t adsp21062_device::pc() const { return m_core->pc; }
uint32_t adsp21062_device::imask() const { return m_core->imask; }
uint32_t adsp21062_device::mode2() const { return m_core->mode2; }
uint32_t adsp21062_device::reg(int i) const { return uint32_t(m_core->r[i].r); }
uint64_t adsp21062_device::mrf() const { return m_core->mrf; }

std::string adsp21062_device::disassemble_one(uint32_t pc, uint64_t opcode)
{
	std::ostringstream stream;
	sharc_disassembler().disassemble_one(stream, pc, opcode);
	return stream.str();
}

std::string adsp21062_device::disasm(uint32_t pc) { return disassemble_one(pc, pm_read48(pc)); }

void adsp21062_device::CHANGE_PC(uint32_t newpc)
{
	m_core->pc = newpc;
	m_core->daddr = newpc;
	m_core->faddr = newpc + 1;
	m_core->nfaddr = newpc + 2;
}

void adsp21062_device::CHANGE_PC_DELAYED(uint32_t newpc)
{
	m_core->nfaddr = newpc;
	m_core->delay_slot1 = m_core->pc;
	m_core->delay_slot2 = m_core->daddr;
}

void adsp21062_device::sharc_iop_delayed_w(uint32_t reg, uint32_t data, int)
{
	m_core->iop_delayed_reg = reg;
	m_core->iop_delayed_data = data;
}

// ---------------------------------------------------------------------------------------------
// 21065L internal memory. Block 0: normal words 0x8000-0x9FFF, short words 0x10000-0x13FFF.
// Block 1: normal words 0xC000-0xDFFF, short words 0x18000-0x1BFFF. 48-bit words live in pmem
// for block 0. Normal word n of a block is short words 2n (low half) and 2n+1 (high half).

static inline int blk_of(uint32_t a, uint32_t &off)
{
	if (a >= 0x8000 && a < 0xA000) { off = (a - 0x8000) * 2; return 0; }
	if (a >= 0xC000 && a < 0xE000) { off = (a - 0xC000) * 2; return 1; }
	return -1;
}

uint32_t adsp21062_device::dm_read32_slow(uint32_t a)
{
	if (a < 0x100) return iop_r(a);
	if (a >= 0x8000 && a < 0xA000) return uint32_t(pmem[a - 0x8000].word >> 16);   // 32-bit data in 48-bit block 0: upper 32 bits
	uint32_t off;
	int b = blk_of(a, off);
	if (b >= 0) return blk[b][off] | (uint32_t(blk[b][off + 1]) << 16);
	if (a >= 0x10000 && a < 0x14000) { uint16_t v = blk[0][a - 0x10000]; return sse ? uint32_t(int32_t(int16_t(v))) : v; }
	if (a >= 0x18000 && a < 0x1C000) { uint16_t v = blk[1][a - 0x18000]; return sse ? uint32_t(int32_t(int16_t(v))) : v; }
	if (a >= 0x20000 && ext_r) return ext_r(a);
	return 0;
}

void adsp21062_device::dm_write32_slow(uint32_t a, uint32_t d)
{
	if (a < 0x100) { iop_w(a, d); return; }
	if (watch_lo <= a && a < watch_hi && watch) watch(a, d, m_core->pc);
	if (a >= 0x8000 && a < 0xA000)
	{
		pm_cell &cell = pmem[a - 0x8000];
		cell = { (cell.word & 0xffff) | (uint64_t(d) << 16), &adsp21062_device::fop_decode };
		return;
	}
	uint32_t off;
	int b = blk_of(a, off);
	if (b >= 0) { blk[b][off] = uint16_t(d); blk[b][off + 1] = uint16_t(d >> 16); return; }
	if (a >= 0x10000 && a < 0x14000) { blk[0][a - 0x10000] = uint16_t(d); return; }
	if (a >= 0x18000 && a < 0x1C000) { blk[1][a - 0x18000] = uint16_t(d); return; }
	if (a >= 0x20000 && ext_w) ext_w(a, d);
}

uint64_t adsp21062_device::pm_read48(uint32_t a)
{
	if (a >= 0x8000 && a < 0xA000) return pmem[a - 0x8000].word & 0xffffffffffffULL;
	if (a >= 0x20000 && ext_r) return uint64_t(ext_r(a)) << 16;   // external code: 32-bit fetch, low 16 bits zero
	return 0;
}

void adsp21062_device::pm_write48(uint32_t a, uint64_t d)
{
	if (a >= 0x8000 && a < 0xA000) { pmem[a - 0x8000] = { d & 0xffffffffffffULL, &adsp21062_device::fop_decode }; return; }
	if (a >= 0x20000 && ext_w) ext_w(a, uint32_t(d >> 16));
}

uint32_t adsp21062_device::iop_r(offs_t r)
{
	r &= 0xff;
	uint32_t v = iop[r];
	if (r == 0x37) v = m_core->dma_status;
	return iop_rd ? iop_rd(r, v) : v;
}

void adsp21062_device::iop_w(offs_t r, uint32_t d)
{
	r &= 0xff;
	iop[r] = d;
	if (r == 0x00) m_core->syscon = d;
	if (iop_wr) iop_wr(r, d);
}

// ---------------------------------------------------------------------------------------------

void adsp21062_device::build_opcode_table()
{
	for (int i = 0; i < int(std::size(m_sharc_op)); i++)
	{
		m_sharc_op[i] = &adsp21062_device::sharcop_unimplemented;
		m_sharc_fast[i] = &adsp21062_device::fop_unimplemented;
		const uint16_t op = i << 7;
		for (size_t j = 0; j < s_num_ops; j++)
			if ((s_sharc_opcode_table[j].op_mask & op) == s_sharc_opcode_table[j].op_bits)
			{
				m_sharc_op[i] = s_sharc_opcode_table[j].handler;
				m_sharc_fast[i] = s_sharc_opcode_table[j].fast;
				break;
			}
	}
}

void adsp21062_device::reset(uint32_t pc)
{
	m_core->pc = pc;
	m_core->extdma_shift = 0;
	m_core->daddr = pc + 1;
	m_core->faddr = pc + 2;
	m_core->nfaddr = pc + 3;
	m_core->idle = 0;
	m_core->mode1 = 0;
	m_core->mode2 &= 0xf0000000;
	m_core->astat &= FLG0 | FLG1 | FLG2 | FLG3;
	m_core->stky = PCEM | SSEM | LSEM;
	m_core->irptl = 0;
	m_core->imask = 0x0003;
	m_core->ustat1 = m_core->ustat2 = 0;
	m_core->pcstkp = 0;
	m_core->lstkp = 0;
	m_core->pcstk = 0x00ffffff;
	m_core->curlcntr = 0xffffffff;
	m_core->lcntr = m_core->lcstack[0];
	m_core->laddr.unpack(0xffffffff);
	m_core->status_stkp = 0;
	m_core->interrupt_active = 0;
	m_core->syscon = 0x00000010;
	m_core->iop_write_num = 0;
	m_core->iop_data = 0;
	m_core->systemreg_latency_reg = -1;
}

void adsp21062_device::set_irq_line(int bit, bool state)
{
	if (state) m_core->irq_pending |= 1u << bit;
	else m_core->irq_pending &= ~(1u << bit);
}

void adsp21062_device::set_flag_input(int flag_num, int state) { m_core->flag[flag_num] = state ? 1 : 0; }
void adsp21062_device::write_stall(int state) { m_core->write_stalled = state != 0; }

void adsp21062_device::check_interrupts()
{
	if ((m_core->imask & m_core->irq_pending) && (m_core->mode1 & MODE1_IRPTEN) && !m_core->interrupt_active &&
		m_core->pc != m_core->delay_slot1 && m_core->pc != m_core->delay_slot2)
	{
		int which = 0;
		uint32_t pend = m_core->imask & m_core->irq_pending;
		while (!BIT(pend, which)) which++;

		PUSH_PC();
		if (m_core->idle)
			m_core->pcstk = m_core->pc + 1;
		else
			m_core->pcstk = m_core->daddr;

		m_core->irptl |= 1 << which;
		if (which >= 6 && which <= 8)
			PUSH_STATUS_STACK();

		CHANGE_PC(vector_base + which * 4);
		m_core->active_irq_num = which;
		m_core->irq_pending &= ~(1 << which);
		m_core->interrupt_active = 1;
	}
}

void adsp21062_device::fop_unimplemented(adsp21062_device *d, pm_cell *cell)
{
	d->m_core->opcode = cell->word & 0xffffffffffffULL;
	d->sharcop_unimplemented();
}

// Runs of simple instructions (see decode_fast), started with the pipeline in sequence, no delayed MODE1 write and no
// interrupt that could be taken: none of them can change what run() checks around every instruction, so here those
// checks are made once per run. A run ends before the idle address, at anything that is not simple and as soon as an
// interrupt line changes. A counter loop's end is handled here, so that short loops stay in the run. False if not
// even one instruction was simple.
bool adsp21062_device::run_simple()
{
	sharc_internal_state &c = *m_core;
	const uint32_t pending = uint32_t(c.irq_pending);
	const uint32_t budget = uint32_t(c.icount);
	uint32_t at = c.daddr;	// the next instruction
	uint32_t m = 0;			// instructions done
	// ASTAT as it was before each of the last three instructions, the newest at (m - 1) & 3
	uint32_t before[4] = { 0, c.astat_old_old_old, c.astat_old_old, c.astat_old };
	for (;;)
	{
		const uint32_t o = at - 0x8000;
		if (o >= 0x2000) break;
		// straight ahead, up to the idle address or the loop end
		uint32_t n = std::min(budget - m, 0x2000 - o);
		if (const uint32_t d = idle_pc - at; d < n) n = d;
		if (const uint32_t d = c.laddr.addr - at; d < n) n = d;
		pm_cell *cell = &pmem[o];
		uint32_t k = 0;
		while (k < n && (cell->word & PM_SIMPLE))
		{
			before[(m + k) & 3] = c.astat;
			c.pc = at + k;
			cell->fn(this, cell);
			++k;
			++cell;
			if (uint32_t(c.irq_pending) != pending) break;
		}
		m += k;
		at += k;
		// the last instruction of a counter loop: count, then leave the loop or go back to its top
		if (k != n || m == budget || uint32_t(c.irq_pending) != pending || at != c.laddr.addr || at == idle_pc ||
			(c.stky & LSEM) || c.laddr.loop_type == 0 || !(cell->word & PM_SIMPLE))
			break;
		before[m & 3] = c.astat;
		if (--c.curlcntr == 0)
		{
			POP_LOOP();
			POP_PC();
			c.pc = at++;
		}
		else
			c.pc = at = TOP_PC();	// as CHANGE_PC() leaves it: the instruction runs with the loop top as its pc
		cell->fn(this, cell);
		++m;
		if (uint32_t(c.irq_pending) != pending) break;
	}
	if (m == 0)
		return false;
	c.daddr = at;
	c.faddr = at + 1;
	c.nfaddr = at + 2;
	c.astat_old = before[(m - 1) & 3];
	c.astat_old_old = before[(m - 2) & 3];
	c.astat_old_old_old = before[(m - 3) & 3];
	c.icount -= int(m);
	if (c.irq_pending != 0) check_interrupts();
	return true;
}

void adsp21062_device::run(int cycles)
{
	sharc_internal_state &c = *m_core;
	c.icount = cycles;
	if (c.idle && c.irq_pending == 0) { c.icount = 0; return; }
	if (c.irq_pending != 0) { check_interrupts(); c.idle = 0; }

	const bool tracing = bool(trace);	// a debug hook: set or cleared between slices
	while (c.icount > 0 && !c.idle)
	{
		// Runs of simple instructions go through run_simple() when no branch is in flight, no MODE1 write is pending
		// and no interrupt could be taken
		if (!tracing && c.systemreg_latency_cycles <= 0 && c.faddr == c.daddr + 1 && c.nfaddr == c.daddr + 2 &&
			!((c.imask & c.irq_pending) && (c.mode1 & MODE1_IRPTEN) && !c.interrupt_active) &&
			c.daddr - 0x8000 < 0x2000 && (pmem[c.daddr - 0x8000].word & PM_SIMPLE) && run_simple())
			continue;

		if (c.daddr == idle_pc && c.irq_pending == 0 && idle_ok && idle_ok()) { c.icount = 0; break; }
		const uint32_t pc = c.pc = c.daddr;
		c.daddr = c.faddr;
		c.faddr = c.nfaddr;
		c.nfaddr++;

		c.astat_old_old_old = c.astat_old_old;
		c.astat_old_old = c.astat_old;
		c.astat_old = c.astat;

		if (tracing && trace) [[unlikely]] trace(pc);

		if (pc == c.laddr.addr && !(c.stky & LSEM))
		{
			switch (c.laddr.loop_type)
			{
			case 0:
				if ((pc - TOP_PC()) > 2)
					c.astat = c.astat_old_old_old;
				if (DO_CONDITION_CODE(c.laddr.code)) { POP_LOOP(); POP_PC(); }
				else CHANGE_PC(TOP_PC());
				c.astat = c.astat_old;
				break;
			case 1: case 2: case 3:
				--c.curlcntr;
				if (c.curlcntr == 0) { POP_LOOP(); POP_PC(); }
				else CHANGE_PC(TOP_PC());
				break;
			}
		}

		// Internal program memory runs predecoded (sharcfast.hxx); code anywhere else is decoded as it goes.
		if (const uint32_t o = pc - 0x8000; o < 0x2000) [[likely]]
		{
			pm_cell &cell = pmem[o];
			cell.fn(this, &cell);
		}
		else
		{
			c.opcode = pm_read48(pc);
			(this->*m_sharc_op[(c.opcode >> 39) & 0x1ff])();
		}

		if (c.systemreg_latency_cycles > 0)
		{
			--c.systemreg_latency_cycles;
			if (c.systemreg_latency_cycles <= 0)
				systemreg_write_latency_effect();
		}

		if (c.irq_pending != 0) check_interrupts();

		// A conditional jump to itself (the kernel's wait for the host at 0x80D7, IF NOT FLAG1_IN JUMP) changes no state:
		// every repeat until the end of the slice is the same, as nothing outside the DSP changes during run() and an
		// interrupt that was not taken now will not be taken on a repeat. Skip them. Not when a delayed system register
		// write is pending, at a loop end, or when tracing.
		if (c.daddr == pc) [[unlikely]]
		{
			const uint64_t opcode = pc - 0x8000 < 0x2000 ? pmem[pc - 0x8000].word : c.opcode;
			if (c.icount > 4 && ((opcode >> 39) & 0x1ff) == 0x0c &&
				(opcode & 0xffffff) == pc && !(opcode & (1ULL << 38 | 1ULL << 26 | 1ULL << 24)) &&
				c.systemreg_latency_cycles <= 0 && ((c.stky & LSEM) || pc != c.laddr.addr) && !(tracing && trace))
			{
				c.astat_old_old_old = c.astat_old_old = c.astat_old = c.astat;	// as after 3+ repeats
				c.icount = 1;
			}
		}
		--c.icount;
	}
}

#include "sharcdma.hxx"
#include "sharcops.hxx"
#include "sharcfast.hxx"
