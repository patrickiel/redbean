// Boots PodMachine, plays plucked notes through it, writes a WAV, prints the LCD.
#include "flashfile.h"
#include "podmachine.h"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <random>
int main(int argc, char** argv)
{
	auto flash = readFlash();
	PodMachine m;
	if (!m.load(flash)) { printf("load: %s\n", m.error().c_str()); return 1; }
	long fr = 0; m.onLcdWrite = [&](uint16_t a, uint8_t v) { if (fr > 39062 * 2.0 && fr < 39062 * 3.0) fprintf(stderr, "%.4f %04X %02X pc %04X\n", fr / 39062.5, a, v, m.mcu()->pc()); };
	const double fs = PodMachine::kRate; const long boot = long(3 * fs), len = long(6 * fs);
	std::vector<int16_t> pcm; std::mt19937 rng(1); std::vector<float> ks; size_t kp = 0; int note = 0;
	const double notes[] = {82.4, 110, 146.8, 196, 246.9, 329.6};
	auto t0 = std::chrono::steady_clock::now(); double pk = 0;
	for (long i = 0; i < boot + len; i++) {
		float x = 0;
		if (i >= boot) { long t = i - boot; if (t % long(fs) == 0) { ks.assign(size_t(fs / notes[note++ % 6]), 0); for (auto& v : ks) v = std::uniform_real_distribution<float>(-1, 1)(rng); kp = 0; }
			size_t n = (kp + 1) % ks.size(); float y = 0.996f * 0.5f * (ks[kp] + ks[n]); x = ks[kp] * 0.3f; ks[kp] = y; kp = n; }
		float l, r; m.frame(x, x, l, r); fr = i;
		if (i >= boot) { pcm.push_back(int16_t(std::clamp(l, -1.f, 1.f) * 32767)); pk = std::max(pk, (double)std::fabs(l)); }
	}
	{ auto& x = m.mcu()->xram(); FILE* d = fopen("/tmp/claude-1000/s/846232854352/scratchpad/xram.bin", "wb"); fwrite(x.data(), 1, x.size(), d); fclose(d); }
	double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	printf("%.1fx realtime, peak %.3f, fault '%s'\n", (boot + len) / fs / s, pk, m.fault().c_str());
	for (int y = 0; y < 32; y++) { for (int x = 0; x < 122; x++) { int c = x / 61, col = x % 61; putchar(m.lcd()[c * 244 + (y / 8) * 61 + col] >> (y % 8) & 1 ? '#' : ' '); } putchar('\n'); }
	FILE* o = fopen(argc > 1 ? argv[1] : "out.wav", "wb"); uint32_t n = pcm.size() * 2, sr = 39062, br = sr * 2, rs = 36 + n, fl = 16; uint16_t a = 1, ch = 1, ba = 2, bits = 16;
	fwrite("RIFF", 1, 4, o); fwrite(&rs, 4, 1, o); fwrite("WAVEfmt ", 1, 8, o); fwrite(&fl, 4, 1, o); fwrite(&a, 2, 1, o); fwrite(&ch, 2, 1, o); fwrite(&sr, 4, 1, o); fwrite(&br, 4, 1, o); fwrite(&ba, 2, 1, o); fwrite(&bits, 2, 1, o); fwrite("data", 1, 4, o); fwrite(&n, 4, 1, o); fwrite(pcm.data(), 2, pcm.size(), o); fclose(o);
}
