// PODxt DSP board: ADSP-21065L + flash (DSP 0x01000000, 16-bit words) + SDRAM (0x02000000)
// + host latch (0x00200000, IRQ0 on host write, FLAG1 = DSP may write) + SPORT0/1 chained DMA.
#pragma once
#include "sharc/sharc.h"
#include <cstdint>
#include <deque>
#include <functional>
#include <vector>

class PodDsp
{
public:
	static constexpr int kCyclesPerFrame = 1536;   // 60 MHz / 39.0625 kHz

	PodDsp();
	bool load(const std::vector<uint8_t> &flashImage);   // boots the kernel image at flash 0x10000
	void frame(const int32_t in[2], int32_t out[2]);     // one sample frame: SPORT DMA + 1536 cycles
	void hostWrite(uint8_t b);                           // 8051 -> DSP byte (queued, IRQ0)
	std::function<void(uint32_t)> onFlashRead;          // debug: DSP word address
	std::function<void(uint32_t, uint32_t)> onFlashWrite;   // debug: DSP word address, value (command cycles included)
	std::function<void(uint8_t)> onDspByte;              // DSP -> 8051 byte
	bool hostLatchFree() const { return !latchFull; }    // 8051 P3.5
	void setHostReadDone(bool v) { cpu.set_flag_input(1, v); }   // DSP FLAG1: host took the last byte

	adsp21062_device cpu;
	std::vector<uint8_t> flash;
	std::vector<uint32_t> sdram;
	uint64_t frames = 0;
	std::string fault;
	uint32_t flashSerial() const { return flashChanges; }   // bumps whenever a program or erase changes the flash

private:
	struct Dma { uint32_t cpReg; uint32_t ii = 0, im = 0, c = 0, cp = 0; bool on = false; bool rx; int irq; bool pci = false; };
	Dma dma[4];
	std::deque<uint8_t> hostQ;
	uint32_t latch = 0;
	bool latchFull = false;
	// The flash chip's command interface (AMD-style 29LV800 bottom boot, 16-bit: unlock AA@555, 55@2AA, then the command).
	// Programs and erases finish at once, so the firmware's data polling sees the new contents on its first read.
	int flashCycle = 0;        // bus cycles of the command sequence seen so far (3: the next write is data to program,
	                           // 4: bypass exit 90 seen)
	bool flashErase = false;   // 80 (erase setup) seen: the next unlocked command is 10 (chip) or 30 (sector)
	bool flashId = false;      // autoselect mode: reads give the chip's IDs
	bool flashBypass = false;  // unlock bypass (20): A0 + data programs a word, 90 + 00 leaves
	uint32_t timerCycles = 0;  // timer 0, counting up to its period
	bool mainLoopRan = false;  // the kernel's main loop made its one pass of this frame (see idle_ok)
	uint32_t flashChanges = 0;
	void flashWrite(uint32_t word, uint16_t v);
	uint16_t flashRead(uint32_t word) const;
	void loadTcb(Dma &d, uint32_t cp);
	uint32_t dmaStep(Dma &d, uint32_t v);
};
