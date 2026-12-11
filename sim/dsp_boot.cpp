// Boot the PODxt SHARC kernel from the flash image and trace what it does.
// build: g++ -O2 -std=c++20 -Isharc -o dsp_boot dsp_boot.cpp sharc/sharc_core.cpp sharc/sharcops_table.cpp sharc/sharc_dasm.cpp
#include "flashfile.h"
#include "sharc/sharc.h"
#include <cstdio>
#include <fstream>
#include <map>
#include <vector>

static std::vector<uint8_t> flash;
static std::vector<uint32_t> sdram(1 << 20);

static uint32_t be32(size_t o) { return (flash[o] << 24) | (flash[o + 1] << 16) | (flash[o + 2] << 8) | flash[o + 3]; }
static uint16_t be16(size_t o) { return (flash[o] << 8) | flash[o + 1]; }

static void load_kernel(adsp21062_device &d)
{
	size_t p = 0x10008;
	for (;;)
	{
		uint32_t addr = be32(p), n = be32(p + 4);
		uint16_t tag = be16(p + 8);
		p += 10;
		if (addr == 0xffffffff) break;
		printf("section %05x x%04x tag %d\n", addr, n, tag);
		for (uint32_t i = 0; i < n; i++)
		{
			if (tag == 3) { uint64_t w = (uint64_t(be16(p)) << 32) | be32(p + 2); d.pm_poke(addr + i, w); p += 6; }
			else if (tag == 2) { d.dm_poke(addr + i, be32(p)); p += 4; }
			else if (tag == 1) { d.dm_poke(addr + i, be16(p)); p += 2; }
			else { printf("unknown tag\n"); return; }
		}
	}
}

int main(int argc, char **argv)
{
	flash = readFlash(argc > 1 ? argv[1] : kFlashFile);
	long steps = argc > 2 ? strtol(argv[2], 0, 0) : 2000000;

	adsp21062_device d;
	load_kernel(d);
	std::map<uint32_t, int> iopw, iopr, extr, extw;
	d.ext_r = [&](uint32_t a) -> uint32_t {
		if (a >= 0x01000000 && a < 0x01080000) { extr[a >> 16]++; return be16((a - 0x01000000) * 2); }
		if (a >= 0x02000000 && a < 0x02100000) return sdram[a - 0x02000000];
		extr[a]++;
		return 0;
	};
	d.ext_w = [&](uint32_t a, uint32_t v) {
		if (a >= 0x02000000 && a < 0x02100000) { sdram[a - 0x02000000] = v; return; }
		if (extw[a]++ < 4) printf("  ext w %08x = %08x  pc %05x\n", a, v, d.pc());
	};
	d.iop_wr = [&](uint32_t r, uint32_t v) { if (iopw[r]++ < 3) printf("  iop w %02x = %08x  pc %05x\n", r, v, d.pc()); };
	d.iop_rd = [&](uint32_t r, uint32_t v) { iopr[r]++; return v; };

	d.reset(0x8004);
	std::map<uint32_t, long> pcs;
	try
	{
		for (long i = 0; i < steps; i++)
		{
			d.run(1);
			pcs[d.pc()]++;
		}
	}
	catch (std::exception &e)
	{
		printf("STOP: %s\n  at %05x: %s\n", e.what(), d.pc(), d.disasm(d.pc()).c_str());
	}
	std::vector<std::pair<long, uint32_t>> top;
	for (auto &[pc, n] : pcs) top.push_back({ n, pc });
	std::sort(top.rbegin(), top.rend());
	printf("pc %05x\ntop pcs:\n", d.pc());
	for (size_t i = 0; i < top.size() && i < 16; i++) printf("  %05x %8ld  %s\n", top[i].second, top[i].first, d.disasm(top[i].second).c_str());
	printf("iop reads:"); for (auto &[r, n] : iopr) printf(" %02x:%d", r, n); printf("\n");
	printf("ext reads:"); for (auto &[r, n] : extr) printf(" %x:%d", r, n); printf("\n");
}
