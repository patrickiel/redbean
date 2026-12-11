// Run the PODxt DSP board for N frames and report where the kernel spends its time.
#include "flashfile.h"
#include "poddsp.h"
#include <cstdio>
#include <fstream>
#include <map>
int main(int argc, char **argv)
{
	auto img = readFlash(argc > 1 ? argv[1] : kFlashFile);
	long n = argc > 2 ? strtol(argv[2], 0, 0) : 39062;
	PodDsp d;
	d.load(img);
	d.onDspByte = [](uint8_t b) { printf("DSP->host %02x\n", b); };
	std::map<uint32_t, long> pcs;
	int32_t in[2] = { 0, 0 }, out[2];
	for (long i = 0; i < n && d.fault.empty(); i++)
	{
		d.frame(in, out);
		pcs[d.cpu.pc()]++;
	}
	printf("frames %llu fault '%s' pc %05x\n", (unsigned long long)d.frames, d.fault.c_str(), d.cpu.pc());
	for (auto &[pc, c] : pcs) if (c > n / 100) printf("  %05x %6ld %s\n", pc, c, d.cpu.disasm(pc).c_str());
	printf("audio irq count DM(C28F)=%u\n", d.cpu.dm_peek(0xC28F));
}
