#pragma once
// Tones as Line 6 Edit files (.l6t), converted to and from the unit's edit buffer (tone.h).
// A .l6t is big-endian IFF: FORM L6PA { PINF (version 1, target device, name as 32 UTF-16 characters, firmware
// version), LIST PATC { LIST MODL { MINF (model id, slot id, order, enabled), PARM (id with 0x3F in its top byte,
// type 0 int / 1 float, value)... }... }, LIST UNFO (writer, date, amp name) }.
// A slot is a place in the signal chain (amp, cab, the effect blocks; for mod, delay, reverb and the volume pedal its id
// also says pre or post amp); a model is what fills it. Line 6 Edit numbers its models its own way: the tables below
// give the unit's number for each (checked against the firmware's own module table: same order, same names). Most
// values are floats, cc / 127; the exceptions are noted where they are converted.
// The model ids and the parameter layout come from arteme's l6t-rs, used with the author's permission.

#include "tone.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace l6t
{
	struct ModelId { uint32_t id; uint8_t index; };

	// amp models: .l6t id, the unit's number (CC 12)
	inline constexpr ModelId kAmps[] = {
		{0x20000, 0}, {0x2002e, 1}, {0x20001, 2}, {0x20005, 3}, {0x20006, 4}, {0x20007, 5}, {0x20008, 6}, {0x2000c, 8},
		{0x2000f, 9}, {0x20010, 10}, {0x20011, 11}, {0x20012, 12}, {0x20013, 13}, {0x20014, 14}, {0x20015, 15},
		{0x20018, 16}, {0x20019, 17}, {0x2001a, 18}, {0x2001b, 19}, {0x2001d, 20}, {0x2001e, 21}, {0x20020, 22},
		{0x20021, 23}, {0x20022, 24}, {0x20023, 25}, {0x20024, 26}, {0x20026, 27}, {0x20027, 28}, {0x20029, 29},
		{0x2002a, 30}, {0x2002c, 31}, {0x2002d, 32}, {0x2003d, 33}, {0x2003c, 34}, {0x2003b, 35}, {0x20032, 36},
		{0x2002f, 37}, {0x2003e, 38}, {0x20040, 39}, {0x20041, 40}, {0x20031, 41}, {0x20045, 42}, {0x20046, 43},
		{0x20047, 44}, {0x20048, 45}, {0x20025, 46}, {0x20049, 47}, {0x2003a, 48}, {0x20039, 49}, {0x20038, 50},
		{0x20071, 51}, {0x20037, 52}, {0x20035, 53}, {0x2006d, 54}, {0x20030, 55}, {0x2003f, 56}, {0x20042, 57},
		{0x20043, 58}, {0x20044, 59}, {0x20016, 60}, {0x20017, 61}, {0x2001c, 62}, {0x2001f, 63}, {0x20028, 64},
		{0x2002b, 65}, {0x20004, 66}, {0x20036, 67}, {0x2000b, 68}, {0x20002, 69}, {0x20033, 70}, {0x20034, 71},
		{0x20003, 72}, {0x30001, 73}, {0x30002, 74}, {0x30003, 75}, {0x30004, 76}, {0x30005, 77}, {0x30006, 78},
		{0x30007, 79}, {0x30008, 80}, {0x30009, 81}, {0x3000a, 82}, {0x3000b, 83}, {0x3000c, 84}, {0x3000d, 85},
		{0x3000e, 86}, {0x3000f, 87}, {0x30010, 88}, {0x30011, 89}, {0x30012, 90}, {0x30013, 91}, {0x30014, 92},
		{0x30015, 93}, {0x30016, 94}, {0x30017, 95}, {0x30018, 96}, {0x30019, 97}, {0x3001a, 98}, {0x3001b, 99},
		{0x3001c, 100}, {0x2004a, 101}, {0x2004b, 102}, {0x2004c, 103}, {0x2004d, 104}, {0x2004e, 105}, {0x2004f, 106},
	};
	// cabinets (CC 71)
	inline constexpr ModelId kCabs[] = {
		{0x1020000, 0}, {0x1020001, 1}, {0x1020002, 2}, {0x1020003, 3}, {0x1020004, 4}, {0x1020005, 5}, {0x1020006, 6},
		{0x1020007, 7}, {0x1020008, 8}, {0x1020009, 9}, {0x102000a, 10}, {0x102000b, 11}, {0x102000c, 12}, {0x102000d, 13},
		{0x102000e, 14}, {0x102000f, 15}, {0x1020010, 16}, {0x1020011, 17}, {0x1020012, 18}, {0x1020013, 19},
		{0x1020014, 20}, {0x1020015, 21}, {0x1020016, 22}, {0x1020018, 23}, {0x102001a, 24}, {0x1030001, 25},
		{0x1030002, 26}, {0x1030003, 27}, {0x1030004, 28}, {0x1030005, 29}, {0x1030006, 30}, {0x1030007, 31},
		{0x1030008, 32}, {0x1030009, 33}, {0x103000a, 34}, {0x103000b, 35}, {0x103000c, 36}, {0x103000d, 37},
		{0x103000e, 38}, {0x103000f, 39}, {0x1030010, 40}, {0x1030011, 41}, {0x1030012, 42}, {0x1030013, 43},
		{0x1030014, 44}, {0x1030015, 45}, {0x1030016, 46},
	};
	// wahs (CC 91)
	inline constexpr ModelId kWahs[] = {
		{0x2060000, 0}, {0x2060003, 1}, {0x2060004, 2}, {0x2060005, 3}, {0x2060006, 4}, {0x2060007, 5}, {0x2060008, 6},
		{0x2060009, 7},
	};
	// stomp models (CC 75)
	inline constexpr ModelId kStomps[] = {
		{0x2050000, 0}, {0x2050002, 1}, {0x2050003, 2}, {0x2050005, 3}, {0x2050004, 4}, {0x2000002, 5}, {0x2000004, 6},
		{0x2000005, 7}, {0x2000007, 8}, {0x20a0000, 9}, {0x2050006, 10}, {0x2050001, 11}, {0x2000006, 12}, {0x2050007, 13},
		{0x2000003, 14}, {0x20a000a, 15}, {0x20a000b, 16}, {0x20a000c, 17}, {0x20a0008, 18}, {0x20a0005, 19},
		{0x20a0006, 20}, {0x20a0007, 21}, {0x20a0003, 22}, {0x20a0004, 23}, {0x20a0009, 24}, {0x20a0001, 25},
		{0x20a0002, 26}, {0x2050008, 27}, {0x2050009, 28}, {0x20a000d, 29}, {0x20a000e, 30},
	};
	// mod models (CC 58)
	inline constexpr ModelId kMods[] = {
		{0x2030004, 0}, {0x2030005, 1}, {0x2030006, 2}, {0x2030007, 3}, {0x2030008, 4}, {0x2030009, 5}, {0x203000a, 6},
		{0x203000b, 7}, {0x203000c, 8}, {0x203000d, 9}, {0x203000e, 10}, {0x2030015, 11}, {0x2030012, 12}, {0x203001e, 13},
		{0x2030014, 14}, {0x203001f, 15}, {0x2030013, 16}, {0x2030011, 17}, {0x203001a, 18}, {0x203001b, 19},
		{0x2030017, 20}, {0x2030018, 21}, {0x2030019, 22}, {0x203001c, 23},
	};
	// delay models (CC 88)
	inline constexpr ModelId kDelays[] = {
		{0x2020002, 0}, {0x2020003, 1}, {0x2020004, 2}, {0x2020005, 3}, {0x2020006, 4}, {0x2020007, 5}, {0x2020008, 6},
		{0x2020009, 7}, {0x202000a, 8}, {0x202000c, 9}, {0x202000b, 10}, {0x202000d, 11}, {0x202000e, 12}, {0x202000f, 13},
	};
	// reverb models (CC 37)
	inline constexpr ModelId kReverbs[] = {
		{0x2040002, 0}, {0x2040003, 1}, {0x2040004, 2}, {0x2040005, 3}, {0x2040006, 4}, {0x2040007, 5}, {0x2040008, 6},
		{0x2040009, 7}, {0x204000a, 8}, {0x204000b, 9}, {0x204000c, 10}, {0x204000d, 11}, {0x204000e, 12}, {0x204000f, 13},
		{0x2040010, 14},
	};

	namespace detail
	{
		inline uint32_t be32(const uint8_t* _p) { return uint32_t(_p[0]) << 24 | uint32_t(_p[1]) << 16 | uint32_t(_p[2]) << 8 | _p[3]; }
		inline uint32_t tag(const char* _s) { return be32(reinterpret_cast<const uint8_t*>(_s)); }

		template <size_t N> int indexOf(const ModelId (&_t)[N], uint32_t _id)
		{
			for (const auto& m : _t) if (m.id == _id) return m.index;
			return -1;
		}
		template <size_t N> uint32_t idOf(const ModelId (&_t)[N], int _index)
		{
			for (const auto& m : _t) if (m.index == _index) return m.id;
			return 0;
		}

		struct Param
		{
			uint32_t id;
			bool isFloat;
			float f;
			int32_t i;
			// Line 6 Edit sometimes marks a float as an int (seen on a stomp parameter): no setting is that large
			double value() const
			{
				if (isFloat) return f;
				if (i > 0xFFFFFF || i < -0xFFFFFF) { float g; std::memcpy(&g, &i, 4); return g; }
				return i;
			}
		};
		struct Model { uint32_t model = 0, slot = 0; bool enabled = false; std::vector<Param> params; };

		// slot ids
		enum : uint32_t
		{
			Misc = 0x10000, Gate = 0x20000, VolPre = 0x20001, Wah = 0x20002, Stomp = 0x20003, ModPre = 0x20004,
			DelayPre = 0x20005, ReverbPre = 0x20006, Amp = 0x30000, Cab = 0x30001, Room = 0x30003, Eq = 0x30004,
			Comp = 0x50000, VolPost = 0x50002, ModPost = 0x50003, DelayPost = 0x50004, ReverbPost = 0x50005
		};
		inline constexpr uint32_t kMiscModel = 0x3e700000, kGateModel = 0x20b0000, kCompModel = 0x20b0001,
			kRoomModel = 0x20b0002, kEqModel = 0x20c0002, kVolModel = 0x2070000;
		inline constexpr int kEqCc[8] = {20, 114, 42, 116, 60, 117, 77, 119};	// EQ 1..4: frequency, gain
	}

	// a .l6t's tone, over _tone: what the file does not set stays as it was. False (and _error says why) if it is not a
	// PODxt tone file; _warnings lists what could not be converted.
	inline bool toTone(const uint8_t* _d, size_t _n, tone::Bytes& _tone, std::string& _error, std::vector<std::string>& _warnings)
	{
		using namespace detail;
		if (_n < 12 || be32(_d) != tag("FORM") || be32(_d + 8) != tag("L6PA")) { _error = "not a Line 6 tone file (.l6t)"; return false; }
		const size_t end = std::min<size_t>(_n, 8 + size_t(be32(_d + 4)));
		std::string name;
		std::vector<Model> models;
		// the chunks of a container, [_p, _e)
		auto walk = [&](auto&& _self, size_t _p, size_t _e, Model* _model) -> void
		{
			while (_p + 8 <= _e)
			{
				const uint32_t id = be32(_d + _p), len = be32(_d + _p + 4);
				const size_t body = _p + 8, next = body + len + (len & 1);
				if (body + len > _e) return;
				if (id == tag("LIST") && len >= 4)
				{
					const uint32_t type = be32(_d + body);
					if (type == tag("PATC")) _self(_self, body + 4, body + len, nullptr);
					else if (type == tag("MODL")) { models.emplace_back(); _self(_self, body + 4, body + len, &models.back()); }
				}
				else if (id == tag("PINF") && len >= 72)
				{
					for (size_t c = 0; c < 32; ++c)
					{
						const uint32_t ch = uint32_t(_d[body + 8 + 2 * c]) << 8 | _d[body + 9 + 2 * c];
						if (ch == 0) break;
						name += ch >= 32 && ch < 127 ? char(ch) : '?';
					}
				}
				else if (id == tag("MINF") && len >= 12 && _model)
				{
					_model->model = be32(_d + body);
					_model->slot = be32(_d + body + 4);
					_model->enabled = _d[body + 11] != 0;
				}
				else if (id == tag("PARM") && len >= 12 && _model)
				{
					Param p{be32(_d + body) & 0xFFFFFF, be32(_d + body + 4) == 1, 0.0f, 0};
					const uint32_t v = be32(_d + body + 8);
					if (p.isFloat) std::memcpy(&p.f, &v, 4);
					else p.i = int32_t(v);
					_model->params.push_back(p);
				}
				_p = next;
			}
		};
		walk(walk, 12, end, nullptr);
		if (models.empty()) { _error = "the file holds no tone"; return false; }

		auto cc = [&](int _cc, long _v) { _tone[32 + size_t(_cc)] = uint8_t(std::clamp<long>(_v, 0, 127)); };
		auto level = [&](int _cc, double _v) { cc(_cc, std::lround(std::clamp(_v, 0.0, 1.0) * 127.0)); };
		auto onOff = [&](int _cc, bool _on) { cc(_cc, _on ? 127 : 0); };
		auto fine = [&](int _msb, int _lsb, long _v)	// a 14-bit value over two controllers
		{
			_v = std::clamp<long>(_v, 0, 16383);
			cc(_msb, _v >> 7);
			cc(_lsb, _v & 127);
		};
		auto model = [&](const char* _what, int _cc, int _index, uint32_t _id)
		{
			if (_index >= 0) cc(_cc, _index);
			else
			{
				char b[96];
				std::snprintf(b, sizeof b, "unknown %s model %#x: kept the current one", _what, unsigned(_id));
				_warnings.push_back(b);
			}
		};

		for (const auto& m : models)
		{
			for (const auto& p : m.params)
			{
				const double v = p.value();
				switch (m.slot)
				{
				case Amp:
					switch (p.id)
					{
					case 0x100003: level(13, v); break;	// drive
					case 0x100000: level(14, v); break;	// bass
					case 0x100001: level(15, v); break;	// mid
					case 0x100002: level(16, v); break;	// treble
					case 0x100004: level(21, v); break;	// presence
					case 0x100005: level(17, v); break;	// channel volume
					}
					break;
				case Cab: if (p.id == 0) cc(70, long(v)); break;		// mic, 0..3
				case Room: if (p.id == 0x100000) level(76, v); break;
				case Gate:
					if (p.id == 0) cc(23, std::lround(-v));			// threshold in dB, 0 .. -96: the unit takes 0..96
					else if (p.id == 3) level(24, v);				// decay
					break;
				case Comp:
					if (p.id == 0x100000) level(9, v);				// threshold
					else if (p.id == 0x100001) level(5, v);			// gain
					break;
				case Stomp: if (p.id >= 0x100001 && p.id <= 0x100005) level(78 + int(p.id - 0x100000), v); break;	// 79..83
				case ModPre: case ModPost:
					switch (p.id)
					{
					case 0x100000: fine(29, 61, std::lround(std::clamp(v, 0.0, 1.0) * 16383)); break;	// speed
					case 0x100001: level(52, v); break;
					case 0x100002: level(53, v); break;
					case 0x100003: level(54, v); break;
					case 0x010001: level(56, v); break;		// mix
					case 0x200000: cc(51, long(v)); break;	// note value
					}
					break;
				case DelayPre: case DelayPost:
					switch (p.id)
					{
					case 0x100000: fine(30, 62, std::lround(std::clamp(v, 0.0, 1.0) * 16383)); break;	// time
					case 0x100001: level(33, v); break;
					case 0x100002: level(35, v); break;
					case 0x100003: level(85, v); break;
					case 0x010001: level(34, v); break;		// mix
					case 0x010002: level(45, v); break;		// D.I. crossover
					case 0x200000: cc(31, long(v)); break;	// note value
					}
					break;
				case ReverbPre: case ReverbPost:
					switch (p.id)
					{
					case 0x100001: level(40, v); break;		// pre-delay
					case 0x100000: level(38, v); break;		// decay
					case 0x100002: level(39, v); break;		// tone
					case 0x010002: level(18, v); break;		// mix: the REVERB knob
					}
					break;
				case Eq: if (p.id >= 0x100000 && p.id <= 0x100007) level(kEqCc[p.id - 0x100000], v); break;
				case VolPre: case VolPost:
					if (p.id == 0x100004) level(46, v);			// minimum
					else if (p.id == 3) level(7, v);				// the pedal's position
					break;
				case Wah: if (p.id == 1) level(4, v); break;		// the pedal's position
				case Misc:
					switch (p.id)
					{
					case 0x200017: level(105, v); break;		// volume with the amp bypassed
					case 0x200001: fine(89, 90, std::lround(std::clamp(v, 30.0, 240.0) * 10)); break;	// tempo, BPM
					case 0x200019: level(48, v); break;		// D.I. model
					case 0x20001a: level(49, v); break;		// D.I. delay
					case 0x200006: cc(65, long(v)); break;		// pedal assign
					case 0x200004: cc(108, long(v)); break;	// tweak parameter
					}
					break;
				}
			}
			switch (m.slot)
			{
			case Amp: model("amp", 12, indexOf(kAmps, m.model), m.model); cc(111, m.enabled ? 0 : 127); break;	// 111: amp off
			case Cab: model("cab", 71, indexOf(kCabs, m.model), m.model); break;
			case Gate: onOff(22, m.enabled); break;
			case Comp: onOff(26, m.enabled); break;
			case Stomp: model("stomp", 75, indexOf(kStomps, m.model), m.model); onOff(25, m.enabled); break;
			case ModPre: case ModPost:
				model("mod", 58, indexOf(kMods, m.model), m.model); onOff(50, m.enabled); onOff(57, m.slot == ModPost); break;
			case DelayPre: case DelayPost:
				model("delay", 88, indexOf(kDelays, m.model), m.model); onOff(28, m.enabled); onOff(87, m.slot == DelayPost); break;
			case ReverbPre: case ReverbPost:
				model("reverb", 37, indexOf(kReverbs, m.model), m.model); onOff(36, m.enabled); onOff(41, m.slot == ReverbPost); break;
			case Eq: onOff(63, m.enabled); break;
			case VolPre: case VolPost: onOff(47, m.slot == VolPost); break;
			case Wah: model("wah", 91, indexOf(kWahs, m.model), m.model); onOff(43, m.enabled); break;
			}
		}
		if (!name.empty())
		{
			name.resize(16, ' ');
			std::copy(name.begin(), name.end(), _tone.begin());
		}
		return true;
	}

	// the tone as a .l6t, laid out as Line 6 Edit writes one for a PODxt. Empty (and _error says why) if a model has no
	// .l6t id.
	inline std::vector<uint8_t> fromTone(const tone::Bytes& _tone, std::string& _error)
	{
		using namespace detail;
		std::vector<uint8_t> out;
		auto u32 = [&](uint32_t _v) { for (int s = 24; s >= 0; s -= 8) out.push_back(uint8_t(_v >> s)); };
		auto open = [&](const char* _id) { for (int k = 0; k < 4; ++k) out.push_back(uint8_t(_id[k])); const size_t at = out.size(); u32(0); return at; };
		auto close = [&](size_t _at)
		{
			const uint32_t len = uint32_t(out.size() - _at - 4);
			for (int k = 0; k < 4; ++k) out[_at + size_t(k)] = uint8_t(len >> (24 - 8 * k));
			if (len & 1) out.push_back(0);
		};
		auto utf16 = [&](const char* _id, const std::string& _s) { const size_t at = open(_id); for (char c : _s) { out.push_back(0); out.push_back(uint8_t(c)); } close(at); };

		const auto v = [&](int _cc) { return int(_tone[32 + size_t(_cc)]); };
		const auto on = [&](int _cc) { return v(_cc) >= 64; };
		const auto lvl = [&](int _cc) { return float(v(_cc)) / 127.0f; };
		const auto fine = [&](int _msb, int _lsb) { return v(_msb) << 7 | v(_lsb); };

		struct P { uint32_t id; bool isFloat; float f; int32_t i; };
		auto modl = [&](uint32_t _model, uint32_t _slot, bool _enabled, const std::vector<P>& _params)
		{
			const size_t list = open("LIST");
			for (char c : std::string("MODL")) out.push_back(uint8_t(c));
			const size_t minf = open("MINF");
			u32(_model); u32(_slot); u32(_enabled ? 1 : 0);
			close(minf);
			for (const auto& p : _params)
			{
				const size_t parm = open("PARM");
				u32(0x3F000000 | p.id);
				u32(p.isFloat ? 1 : 0);
				uint32_t raw;
				if (p.isFloat) std::memcpy(&raw, &p.f, 4); else raw = uint32_t(p.i);
				u32(raw);
				close(parm);
			}
			close(list);
		};
		auto F = [](uint32_t _id, float _f) { return P{_id, true, _f, 0}; };
		auto I = [](uint32_t _id, int32_t _i) { return P{_id, false, 0.0f, _i}; };
		auto modelId = [&](const char* _what, auto& _table, int _index) -> uint32_t
		{
			const uint32_t id = idOf(_table, _index);
			if (id == 0 && _error.empty()) _error = std::string("this ") + _what + " model (number " + std::to_string(_index) + ") has no .l6t id";
			return id;
		};

		const uint32_t amp = modelId("amp", kAmps, v(12)), cab = modelId("cab", kCabs, v(71)), wah = modelId("wah", kWahs, v(91)),
			stomp = modelId("stomp", kStomps, v(75)), mod = modelId("mod", kMods, v(58)), delay = modelId("delay", kDelays, v(88)),
			reverb = modelId("reverb", kReverbs, v(37));
		if (!_error.empty()) return {};

		out.clear();
		const size_t form = open("FORM");
		for (char c : std::string("L6PA")) out.push_back(uint8_t(c));
		{
			const size_t pinf = open("PINF");
			u32(1);
			u32(0x00030002);		// target device: PODxt (MIDI family 3, member 2)
			const std::string name = tone::name(_tone);		// without the padding
			for (size_t c = 0; c < 32; ++c) { out.push_back(0); out.push_back(c < name.size() ? uint8_t(name[c]) : 0); }
			u32(0x03010000);		// firmware 3.01
			close(pinf);
		}

		const size_t patc = open("LIST");
		for (char c : std::string("PATC")) out.push_back(uint8_t(c));
		modl(wah, Wah, on(43), {F(1, lvl(4))});
		modl(stomp, Stomp, on(25), {F(0x100001, lvl(79)), F(0x100002, lvl(80)), F(0x100003, lvl(81)), F(0x100004, lvl(82)), F(0x100005, lvl(83))});
		modl(kGateModel, Gate, on(22), {F(0, -float(std::min(v(23), 96))), F(3, lvl(24))});
		modl(kVolModel, on(47) ? VolPost : VolPre, true, {F(0x100004, lvl(46)), F(3, lvl(7))});
		modl(reverb, on(41) ? ReverbPost : ReverbPre, on(36), {F(0x100001, lvl(40)), F(0x100000, lvl(38)), F(0x100002, lvl(39)), F(0x010002, lvl(18))});
		modl(mod, on(57) ? ModPost : ModPre, on(50),
			 {F(0x100000, float(fine(29, 61)) / 16383.0f), F(0x100001, lvl(52)), F(0x100002, lvl(53)), F(0x100003, lvl(54)),
			  F(0x100004, 0.0f), I(0x200000, v(51)), F(0x010001, lvl(56)), F(0x010002, 0.0f)});
		modl(delay, on(87) ? DelayPost : DelayPre, on(28),
			 {F(0x100000, float(fine(30, 62)) / 16383.0f), F(0x100001, lvl(33)), F(0x100002, lvl(35)), F(0x100003, lvl(85)),
			  F(0x100004, 0.0f), I(0x200000, v(31)), F(0x010001, lvl(34)), F(0x010002, lvl(45))});
		modl(kRoomModel, Room, false, {F(0x100000, lvl(76))});
		modl(kMiscModel, Misc, true,
			 {F(0x200017, lvl(105)), I(0x200018, 0), F(0x20001a, lvl(49)), F(0x200019, lvl(48)), I(0x200007, 0), I(0x200006, v(65)),
			  F(0x200001, float(std::clamp(fine(89, 90), 300, 2400)) / 10.0f), I(0x200004, v(108)), I(0x200016, 0)});
		modl(cab, Cab, true, {I(0, v(70))});
		modl(amp, Amp, !on(111), {F(0x100003, lvl(13)), F(0x100000, lvl(14)), F(0x100001, lvl(15)), F(0x100002, lvl(16)), F(0x100004, lvl(21)), F(0x100005, lvl(17))});
		modl(kCompModel, Comp, on(26), {F(0x100000, lvl(9)), F(0x100001, lvl(5))});
		{
			std::vector<P> eq;
			for (int k = 0; k < 8; ++k) eq.push_back(F(0x100000 + uint32_t(k), lvl(kEqCc[k])));
			for (int k = 8; k < 12; ++k) eq.push_back(I(0x100000 + uint32_t(k), 0));
			modl(kEqModel, Eq, on(63), eq);
		}
		close(patc);
		{
			const size_t unfo = open("LIST");
			for (char c : std::string("UNFO")) out.push_back(uint8_t(c));
			utf16("IAUT", "");
			utf16("IAPP", "Redbean");
			close(unfo);
		}
		close(form);
		return out;
	}
}
