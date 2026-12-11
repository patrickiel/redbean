#pragma once
// Tones as files. A tone is the unit's edit buffer, PodMachine::kToneBytes bytes: a 16-character name, then byte 32 + cc
// holds the value of MIDI controller cc.
// .syx: the unit's own SysEx, F0 00 01 0C 03 then an edit buffer dump (74 id <tone> F7) or a patch dump
// (71 id p1 p2 <tone> F7), as the unit and its editors send them.
// No JUCE here: the plugin uses it, and sim/tone_test checks it against the firmware.

#include "podmachine.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace tone
{
	using Bytes = std::array<uint8_t, PodMachine::kToneBytes>;

	// the first tone in a .syx file
	inline bool fromSyx(const uint8_t* _d, size_t _n, Bytes& _tone)
	{
		for (size_t p = 0; p + 6 < _n; ++p)
		{
			if (_d[p] != 0xF0 || _d[p + 1] != 0x00 || _d[p + 2] != 0x01 || _d[p + 3] != 0x0C || _d[p + 4] != 0x03) continue;
			const size_t head = _d[p + 5] == 0x74 ? 7 : _d[p + 5] == 0x71 ? 9 : 0;
			if (head == 0 || p + head + _tone.size() >= _n || _d[p + head + _tone.size()] != 0xF7) continue;
			const uint8_t* t = _d + p + head;
			if (std::any_of(t, t + _tone.size(), [](uint8_t _b) { return (_b & 0x80) != 0; })) continue;
			std::copy(t, t + _tone.size(), _tone.begin());
			return true;
		}
		return false;
	}

	// an edit buffer dump, as a PODxt sends it
	inline std::vector<uint8_t> toSyx(const Bytes& _tone)
	{
		std::vector<uint8_t> m{0xF0, 0x00, 0x01, 0x0C, 0x03, 0x74, 0x02};
		m.insert(m.end(), _tone.begin(), _tone.end());
		m.push_back(0xF7);
		return m;
	}

	inline std::string name(const Bytes& _tone)
	{
		std::string s(reinterpret_cast<const char*>(_tone.data()), 16);
		s.erase(s.find_last_not_of(' ') + 1);
		return s;
	}
}
