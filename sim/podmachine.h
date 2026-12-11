// The whole PODxt: the 8051 host (panel, LCD, MIDI) and the SHARC DSP board, wired as on the unit.
// Runs one audio frame (39062.5 Hz) at a time; the 8051 runs in step with it.
#pragma once
#include "mcs51.h"
#include "poddsp.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

class PodMachine
{
public:
	static constexpr double kRate = 39062.5;	// the DSP's sample rate (60 MHz / 1536)
	static constexpr int kLcdBytes = 2 * 4 * 61;	// two SED1520 controllers, 4 pages of 61 columns
	// a tone (the edit buffer) as the unit's SysEx carries it: a 16-character name, then byte 32 + cc holds the value
	// of MIDI controller cc
	static constexpr size_t kToneBytes = 160;

	// The 1 MB flash image, as unpacked from the update file. False (and error() says why) if it does not look like one.
	bool load(const std::vector<uint8_t>& _flash);
	const std::string& error() const { return m_error; }

	// one frame: the guitar input (mono: _inR is ignored), stereo out, full scale = +-1
	void frame(float _inL, float _inR, float& _outL, float& _outR);

	// a complete MIDI message (SysEx included) into the unit's USB MIDI in. The USB chip hands the 8051 packets on
	// C004 / INT0: a header byte (bit 7 set), 0x20 | (count - 1), then up to 32 MIDI bytes
	void midiMessage(const uint8_t* _d, size_t _n)
	{
		for (size_t p = 0; p < _n; p += 32)
		{
			const size_t k = std::min<size_t>(32, _n - p);
			m_midiQ.push_back(0x80);
			m_midiQ.push_back(uint8_t(0x20 | (k - 1)));
			m_midiQ.insert(m_midiQ.end(), _d + p, _d + p + k);
		}
	}

	// The edit buffer by SysEx (F0 00 01 0C 03 ...): loadTone sends a buffer dump (74) to the unit, requestTone asks
	// for one (75). The DSP answers the 8051 with F0 74 <tone> F7, which the 8051 passes on to USB; it is taken here,
	// on the link, and handed to onTone.
	void loadTone(const uint8_t* _tone)
	{
		std::array<uint8_t, 7 + kToneBytes + 1> m{0xF0, 0x00, 0x01, 0x0C, 0x03, 0x74, 0x02};
		std::copy(_tone, _tone + kToneBytes, m.begin() + 7);
		m.back() = 0xF7;
		midiMessage(m.data(), m.size());
	}
	void requestTone()
	{
		static constexpr uint8_t m[] = {0xF0, 0x00, 0x01, 0x0C, 0x03, 0x75, 0xF7};
		midiMessage(m, sizeof m);
	}
	std::function<void(const uint8_t* _tone)> onTone;	// kToneBytes bytes

	// The front panel, as the 8051 reads it on C006 (all lines active low):
	// - P1.3 low: SAVE, COMP, STOMP, MOD, DELAY, CAB/AIR, TUNER on bits 0..6
	// - P1.4 low: EDIT, soft buttons 1..4, TAP on bits 0..5
	// - neither: the four rotary encoders, two quadrature lines each (AMP MODELS 0/1, SELECT 2/3, EFFECT TWEAK 4/5,
	//   EFFECTS 6/7), sampled by the timer 0 interrupt
	enum Button { Edit, Soft1, Soft2, Soft3, Soft4, Tap, Save, Comp, Stomp, Mod, Delay, Cab, Tuner, NumButtons };
	void setButton(int _b, bool _down) { if (_b >= 0 && _b < NumButtons) m_buttons = _down ? (m_buttons | 1u << _b) : (m_buttons & ~(1u << _b)); }
	// turn encoder _e (0 AMP MODELS, 1 SELECT, 2 EFFECTS, 3 EFFECT TWEAK) by _detents (negative = clockwise)
	void turnEncoder(int _e, int _detents);

	// an amp parameter as the unit holds it, by its MIDI CC number (13 Drive, 14 Bass, 15 Mid, 16 Treble, 21 Presence,
	// 17 Chan Vol, 18 Reverb ...): the DSP's parameter table at DM 0x1B9F8 + cc, which presets, amp models and MIDI all set
	int param(int _cc);

	// the LED latch as the firmware last lit it (C006, written by the timer interrupt; a set bit is lit):
	// bit 1 DELAY, 2 MOD, 3 STOMP, 4 COMP, 5 CAB/AIR, 6 TUNER, 7 SAVE
	uint8_t ledLatch() const { return m_ledLatch; }
	// the TAP LED (P1.7, pulse-width modulated, high = lit), averaged over a few ms: 0..1
	float tapLed() const { return m_tapAvg; }

	// the LCD as the controllers hold it, chip * 244 + page * 61 + column; bit 0 = top row of the page
	const std::array<uint8_t, kLcdBytes>& lcd() const { return m_lcd; }
	uint32_t lcdSerial() const { return m_lcdSerial; }	// bumps whenever the LCD RAM changes

	// the flash as the firmware has programmed it (saved presets, the edit buffer it keeps for the next power-up), and
	// a count that bumps whenever it changes: keep the image to start from next time
	const std::vector<uint8_t>& flash() const { return m_dsp.flash; }
	uint32_t flashSerial() const { return m_dsp.flashSerial(); }

	uint64_t frames() const { return m_frames; }
	mcs51::Cpu* mcu() { return m_mcu.get(); }	// debugging
	std::function<void(uint16_t, uint8_t)> onLcdWrite;	// debugging: address C008..C00B, value
	std::function<void(uint8_t)> onMidiOut;				// bytes the unit sends (MIDI out)
	std::function<void(uint8_t)> onHostByte;			// debugging: 8051 -> DSP
	std::function<void(uint8_t)> onDspByte;			// debugging: DSP -> 8051
	const std::string& fault() const { return m_dsp.fault; }
	PodDsp& dsp() { return m_dsp; }	// debugging

private:
	PodDsp m_dsp;
	std::unique_ptr<mcs51::Cpu> m_mcu;
	std::string m_error;
	uint8_t m_toHost = 0;
	std::array<uint8_t, 2 + kToneBytes + 1> m_dspFrame{};	// a DSP -> 8051 message being received: F0 74 <tone> F7
	size_t m_dspFrameLen = 0;
	void dspFrameByte(uint8_t _b);
	int m_mcuBudget = 0;
	uint64_t m_frames = 0;
	std::array<uint8_t, kLcdBytes> m_lcd{};
	uint32_t m_lcdSerial = 0;
	int m_page[2] = {0, 0}, m_col[2] = {0, 0};
	uint8_t panelRead();
	uint32_t m_buttons = 0;
	uint8_t m_ledLatch = 0xff;
	float m_tapAvg = 0;
	struct Encoder { uint8_t lines = 3; int pending = 0; int phase = 0; uint64_t next = 0; };
	std::array<Encoder, 4> m_enc{};
	void stepEncoders();
	std::deque<uint8_t> m_midiQ;
	uint8_t m_midiByte = 0;
	uint64_t m_midiNext = 0;
};
