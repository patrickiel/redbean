#include "poddsp.h"
#include <algorithm>
#include <cstdio>
#include <iterator>

// DMA chain-pointer registers the kernel programs, with the IRPTL bit raised when a TCB with PCI finishes.
// 0x63: SPORT0 receive (ping-pong, PCI) -> bit 10, the audio block interrupt.
PodDsp::PodDsp() : sdram(1 << 20)
{
	dma[0] = { 0x63, 0, 0, 0, 0, false, true, 10 };   // SPORT0 RX
	dma[1] = { 0x53, 0, 0, 0, 0, false, false, 12 };  // SPORT0 TX
	dma[2] = { 0x6B, 0, 0, 0, 0, false, true, 11 };   // SPORT1 RX
	dma[3] = { 0x7B, 0, 0, 0, 0, false, false, 13 };  // SPORT1 TX

	cpu.ext_r = [this](uint32_t a) -> uint32_t {
		if (a >= 0x01000000 && a < 0x01080000)
		{
			if (onFlashRead) onFlashRead(a);
			return flashRead(a - 0x01000000);
		}
		if (a >= 0x02000000 && a < 0x02000000 + sdram.size()) return sdram[a - 0x02000000];
		if (a == 0x00200000)
		{
			uint32_t v = latch;
			latchFull = false;
			if (!hostQ.empty()) { latch = hostQ.front(); hostQ.pop_front(); latchFull = true; cpu.set_irq_line(8, true); }
			return v;
		}
		return 0;
	};
	cpu.ext_w = [this](uint32_t a, uint32_t v) {
		if (a >= 0x02000000 && a < 0x02000000 + sdram.size()) { sdram[a - 0x02000000] = v; return; }
		if (a >= 0x01000000 && a < 0x01080000) { if (onFlashWrite) onFlashWrite(a, v); flashWrite(a - 0x01000000, uint16_t(v)); return; }
		if (a == 0x00200000) { if (onDspByte) onDspByte(uint8_t(v)); return; }
	};
	cpu.iop_wr = [this](uint32_t r, uint32_t v) {
		for (auto &d : dma)
			if (r == d.cpReg) loadTcb(d, v);
	};
	cpu.iop_rd = [this](uint32_t r, uint32_t v) -> uint32_t {
		if (r == 0x2F) return v | 0x40;   // IOSTAT FLAG10 input high: board ready, unmutes the output (kernel 0x95B5/0x95D7)
		if (r == 0xE1 || r == 0xF1) return (v & 1) ? (v | 0xC0000000u) : v;   // SRCTLx: RX buffer full once enabled
		for (auto &d : dma)   // live DMA registers: II = CP-3, IM = CP-2, C = CP-1
		{
			if (r == d.cpReg - 3) return d.ii - 0x8000;
			if (r == d.cpReg - 2) return d.im;
			if (r == d.cpReg - 1) return d.c;
		}
		return v;
	};
	cpu.set_flag_input(1, 1);   // host is always ready to take a byte
	// The kernel's main loop (PM 0x826F) busy-polls the host ring buffer: skip the rest of a time slice there when
	// nothing is queued, so only the audio interrupt and real work cost host CPU. One pass per frame still runs: the
	// loop also drives the background flash jobs (0x939A: the edit buffer goes to the settings block at flash
	// 0x4000/0x6000 once the knobs have been still for 0x4000 audio blocks) and watches the IOSTAT flags (0x95B5).
	cpu.idle_pc = 0x826F;
	cpu.idle_ok = [this] {
		if (!mainLoopRan) { mainLoopRan = true; return false; }
		return cpu.dm_peek(0xC1A8) == cpu.dm_peek(0xC1A9) && !latchFull;
	};
}

bool PodDsp::load(const std::vector<uint8_t> &img)
{
	flash = img;
	auto be32 = [&](size_t o) { return uint32_t(flash[o] << 24 | flash[o + 1] << 16 | flash[o + 2] << 8 | flash[o + 3]); };
	auto be16 = [&](size_t o) { return uint32_t(flash[o] << 8 | flash[o + 1]); };
	size_t p = 0x10008;
	while (p + 10 < flash.size())
	{
		uint32_t addr = be32(p), n = be32(p + 4), tag = be16(p + 8);
		p += 10;
		if (addr == 0xffffffff) break;
		for (uint32_t i = 0; i < n; i++)
		{
			if (tag == 3) { cpu.pm_poke(addr + i, (uint64_t(be16(p)) << 32) | be32(p + 2)); p += 6; }
			else if (tag == 2) { cpu.dm_poke(addr + i, be32(p)); p += 4; }
			else if (tag == 1) { cpu.dm_poke(addr + i, be16(p)); p += 2; }
			else return false;
		}
	}
	cpu.reset(0x8004);
	return true;
}

uint16_t PodDsp::flashRead(uint32_t word) const
{
	if (flashId)	// autoselect: manufacturer AMD, device Am29LV800BB, sectors not protected
		return (word & 0xff) == 0 ? 0x0001 : (word & 0xff) == 1 ? 0x225B : 0x0000;
	const size_t o = size_t(word) * 2;
	return o + 1 < flash.size() ? uint16_t(flash[o] << 8 | flash[o + 1]) : 0xffff;
}

void PodDsp::flashWrite(uint32_t word, uint16_t v)
{
	const uint32_t cmdAddr = word & 0x7ff;	// the chip decodes A10..A0 for the unlock cycles
	const uint8_t cmd = uint8_t(v);
	if (flashCycle == 3)	// the word to program: a program can only clear bits
	{
		flashCycle = 0;
		const size_t o = size_t(word) * 2;
		if (o + 1 >= flash.size()) return;
		const uint8_t hi = flash[o] & uint8_t(v >> 8), lo = flash[o + 1] & uint8_t(v);
		if (hi != flash[o] || lo != flash[o + 1]) { flash[o] = hi; flash[o + 1] = lo; ++flashChanges; }
		return;
	}
	if (flashBypass)	// two-cycle commands at any address
	{
		if (flashCycle == 4) { flashCycle = 0; if (cmd == 0x00) flashBypass = false; return; }
		flashCycle = cmd == 0xA0 ? 3 : cmd == 0x90 ? 4 : 0;
		return;
	}
	if (cmd == 0xF0) { flashCycle = 0; flashErase = flashId = false; return; }	// reset
	if (flashCycle == 0) { flashCycle = (cmdAddr == 0x555 && cmd == 0xAA) ? 1 : 0; return; }
	if (flashCycle == 1) { flashCycle = (cmdAddr == 0x2AA && cmd == 0x55) ? 2 : 0; return; }
	// third cycle: the command
	flashCycle = 0;
	if (flashErase)
	{
		flashErase = false;
		size_t from = 0, to = flash.size();
		if (cmd == 0x30)	// sector erase: 16, 8, 8 and 32 KB at the bottom (boot area, the two settings blocks), then 64 KB
		{
			const size_t b = size_t(word) * 2;
			static constexpr size_t bottom[] = {0x0000, 0x4000, 0x6000, 0x8000, 0x10000};
			if (b >= 0x10000) { from = b & ~size_t(0xFFFF); to = from + 0x10000; }
			else for (size_t i = 0; i + 1 < std::size(bottom); ++i)
				if (b >= bottom[i] && b < bottom[i + 1]) { from = bottom[i]; to = bottom[i + 1]; }
		}
		else if (cmd != 0x10) return;
		to = std::min(to, flash.size());
		std::fill(flash.begin() + ptrdiff_t(from), flash.begin() + ptrdiff_t(to), uint8_t(0xff));
		++flashChanges;
		return;
	}
	if (cmdAddr != 0x555) return;
	if (cmd == 0xA0) flashCycle = 3;
	else if (cmd == 0x20) flashBypass = true;
	else if (cmd == 0x80) flashErase = true;
	else if (cmd == 0x90) flashId = true;
}

void PodDsp::loadTcb(Dma &d, uint32_t cp)
{
	d.cp = cp;
	uint32_t a = (cp & 0x1ffff) + 0x8000;
	if ((cp & 0x1ffff) == 0) { d.on = false; return; }
	d.ii = cpu.dm_peek(a) + 0x8000;
	d.im = cpu.dm_peek(a - 1);
	d.c = cpu.dm_peek(a - 2);
	d.cp = cpu.dm_peek(a - 3);
	d.on = d.c != 0;
	d.pci = (cp >> 17) & 1;
}

uint32_t PodDsp::dmaStep(Dma &d, uint32_t v)
{
	if (!d.on) return 0;
	uint32_t r = 0;
	if (d.rx) cpu.dm_poke(d.ii, v);
	else r = cpu.dm_peek(d.ii);
	d.ii += int32_t(d.im);
	if (--d.c == 0)
	{
		bool pci = d.pci;
		uint32_t next = d.cp;
		if (pci) cpu.set_irq_line(d.irq, true);
		loadTcb(d, next);
		if (!pci && (next & 0x1ffff) == 0) cpu.set_irq_line(d.irq, true);
	}
	return r;
}

void PodDsp::frame(const int32_t in[2], int32_t out[2])
{
	if (!fault.empty()) { out[0] = out[1] = 0; return; }
	for (int ch = 0; ch < 2; ch++)
	{
		dmaStep(dma[0], uint32_t(in[ch]));
		out[ch] = int32_t(dmaStep(dma[1], 0));
		dmaStep(dma[2], 0);
		dmaStep(dma[3], 0);
	}
	mainLoopRan = false;
	try { cpu.run(kCyclesPerFrame); }
	catch (std::exception &e) { fault = e.what(); }
	// Timer 0 (MODE2 TIMEN0, period in IOP 0x29) on its high-priority interrupt, IMASK bit 4: the firmware unmasks it to
	// program the flash one word per tick (PM 0x9323, ISR 0x9338). Raised only while unmasked, as a latched but masked
	// interrupt would keep the main loop from idling.
	if ((cpu.mode2() & 0x20) && cpu.iop[0x29] != 0)
	{
		timerCycles += kCyclesPerFrame;
		if (timerCycles >= cpu.iop[0x29])
		{
			timerCycles %= cpu.iop[0x29];
			if (cpu.imask() & 0x10) cpu.set_irq_line(4, true);
		}
	}
	frames++;
}

void PodDsp::hostWrite(uint8_t b)
{
	if (latchFull) { hostQ.push_back(b); return; }
	latch = b;
	latchFull = true;
	cpu.set_irq_line(8, true);
}
