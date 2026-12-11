#include "flashfile.h"
#include "poddsp.h"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
int main()
{
	auto img = readFlash();
	PodDsp d; d.load(img);
	std::map<std::pair<uint32_t,uint32_t>, int> w;   // (pc, addr block) -> count
	d.cpu.watch_lo = 0xC040; d.cpu.watch_hi = 0xC100;
	d.cpu.watch = [&](uint32_t a, uint32_t, uint32_t pc) { w[{pc, a & ~0x1f}]++; };
	int32_t in[2], out[2];
	for (long i = 0; i < 39062; i++) { in[0] = in[1] = int32_t(0.25 * sin(i * 0.07) * 2147483647.0); d.frame(in, out); }
	for (auto &[k, n] : w) printf("pc %05x -> %04x x%d   %s\n", k.first, k.second, n, d.cpu.disasm(k.first).c_str());
}
