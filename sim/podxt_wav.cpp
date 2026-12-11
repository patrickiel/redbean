// Render a WAV through the emulated PODxt (8051 + DSP), using a Karplus-Strong "guitar" as input.
#include "flashfile.h"
#include "mcs51.h"
#include "poddsp.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <random>
int main(int argc, char **argv)
{
	auto flash = readFlash();
	auto code = mcuCode(flash);
	PodDsp dsp; dsp.load(flash);
	mcs51::Cpu mcu(code);
	uint8_t toHost = 0;
	dsp.onDspByte = [&](uint8_t b) { toHost = b; dsp.setHostReadDone(false); mcu.setSfrValue(0x88, mcu.sfrValue(0x88) | 0x08); };
	mcu.setXRead([&](uint16_t a, uint8_t &v) {
		if (a == 0xC002) { v = toHost; dsp.setHostReadDone(true); mcu.setSfrValue(0x88, mcu.sfrValue(0x88) & ~0x08); return true; }
		if (a >= 0xC000 && a < 0xC010) { v = 0xff; return true; }
		return false;
	});
	mcu.setXWrite([&](uint16_t a, uint8_t v) { if (a == 0xC002) { dsp.hostWrite(v); return true; } return a >= 0xC000 && a < 0xC010; });
	mcu.setExternalPins([&](int port) -> uint8_t { return port == 3 ? (dsp.hostLatchFree() ? 0xff : 0xdf) : 0xff; });

	const double fs = 39062.5;
	const long boot = long(3 * fs), len = long(8 * fs);
	std::vector<float> outL;
	std::mt19937 rng(1);
	std::vector<float> ks; size_t kp = 0; long nextNote = 0; int note = 0;
	const double notes[] = { 82.4, 110, 146.8, 196, 246.9, 329.6, 110, 82.4 };
	int32_t in[2], out[2]; int budget = 0;
	auto t0 = std::chrono::steady_clock::now();
	for (long i = 0; i < boot + len; i++)
	{
		float x = 0;
		if (i >= boot)
		{
			long t = i - boot;
			if (t == nextNote) { ks.assign(size_t(fs / notes[note % 8]), 0); for (auto &v : ks) v = std::uniform_real_distribution<float>(-1, 1)(rng); kp = 0; note++; nextNote += long(fs); }
			if (!ks.empty()) { size_t n = (kp + 1) % ks.size(); float y = 0.996f * 0.5f * (ks[kp] + ks[n]); x = ks[kp]; ks[kp] = y; kp = n; }
		}
		in[0] = in[1] = int32_t(std::clamp(x * 0.3f, -1.f, 1.f) * 2147483647.0f);
		dsp.frame(in, out);
		budget += 141; while (budget > 0) budget -= mcu.step();
		if (i >= boot) outL.push_back(out[0] / 2147483648.0f);
	}
	double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	printf("rendered %.1f s of audio in %.2f s wall (%.2fx realtime)  fault '%s'\n", (boot + len) / fs, secs, (boot + len) / fs / secs, dsp.fault.c_str());
	// 16-bit mono WAV at 39062 Hz
	FILE *f = fopen(argc > 1 ? argv[1] : "out.wav", "wb");
	uint32_t n = outL.size(), sr = 39062, br = sr * 2, ds = n * 2, rs = 36 + ds; uint16_t fmt = 1, ch = 1, ba = 2, bits = 16;
	fwrite("RIFF", 1, 4, f); fwrite(&rs, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); uint32_t fl = 16; fwrite(&fl, 4, 1, f);
	fwrite(&fmt, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f); fwrite(&bits, 2, 1, f);
	fwrite("data", 1, 4, f); fwrite(&ds, 4, 1, f);
	double pk = 0; for (float v : outL) pk = std::max(pk, (double)fabs(v));
	for (float v : outL) { int16_t s = int16_t(std::clamp(v, -1.f, 1.f) * 32767); fwrite(&s, 2, 1, f); }
	fclose(f);
	printf("peak %.3f\n", pk);
}
