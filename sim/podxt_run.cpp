// PODxt: 8051 host + SHARC DSP, linked through the C002/C004 latches. Logs the traffic.
#include "flashfile.h"
#include "mcs51.h"
#include "poddsp.h"
#include <cstdio>
#include <cmath>
#include <cstring>
#include <fstream>
#include <string>
#include <map>
#include <deque>
#include <algorithm>
int main(int argc, char **argv)
{
	auto flash = readFlash();
	auto code = mcuCode(flash);
	double seconds = argc > 1 ? atof(argv[1]) : 3;
	PodDsp dsp; dsp.load(flash);
	std::map<uint32_t, long> hits; long icount = 0;
	auto counter = [&](uint32_t pc) { icount++; if (pc == 0x80C9 || pc == 0x812B || pc == 0x80B0 || pc == 0x80CB || pc == 0x80CD || pc == 0x80D7 || pc == 0x9338 || pc == 0x90F5) hits[pc]++; };
	(void)counter;
	mcs51::Cpu mcu(code);
	uint8_t toHost = 0; bool toHostFull = false;
	std::string hlog, dlog;
	long curFrame = 0;
	auto hexb = [&](std::string &s, uint8_t b) {
		if (b == 0xF0) { char t[24]; snprintf(t, 24, "[%6.3f] ", curFrame / 39062.5); s += t; } char t[4]; snprintf(t, 4, "%02X ", b); s += t; if (b == 0xF7) s += "\n"; };
	dsp.onDspByte = [&](uint8_t b) { toHost = b; toHostFull = true; dsp.setHostReadDone(false); mcu.setSfrValue(0x88, mcu.sfrValue(0x88) | 0x08); hexb(dlog, b); };
	std::deque<uint8_t> midiQ; uint8_t midiByte = 0; long midiNext = 0;
	mcu.setXRead([&](uint16_t a, uint8_t &v) {
		if (a == 0xC004) { v = midiByte; mcu.setSfrValue(0x88, mcu.sfrValue(0x88) & ~0x02); return true; }
		if (a == 0xC002) { v = toHost; toHostFull = false; dsp.setHostReadDone(true); mcu.setSfrValue(0x88, mcu.sfrValue(0x88) & ~0x08); return true; }
		if (a >= 0xC000 && a < 0xC010) { v = 0xff; return true; }
		return false;
	});
	uint8_t lcd[2][4][80] = {}; int lpage[2] = {0, 0}, lcol[2] = {0, 0};
	mcu.setXWrite([&](uint16_t a, uint8_t v) {
		if (a >= 0xC008 && a <= 0xC00B)
		{
			int c = (a - 0xC008) >> 1; bool data = (a - 0xC008) & 1;
			if (!data) { if ((v & 0xFC) == 0xB8) lpage[c] = v & 3; else if (v < 0x50) lcol[c] = v; }
			else { lcd[c][lpage[c]][lcol[c] % 80] = v; lcol[c]++; }
			return true;
		}
		if (a == 0xC002) { dsp.hostWrite(v); hexb(hlog, v); return true; }
		return a >= 0xC000 && a < 0xC010;
	});
	mcu.setExternalPins([&](int port) -> uint8_t { return port == 3 ? (dsp.hostLatchFree() ? 0xff : 0xdf) : 0xff; });
	std::map<uint32_t, long> fr; dsp.onFlashRead = [&](uint32_t a) { if (curFrame > 39062 * 0.76) fr[a & ~0xff]++; };
	static uint32_t ring[1 << 20]; static int rp = 0; static bool dumped = false;
	dsp.cpu.trace = [&](uint32_t pc) { ring[rp++ & 0xFFFFF] = pc; };
	dsp.cpu.watch_lo = 0xD2A0; dsp.cpu.watch_hi = 0xD2A3;
	dsp.cpu.watch = [&](uint32_t a, uint32_t d, uint32_t pc) { static uint32_t last[8]; if (last[a & 7] != d && (last[a & 7] = d, true)) { float f; memcpy(&f, &d, 4); printf("W %05x = %08x (%g) pc %05x t=%.3f\n", a, d, f, pc, curFrame / 39062.5);
		if (pc == 0x85bb && !dumped) { dumped = true; uint32_t prev = 0; std::vector<uint32_t> jumps; for (int k = rp - (1 << 20); k < rp; k++) { if (k < 0) continue; uint32_t q = ring[k & 0xFFFFF]; if (q != prev + 1 && q != prev) { if (q < 0x8909 || q > 0x9000) jumps.push_back(q); } prev = q; }
			std::vector<uint32_t> ded; for (auto q : jumps) { if (ded.size() >= 2 && ded[ded.size() - 2] == q) continue; if (!ded.empty() && ded.back() == q) continue; ded.push_back(q); }
			for (size_t k = ded.size() > 90 ? ded.size() - 90 : 0; k < ded.size(); k++) printf("    -> %05x %s\n", ded[k], dsp.cpu.disasm(ded[k]).c_str()); } } };
	int32_t in[2] = { 0, 0 }, out[2];
	long frames = long(seconds * 39062.5);
	std::map<uint32_t, long> dpcs; long modhits = 0; double rms[32] = {}, pk[32] = {};
	int mcuBudget = 0; long int0 = 0; std::map<uint16_t, long> mpcs;
	for (long i = 0; i < frames && dsp.fault.empty(); i++)
	{
		in[0] = in[1] = int32_t(0.25 * sin(2 * M_PI * 220 * i / 39062.5) * 2147483647.0);
		curFrame = i;
		if (i == long(4 * 39062.5)) for (uint8_t b : { 0xB0, 13, 127 }) midiQ.push_back(b);
		if (i == long(5 * 39062.5)) for (uint8_t b : { 0xB0, 11, 5 }) midiQ.push_back(b);
		if (!midiQ.empty() && i >= midiNext) { midiByte = midiQ.front(); midiQ.pop_front(); mcu.setSfrValue(0x88, mcu.sfrValue(0x88) | 0x02); midiNext = i + 13; }
		if (i > frames / 2) dpcs[dsp.cpu.pc()]++;
		if (i == frames - 40)
		{
			std::map<uint32_t, int> fns; for (int k = 0; k < 0x3E; k++) { uint32_t f = dsp.cpu.dm_peek(0x1B7B8 + 5 * k + 4); if (f) fns[f] = 1; }
			int n = 0;
			dsp.cpu.trace = [&, fns](uint32_t pc) {
				if (n > 80 || !fns.count(pc)) return;
				auto *st = dsp.cpu.state();
				double m[4] = {};
				for (int b = 0; b < 4; b++) for (int k = 0; k < 16; k++) { uint32_t v = dsp.cpu.dm_peek(0xC100 + 16 * b + k); float f; memcpy(&f, &v, 4); if (std::isfinite(f)) m[b] = std::max(m[b], (double)fabs(f)); }
				printf("  enter %05x  c100 %.3g c110 %.3g c120 %.3g c130 %.3g\n", pc, m[0], m[1], m[2], m[3]);
				n++;
			};
		}
		if (i == frames - 20) dsp.cpu.trace = counter;
		if (i % 39062 == 0 && i)
		{
			printf("=== LCD at %.1fs\n", i / 39062.5);
			for (int y = 0; y < 32; y++) { for (int x = 0; x < 122; x++) { int c = x / 61, col = x % 61; putchar(lcd[c][y / 8][col] >> (y % 8) & 1 ? '#' : ' '); } printf("|\n"); }
		}
		dsp.frame(in, out);
		{ static uint32_t last = 0xdead; uint32_t f = dsp.cpu.dm_peek(0x1B7B7); if (f != last) { char t[64]; snprintf(t, 64, "[%6.3f] ** 1B7B7 = %x\n", i / 39062.5, f); hlog += t; last = f; } }
		{ double o = out[0] / 2147483648.0; long sec = long(i / 39062.5); if (sec < 32) { rms[sec] += o * o; pk[sec] = std::max(pk[sec], fabs(o)); } }
		if (dsp.cpu.pc() >= 0x942F && dsp.cpu.pc() < 0x9470) modhits++;
		mcuBudget += 141;
		while (mcuBudget > 0) { if (i > frames / 2) mpcs[mcu.pc()]++; if (mcu.pc() == 0xDB8A) int0++; mcuBudget -= mcu.step(); }
	}
	std::vector<std::pair<long, uint16_t>> t; for (auto &[p, n] : mpcs) t.push_back({ n, p }); std::sort(t.rbegin(), t.rend());
	for (size_t k = 0; k < 12 && k < t.size(); k++) printf("mcu %04X %ld\n", t[k].second, t[k].first);
	for (int k = 0; k < seconds && k < 32; k++) printf("sec %d: out rms %.4f peak %.4f\n", k, sqrt(rms[k] / 39062.5), pk[k]);
	for (auto &[a, n] : fr) printf("flash %08x x%ld (byte %05x)\n", a, n, (a - 0x01000000) * 2);
	{
		uint32_t f = dsp.cpu.dm_peek(0x1B7B7); printf("list flag %x\n", f);
		auto fpk = [&](uint32_t a, int n) { double m = 0; for (int k = 0; k < n; k++) { uint32_t v = dsp.cpu.dm_peek(a + k); float f; memcpy(&f, &v, 4); if (std::isfinite(f)) m = std::max(m, (double)fabs(f)); } return m; };
		for (int k = 0; k < 0x3E; k++)
		{
			uint32_t a = 0x1B7B8 + 5 * k, st = dsp.cpu.dm_peek(a), pm = dsp.cpu.dm_peek(a + 1), in = dsp.cpu.dm_peek(a + 2), o = dsp.cpu.dm_peek(a + 3), fn = dsp.cpu.dm_peek(a + 4);
			if (!fn) continue;
			printf("  #%02d st %05x pm %05x in %05x (%.3g) -> out %05x (%.3g)  fn %05x\n", k, st, pm, in, fpk(in, 16), o, fpk(o, 16), fn);
		}
	}
	{
		auto pk = [&](uint32_t a, int n) { double m = 0; for (int k = 0; k < n; k++) { uint32_t v = dsp.cpu.dm_peek(a + k); float f; memcpy(&f, &v, 4); m = std::max(m, (double)fabs(f)); } return m; };
		auto pki = [&](uint32_t a, int n) { double m = 0; for (int k = 0; k < n; k++) m = std::max(m, fabs(int32_t(dsp.cpu.dm_peek(a + k)) / 2147483648.0)); return m; };
		printf("RX c000 int %.4f | float c100 %.4g c120 %.4g c130 %.4g | TX c080 int %.4f\n", pki(0xC000, 0x40), pk(0xC100, 0x10), pk(0xC120, 0x10), pk(0xC130, 0x10), pki(0xC080, 0x40));
	}
	{ std::vector<std::pair<long, uint32_t>> t; for (auto &[p, n] : dpcs) t.push_back({ n, p }); std::sort(t.rbegin(), t.rend()); for (size_t k = 0; k < 8 && k < t.size(); k++) printf("dsp %05x %ld %s\n", t[k].second, t[k].first, dsp.cpu.disasm(t[k].second).c_str()); }
	printf("ring wr %x rd %x\n", dsp.cpu.dm_peek(0xC1A9), dsp.cpu.dm_peek(0xC1A8));
	for (auto &[p, n] : hits) printf("hit %05x %ld\n", p, n);
	printf("instr %ld\n", icount);
	{
		printf("stage #29 state c484:");
		for (int k = 0; k < 0x24; k++) { uint32_t v = dsp.cpu.dm_peek(0xC484 + k); float f; memcpy(&f, &v, 4); printf(" [%x]%08x(%.3g)", k, v, f); }
		printf("\n");
		int steps = 0; bool on = false;
		dsp.cpu.trace = [&](uint32_t pc) {
			if (pc == 0x859E) on = true;
			if (!on || steps > 30) return;
			float F[16]; for (int q = 0; q < 16; q++) { uint32_t v = dsp.cpu.reg(q); memcpy(&F[q], &v, 4); }
			printf("  %05x F0 %.4g F1 %.4g F2 %.4g F4 %.4g F5 %.4g F7 %.4g F8 %.4g F9 %.4g F12 %.4g F13 %.4g | %s\n", pc, F[0], F[1], F[2], F[4], F[5], F[7], F[8], F[9], F[12], F[13], dsp.cpu.disasm(pc).c_str());
			steps++;
		};
		int32_t z[2] = {0x10000000, 0x10000000}, o2[2];
		for (int k = 0; k < 40 && steps <= 60; k++) dsp.frame(z, o2);
		dsp.cpu.trace = nullptr;
	}
	printf("module-loader samples %ld  C1AC[0..3] %08x %08x %08x %08x\n", modhits, dsp.cpu.dm_peek(0xC1AC), dsp.cpu.dm_peek(0xC1AD), dsp.cpu.dm_peek(0xC1AE), dsp.cpu.dm_peek(0xC1AF));
	printf("int0 %ld IE %02X TCON %02X\n", int0, mcu.sfrValue(0xA8), mcu.sfrValue(0x88));
	for (int y = 0; y < 32; y++)
	{
		for (int x = 0; x < 122; x++) { int c = x / 61, col = x % 61; putchar(lcd[c][y / 8][col] >> (y % 8) & 1 ? '#' : '.'); }
		putchar('\n');
	}
	{ FILE *f = fopen("/tmp/claude-1000/s/846232854352/scratchpad/host.log", "w"); fputs(hlog.c_str(), f); fclose(f); f = fopen("/tmp/claude-1000/s/846232854352/scratchpad/dsp.log", "w"); fputs(dlog.c_str(), f); fclose(f); }
	printf("dsp fault '%s' dsp pc %05x mcu pc %04X\n--- host -> dsp\n%s\n--- dsp -> host\n%s\n", dsp.fault.c_str(), dsp.cpu.pc(), mcu.pc(), hlog.substr(0, 12000).c_str(), dlog.substr(0, 3000).c_str());
}
