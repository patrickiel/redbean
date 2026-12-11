// Tones by SysEx, against the firmware: reads the unit's edit buffer, round-trips it through a .syx file, loads a
// changed copy and reads that back. Usage: tone_test [out.syx]
#include "flashfile.h"
#include "podmachine.h"
#include "tone.h"
#include <cstdio>
#include <fstream>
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

int main(int argc, char** argv)
{
	if (!g_m.load(readFlash())) { printf("load: %s\n", g_m.error().c_str()); return 1; }
	g_m.onTone = [](const uint8_t* _t) { tone::Bytes b; std::copy(_t, _t + b.size(), b.begin()); g_got = b; };
	run(4);
	int fails = 0;
	auto check = [&](bool _ok, const char* _what) { printf("%s %s\n", _ok ? "ok  " : "FAIL", _what); fails += !_ok; };

	auto t = readTone();
	check(t.has_value(), "the unit answers an edit buffer request");
	if (!t) return 1;
	printf("     tone '%s': drive %d bass %d\n", tone::name(*t).c_str(), (*t)[32 + 13], (*t)[32 + 14]);
	check((*t)[32 + 13] == g_m.param(13) && (*t)[32 + 14] == g_m.param(14), "byte 32 + cc is that controller's value");

	const auto syx = tone::toSyx(*t);
	if (argc > 1) std::ofstream(argv[1], std::ios::binary).write(reinterpret_cast<const char*>(syx.data()), std::streamsize(syx.size()));
	tone::Bytes back{};
	check(tone::fromSyx(syx.data(), syx.size(), back) && back == *t, ".syx round trip");

	// a patch dump (03 71 id p1 p2) is read too
	std::vector<uint8_t> patch{0xF0, 0x00, 0x01, 0x0C, 0x03, 0x71, 0x02, 0x00, 0x05};
	patch.insert(patch.end(), t->begin(), t->end());
	patch.push_back(0xF7);
	check(tone::fromSyx(patch.data(), patch.size(), back) && back == *t, "patch dump read");

	tone::Bytes changed = *t;
	const char* name = "Redbean Test    ";
	std::copy(name, name + 16, changed.begin());
	changed[32 + 13] = 7;
	changed[32 + 14] = 99;
	g_m.loadTone(changed.data());
	run(1.5);
	check(g_m.param(13) == 7 && g_m.param(14) == 99, "a loaded tone sets the unit's controls");
	const auto after = readTone();
	check(after && *after == changed, "the unit reads back the tone it was given");
	printf("%s\n", fails ? "FAILED" : "all ok");
	return fails ? 1 : 0;
}
