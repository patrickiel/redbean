#include "flashfile.h"
#include "poddsp.h"
#include <cmath>
#include <cstdio>
#include <fstream>
int main(int argc, char **argv)
{
	auto img = readFlash();
	PodDsp d; d.load(img);
	int32_t in[2], out[2];
	double peakIn = 0, peakOut[2] = {0, 0}; long nz = 0;
	for (long i = 0; i < 39062 * 2; i++)
	{
		double s = 0.25 * sin(2 * M_PI * 440 * i / 39062.5);
		in[0] = in[1] = int32_t(s * 2147483647.0);
		d.frame(in, out);
		if (i > 39062) { for (int c = 0; c < 2; c++) peakOut[c] = std::max(peakOut[c], fabs(out[c] / 2147483648.0)); nz += out[0] != 0; }
		if (i > 39062 && i < 39062 + 8) printf("in %08x out %08x %08x\n", in[0], out[0], out[1]);
	}
	printf("fault '%s'  peak out L %.4f R %.4f  nonzero %ld\n", d.fault.c_str(), peakOut[0], peakOut[1], nz);
	for (uint32_t a = 0xC000; a < 0xC100; a += 0x20) { printf("%04x:", a); for (int k = 0; k < 8; k++) printf(" %08x", d.cpu.dm_peek(a + k)); printf("\n"); }
}
