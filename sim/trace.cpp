// Boots the PODxt 8051 host image with stub hardware and logs what it touches.
#include "mcs51.h"
#include <cstdio>
#include <map>
#include <set>
#include <fstream>
#include <iterator>
#include <cstdlib>

int main(int argc, char** argv)
{
	std::ifstream f(argv[1], std::ios::binary);
	std::vector<uint8_t> code((std::istreambuf_iterator<char>(f)), {});
	const long steps = argc > 2 ? atol(argv[2]) : 2000000;
	mcs51::Cpu cpu(code);
	std::map<uint16_t, std::pair<long,long>> io;	// addr -> reads, writes
	std::map<uint8_t, long> sfrw;
	std::map<uint16_t, long> pcs;
	cpu.setXRead([&](uint16_t a, uint8_t& v) { if (a >= 0x0800) { io[a].first++; v = 0xff; return a >= 0xc000; } return false; });
	cpu.setXWrite([&](uint16_t a, uint8_t v) { if (a >= 0x0800) { io[a].second++; if (a == 0xc002 || a==0xc000) fprintf(stderr, "W %04X=%02X pc=%04X\n", a, v, cpu.pc()); return a >= 0xc000; } return false; });
	cpu.setSfrWritten([&](uint8_t a, uint8_t v) { if (a != 0x82 && a != 0x83 && a != 0xd0 && a != 0xe0 && a != 0xf0 && a != 0x81) sfrw[a]++; });
	cpu.setExternalPins([](int) { return uint8_t(0xff); });
	for (long i = 0; i < steps; ++i) { pcs[cpu.pc()]++; cpu.step(); }
	printf("pc=%04X cycles=%llu\n", cpu.pc(), (unsigned long long)cpu.cycles());
	for (auto& [a, n] : io) printf("X %04X r%ld w%ld\n", a, n.first, n.second);
	for (auto& [a, n] : sfrw) printf("SFR %02X w%ld = %02X\n", a, n, cpu.sfrValue(a));
	std::multimap<long, uint16_t> top; for (auto& [p, n] : pcs) top.insert({-n, p});
	int k = 0; for (auto& [n, p] : top) { if (k++ > 25) break; printf("PC %04X %ld\n", p, -n); }
}
