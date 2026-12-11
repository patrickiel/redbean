#!/usr/bin/env python3
"""Makes every firmware-derived file the sim tools and notes use, from your own PODxt update file.

usage: tools/setup_firmware.py PODxt_3_01.xtf

The update file comes from Line 6 (Line 6 Monkey downloads it); it is never part of this repository, and
neither is anything below, which is all derived from it and gitignored:
  firmware/extracted/20_data.raw   the 1 MB flash image (the sim tools load it)
  re/host8051.bin                  the 8051 host program: 64 KB at flash 0x20008
  re/host8051.asm                  its disassembly (tools/dis8051.py)
"""
import os, struct, subprocess, sys, zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FLASH_SIZE = 0x100000
MCU_CODE = 0x20008		# 8-byte header, then the 8051 program (as kMcuCode in sim/podmachine.cpp)


def flash_image(xtf):
	"""The update file is an IFF FORM; one of its chunks is the zlib-packed flash image."""
	if xtf[:4] != b'FORM':
		sys.exit('That is not a PODxt update file (.xtf)')
	end = 8 + struct.unpack('>I', xtf[4:8])[0]
	p = 12
	while p + 8 <= min(end, len(xtf)):
		ln = struct.unpack('>I', xtf[p + 4:p + 8])[0]
		data = xtf[p + 8:p + 8 + ln]
		if data[:1] == b'\x78':
			try:
				flash = zlib.decompress(data)
			except zlib.error:
				flash = b''
			if len(flash) == FLASH_SIZE:
				return flash
		p += 8 + ln + (ln & 1)
	sys.exit('This update file holds no 1 MB flash image')


def check(flash):
	be32 = lambda a: struct.unpack('>I', flash[a:a + 4])[0]
	if be32(0x10000) != 0x5F10 or be32(0x10004) != 0x10CD11D0:
		sys.exit('This flash image is not PODxt firmware 3.01 (only version 3.01 is known to run)')


def write(rel, data):
	path = os.path.join(ROOT, rel)
	os.makedirs(os.path.dirname(path), exist_ok=True)
	with open(path, 'wb') as f:
		f.write(data)
	print(f'{rel}  ({len(data)} bytes)')


def main():
	if len(sys.argv) != 2:
		sys.exit(__doc__)
	with open(sys.argv[1], 'rb') as f:
		flash = flash_image(f.read())
	check(flash)
	write('firmware/extracted/20_data.raw', flash)
	write('re/host8051.bin', flash[MCU_CODE:MCU_CODE + 0x10000])
	asm = subprocess.run([sys.executable, os.path.join(ROOT, 'tools', 'dis8051.py'), os.path.join(ROOT, 're', 'host8051.bin')],
		check=True, capture_output=True).stdout
	write('re/host8051.asm', asm)


if __name__ == '__main__':
	main()
