#pragma once
// The flash image the sim tools run, made from your own update file by tools/setup_firmware.py (never in the repository).
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <vector>

constexpr const char* kFlashFile = "../firmware/extracted/20_data.raw";

inline std::vector<uint8_t> readFlash(const char* _path = kFlashFile)
{
	std::ifstream f(_path, std::ios::binary);
	std::vector<uint8_t> flash{std::istreambuf_iterator<char>(f), {}};
	if (flash.size() != 0x100000)
	{
		fprintf(stderr, "%s: no 1 MB flash image. Run tools/setup_firmware.py <your PODxt_3_01.xtf> first\n", _path);
		exit(1);
	}
	return flash;
}

// the 8051 host program: 64 KB after an 8-byte header at flash 0x20000 (as in podmachine.cpp)
inline std::vector<uint8_t> mcuCode(const std::vector<uint8_t>& _flash)
{
	return {_flash.begin() + 0x20008, _flash.begin() + 0x30008};
}
