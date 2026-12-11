// .l6t tones against the firmware: converts each file to the unit's tone, loads it and shows the LCD, then writes it
// back as a .l6t and compares every value with the original. Usage: l6t_test file.l6t... [-o out.l6t]
#include "flashfile.h"
#include "l6t.h"
#include "podmachine.h"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <optional>

static PodMachine g_m;
static std::optional<tone::Bytes> g_got;

static void run(double _sec)
{
	for (long i = 0, n = long(_sec * PodMachine::kRate); i < n; ++i) { float l, r; g_m.frame(0, 0, l, r); }
}
static std::optional<tone::Bytes> readTone()
{
	g_got.reset();
	g_m.requestTone();
	run(1.0);
	return g_got;
}
static std::vector<uint8_t> readFile(const char* _p)
{
	std::ifstream f(_p, std::ios::binary);
	return {std::istreambuf_iterator<char>(f), {}};
}
static void printLcd()
{
	for (int y = 0; y < 32; ++y)
	{
		printf("     ");
		for (int x = 0; x < 122; ++x) { const int c = x / 61, col = x % 61; putchar(g_m.lcd()[size_t(c * 244 + (y / 8) * 61 + col)] >> (y % 8) & 1 ? '#' : ' '); }
		putchar('\n');
	}
}
// every PARM of a .l6t, by (slot, param id); the slot's model and enable as param ids 0xFFFFFFFE / 0xFFFFFFFF
static std::map<std::pair<uint32_t, uint32_t>, double> values(const std::vector<uint8_t>& _f)
{
	std::map<std::pair<uint32_t, uint32_t>, double> r;
	uint32_t slot = 0;
	for (size_t p = 12; p + 8 <= _f.size();)
	{
		const uint32_t id = l6t::detail::be32(&_f[p]), len = l6t::detail::be32(&_f[p + 4]);
		if (id == l6t::detail::tag("LIST")) { p += 12; continue; }
		if (id == l6t::detail::tag("MINF"))
		{
			slot = l6t::detail::be32(&_f[p + 12]);
			if (slot == 0x20001 || slot == 0x50002) slot = 0x20001;	// the volume pedal, either side of the amp
			r[{slot, 0xFFFFFFFE}] = l6t::detail::be32(&_f[p + 8]);
			r[{slot, 0xFFFFFFFF}] = _f[p + 19];
		}
		if (id == l6t::detail::tag("PARM"))
		{
			const uint32_t v = l6t::detail::be32(&_f[p + 16]);
			float f;
			std::memcpy(&f, &v, 4);
			const l6t::detail::Param prm{0, l6t::detail::be32(&_f[p + 12]) == 1, f, int32_t(v)};
			r[{slot, l6t::detail::be32(&_f[p + 8]) & 0xFFFFFF}] = prm.value();
		}
		p += 8 + len + (len & 1);
	}
	return r;
}

int main(int argc, char** argv)
{
	if (!g_m.load(readFlash())) { printf("load: %s\n", g_m.error().c_str()); return 1; }
	g_m.onTone = [](const uint8_t* _t) { tone::Bytes b; std::copy(_t, _t + b.size(), b.begin()); g_got = b; };
	run(4);
	int fails = 0;
	auto check = [&](bool _ok, const std::string& _what) { printf("%s %s\n", _ok ? "ok  " : "FAIL", _what.c_str()); fails += !_ok; };
	const char* outPath = nullptr;

	for (int a = 1; a < argc; ++a)
	{
		if (std::string(argv[a]) == "-o" && a + 1 < argc) { outPath = argv[++a]; continue; }
		printf("== %s\n", argv[a]);
		const auto file = readFile(argv[a]);
		auto start = readTone();
		if (!start) { check(false, "the unit answers"); continue; }
		tone::Bytes t = *start;
		std::string err;
		std::vector<std::string> warnings;
		check(l6t::toTone(file.data(), file.size(), t, err, warnings), "read: " + (err.empty() ? std::string("ok") : err));
		for (const auto& w : warnings) printf("     warning: %s\n", w.c_str());
		const auto cc = [&](int _c) { return int(t[32 + size_t(_c)]); };
		printf("     '%s': amp %d cab %d mic %d, stomp %d %s, mod %d %s %s, delay %d %s %s, reverb %d %s %s, wah %d %s, gate %s %d dB, comp %s, eq %s\n",
			   tone::name(t).c_str(), cc(12), cc(71), cc(70), cc(75), cc(25) ? "on" : "off", cc(58), cc(50) ? "on" : "off",
			   cc(57) ? "post" : "pre", cc(88), cc(28) ? "on" : "off", cc(87) ? "post" : "pre", cc(37), cc(36) ? "on" : "off",
			   cc(41) ? "post" : "pre", cc(91), cc(43) ? "on" : "off", cc(22) ? "on" : "off", -cc(23), cc(26) ? "on" : "off",
			   cc(63) ? "on" : "off");
		{
			// the amp's name as Line 6 Edit wrote it (UNFO/IAMP), and as the firmware names that amp number
			std::string iamp;
			for (size_t p = 0; p + 8 <= file.size(); ++p)
				if (std::memcmp(&file[p], "IAMP", 4) == 0)
				{
					const uint32_t len = l6t::detail::be32(&file[p + 4]);
					for (size_t c = 0; c + 1 < len && p + 9 + c < file.size(); c += 2) iamp += char(file[p + 9 + c]);
					break;
				}
			const auto& f = g_m.flash();
			std::string fw;
			for (size_t e = 0x30000; e < 0x30000 + 8 * 486; e += 8)
			{
				const int cat = f[e + 1], id = f[e + 2] << 8 | f[e + 3];
				if (cat != 0 || id != cc(12)) continue;
				const size_t a = 2 * ((size_t(f[e + 4] << 8 | f[e + 5]) << 16 | size_t(f[e + 6] << 8 | f[e + 7])) - 0x1000000);	// DSP word address
				for (size_t c = 0; c < 16; ++c) if (f[a + 2 * c + 1] >= 32) fw += char(f[a + 2 * c + 1]);
				break;
			}
			printf("     amp in the file: '%s'; the unit's amp %d: '%s'\n", iamp.c_str(), cc(12), fw.c_str());
		}
		printf("     drive %d bass %d mid %d treble %d presence %d chan vol %d reverb %d, tempo %.1f BPM, delay time %d/16383\n", cc(13), cc(14), cc(15),
			   cc(16), cc(21), cc(17), cc(18), (cc(89) << 7 | cc(90)) / 10.0, cc(30) << 7 | cc(62));

		g_m.loadTone(t.data());
		run(1.5);
		const auto back = readTone();
		check(back && *back == t, "the unit takes the tone and reads it back unchanged");
		check(g_m.param(13) == cc(13) && g_m.param(75) == cc(75) && g_m.param(58) == cc(58), "the unit's controls follow it");
		printLcd();

		// and back to .l6t: every value the converter handles comes out as it went in, within one step of 127
		const auto again = l6t::fromTone(t, err);
		check(!again.empty(), "write: " + (err.empty() ? std::string("ok") : err));
		if (again.empty()) continue;
		if (outPath) std::ofstream(outPath, std::ios::binary).write(reinterpret_cast<const char*>(again.data()), std::streamsize(again.size()));
		const auto before = values(file), after = values(again);
		int compared = 0, differ = 0;
		for (const auto& [key, v] : after)
		{
			const auto it = before.find(key);
			if (it == before.end() || key.second == 0x200016) continue;		// 0x200016: meaning unknown, not converted
			++compared;
			const double tol = key.second >= 0xFFFFFFFE ? 0.0 : key == std::pair<uint32_t, uint32_t>{0x20000, 0} || key.second == 0x200001 ? 0.51 : 0.5 / 127 + 1e-6;
			if (std::fabs(it->second - v) > tol)
			{
				++differ;
				printf("     differs: slot %#x param %#x: %g -> %g\n", key.first, key.second, it->second, v);
			}
		}
		check(differ == 0, "written back: " + std::to_string(compared) + " values compared, " + std::to_string(differ) + " differ");
		tone::Bytes t2 = *start;
		warnings.clear();
		check(l6t::toTone(again.data(), again.size(), t2, err, warnings) && t2 == t, "the written file reads back to the same tone");
	}
	printf("%s\n", fails ? "FAILED" : "all ok");
	return fails ? 1 : 0;
}
