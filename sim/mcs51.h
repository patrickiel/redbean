#pragma once
// MCS-51 (8051/8052) instruction set core, enough to run the Keil RTX-51 Tiny firmware of the
// DL4 family controllers: 64 KB external code, 256 bytes of internal RAM, timers 0/1, five
// interrupt sources (only timer 0 is used by these firmwares). Port pins are wired through callbacks.

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

namespace mcs51
{
	class Cpu
	{
	public:
		// level of the port's pins as driven by the outside world (1 = released / pulled up)
		using ExternalPins = std::function<uint8_t(int _port)>;
		// pins an outside push-pull output drives harder than the port's own pull-down: they read the outside
		// level even where the latch holds 0 (a mask, 1 = overridden)
		using DrivenPins = std::function<uint8_t(int _port)>;
		// a port latch was written (any instruction that writes P0..P3)
		using LatchWritten = std::function<void(int _port, uint8_t _latch)>;
		// external data bus: return true when the address belongs to a device (then _v is its value)
		using XRead = std::function<bool(uint16_t _a, uint8_t& _v)>;
		using XWrite = std::function<bool(uint16_t _a, uint8_t _v)>;
		// any SFR write (after it took effect)
		using SfrWritten = std::function<void(uint8_t _a, uint8_t _v)>;

		explicit Cpu(std::vector<uint8_t> _code);

		void reset();

		// one instruction (or an interrupt entry), returns the machine cycles it took
		int step();

		uint64_t cycles() const { return m_cycles; }
		uint16_t pc() const { return m_pc; }

		void setExternalPins(ExternalPins&& _f) { m_extPins = std::move(_f); }
		void setDrivenPins(DrivenPins&& _f) { m_drivenPins = std::move(_f); }
		void setLatchWritten(LatchWritten&& _f) { m_latchWritten = std::move(_f); }
		void setXRead(XRead&& _f) { m_xread = std::move(_f); }
		void setXWrite(XWrite&& _f) { m_xwrite = std::move(_f); }
		void setSfrWritten(SfrWritten&& _f) { m_sfrWritten = std::move(_f); }

		uint8_t sfrValue(uint8_t _a) const { return m_sfr[_a - 0x80]; }
		void setSfrValue(uint8_t _a, uint8_t _v) { m_sfr[_a - 0x80] = _v; }
		std::vector<uint8_t>& xram() { return m_xram; }
		// interrupt request lines beyond the four classic ones: Dallas-style vectors (serial 0x23, timer 2 0x2B, ...)
		void setExtraIrq(uint16_t _vector, bool _pending) { if (_pending) m_extraIrq |= irqBit(_vector); else m_extraIrq &= ~irqBit(_vector); }

		// The A5-prefixed direct forms reach a second SFR bank (80h..FFh). The firmware runs a serial transmitter there:
		// alt 81h = transmit data, alt 80h bit 1 = transmit done (interrupt 0x43, enabled by E8h.2).
		uint8_t altSfr(uint8_t _a) const { return m_altSfr[_a - 0x80]; }
		using AltTx = std::function<void(uint8_t)>;
		void setAltTx(AltTx&& _f, uint32_t _byteCycles) { m_altTx = std::move(_f); m_altByteCycles = _byteCycles; }
		// the standard UART: bytes written to SBUF (TI follows one character time later)
		void setTx(AltTx&& _f) { m_tx = std::move(_f); }

		// the last 256 instruction addresses (debugging): recent(0) = the latest
		uint16_t recent(int _n) const { return m_pcRing[static_cast<uint8_t>(m_pcIdx - 1 - _n)]; }

		uint8_t iram(uint8_t _a) const { return m_iram[_a]; }
		void setIram(uint8_t _a, uint8_t _v) { m_iram[_a] = _v; }
		uint8_t latch(int _port) const { return m_sfr[portSfr(_port) - 0x80]; }

	private:
		enum Sfr : uint8_t
		{
			P0 = 0x80, SP = 0x81, DPL = 0x82, DPH = 0x83, PCON = 0x87, TCON = 0x88, TMOD = 0x89,
			TL0 = 0x8a, TL1 = 0x8b, TH0 = 0x8c, TH1 = 0x8d, P1 = 0x90, SCON = 0x98, SBUF = 0x99,
			P2 = 0xa0, IE = 0xa8, P3 = 0xb0, IP = 0xb8, T2CON = 0xc8, PSW = 0xd0, ACC = 0xe0, B = 0xf0
		};

		static uint8_t portSfr(int _port) { return static_cast<uint8_t>(0x80 + 0x10 * _port); }
		static int sfrPort(uint8_t _a) { return (_a & 0x0f) == 0 && _a >= 0x80 && _a <= 0xb0 ? (_a - 0x80) >> 4 : -1; }

		uint8_t code(uint16_t _a) const { return m_code[_a]; }
		uint8_t fetch() { return m_code[m_pc++]; }

		uint8_t& acc() { return m_sfr[ACC - 0x80]; }
		uint8_t& psw() { return m_sfr[PSW - 0x80]; }
		uint8_t& sfr(uint8_t _a) { return m_sfr[_a - 0x80]; }

		bool cy() const { return m_sfr[PSW - 0x80] & 0x80; }
		void setCy(bool _c) { psw() = static_cast<uint8_t>((psw() & 0x7f) | (_c ? 0x80 : 0)); }
		void setAc(bool _c) { psw() = static_cast<uint8_t>((psw() & 0xbf) | (_c ? 0x40 : 0)); }
		void setOv(bool _c) { psw() = static_cast<uint8_t>((psw() & 0xfb) | (_c ? 0x04 : 0)); }

		uint8_t regAddr(int _n) { return static_cast<uint8_t>((psw() & 0x18) + _n); }
		uint8_t& reg(int _n) { return m_iram[regAddr(_n)]; }

		// direct addressing: below 0x80 internal RAM, above it the SFRs. _rmw: read-modify-write instructions
		// read a port's latch, all others its pins
		uint8_t readDirect(uint8_t _a, bool _rmw = false);
		void writeDirect(uint8_t _a, uint8_t _v);

		bool readBit(uint8_t _bit, bool _rmw = false);
		void writeBit(uint8_t _bit, bool _v);

		uint16_t dptr() const { return static_cast<uint16_t>(m_sfr[DPH - 0x80] << 8 | m_sfr[DPL - 0x80]); }
		void setDptr(uint16_t _v) { m_sfr[DPH - 0x80] = static_cast<uint8_t>(_v >> 8); m_sfr[DPL - 0x80] = static_cast<uint8_t>(_v); }

		void push(uint8_t _v) { m_iram[++sfr(SP)] = _v; }
		uint8_t pop() { return m_iram[sfr(SP)--]; }

		void add(uint8_t _v, bool _carry);
		void subb(uint8_t _v);
		void jumpRel(int8_t _rel) { m_pc = static_cast<uint16_t>(m_pc + _rel); }

		void timers(int _cycles);
		void timersAnyMode(int _cycles);
		bool interrupts();
		bool interruptEntry();

		std::vector<uint8_t> m_code;
		std::array<uint8_t, 256> m_iram{};
		std::array<uint8_t, 128> m_sfr{};
		std::vector<uint8_t> m_xram;
		std::vector<uint8_t> m_edata = std::vector<uint8_t>(0x10000, 0);	// 80C51MX EDATA (universal 7F:0100 up)

		// 80C51MX Universal Memory Map (Philips 51MX architecture reference): 00:0000-7E:FFFF XDATA, 7F:0000-7F:00FF
		// internal RAM, 7F:0100 up EDATA, 80:0000 up CODE
		uint32_t upr(int _i) { return _i ? (uint32_t(reg(7)) << 16 | uint32_t(reg(6)) << 8 | reg(5)) : (uint32_t(reg(3)) << 16 | uint32_t(reg(2)) << 8 | reg(1)); }
		void setUpr(int _i, uint32_t _v) { if (_i) { reg(7) = uint8_t(_v >> 16); reg(6) = uint8_t(_v >> 8); reg(5) = uint8_t(_v); } else { reg(3) = uint8_t(_v >> 16); reg(2) = uint8_t(_v >> 8); reg(1) = uint8_t(_v); } }
		uint8_t uread(uint32_t _u)
		{
			_u &= 0xFFFFFF;
			if (_u >= 0x800000) return m_code[_u & 0xFFFF];
			if (_u >= 0x7F0000) { const uint16_t a = uint16_t(_u); return a < 0x100 ? m_iram[a] : m_edata[a]; }
			return xread(uint16_t(_u));
		}
		void uwrite(uint32_t _u, uint8_t _v)
		{
			_u &= 0xFFFFFF;
			if (_u >= 0x800000) return;		// CODE cannot be written
			if (_u >= 0x7F0000) { const uint16_t a = uint16_t(_u); (a < 0x100 ? m_iram[a] : m_edata[a]) = _v; return; }
			xwrite(uint16_t(_u), _v);
		}

		uint16_t m_pc = 0;
		uint64_t m_cycles = 0;
		int m_inService = -1;			// priority level being served, -1 none
		std::array<int, 2> m_serviceStack{-1, -1};
		int m_serviceDepth = 0;

		static uint32_t irqBit(uint16_t _vector) { return 1u << ((_vector - 3) / 8); }
		uint8_t xread(uint16_t _a) { uint8_t v; if (m_xread && m_xread(_a, v)) return v; return m_xram[_a]; }
		void xwrite(uint16_t _a, uint8_t _v) { if (m_xwrite && m_xwrite(_a, _v)) return; m_xram[_a] = _v; }

		uint32_t m_extraIrq = 0;
		std::array<uint16_t, 256> m_pcRing{};
		uint8_t m_pcIdx = 0;
		bool m_alt = false, m_altNext = false;	// this / the next instruction is A5-prefixed
		std::array<uint8_t, 128> m_altSfr{};
		AltTx m_altTx;
		uint32_t m_altByteCycles = 0, m_altTxLeft = 0, m_txLeft = 0;
		AltTx m_tx;
		XRead m_xread;
		XWrite m_xwrite;
		SfrWritten m_sfrWritten;
		ExternalPins m_extPins;
		DrivenPins m_drivenPins;
		LatchWritten m_latchWritten;
	};
}
