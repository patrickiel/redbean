#include "podmachine.h"
#include <algorithm>
#include <cmath>

namespace
{
	constexpr uint8_t TCON = 0x88;
	constexpr int kMcuCyclesPerFrame = 141;		// 8051 machine cycles per audio frame
	constexpr int kMidiFrames = 4;				// bytes from the USB chip, spaced so the 8051's handler keeps up
	constexpr size_t kFlashSize = 0x100000;
	constexpr size_t kMcuCode = 0x20008;		// 8051 program: 64 KB after an 8-byte header

	uint32_t be32(const std::vector<uint8_t>& _b, size_t _o)
	{
		return uint32_t(_b[_o]) << 24 | uint32_t(_b[_o + 1]) << 16 | uint32_t(_b[_o + 2]) << 8 | _b[_o + 3];
	}
}

bool PodMachine::load(const std::vector<uint8_t>& _flash)
{
	if (_flash.size() != kFlashSize || be32(_flash, 0x10000) != 0x5F10 || be32(_flash, 0x10004) != 0x10CD11D0)
	{
		m_error = "not a PODxt 3.01 flash image";
		return false;
	}
	std::vector<uint8_t> code(_flash.begin() + kMcuCode, _flash.begin() + kMcuCode + 0x10000);
	m_mcu = std::make_unique<mcs51::Cpu>(std::move(code));
	if (!m_dsp.load(_flash))
	{
		m_error = "the DSP kernel did not load";
		return false;
	}

	// DSP -> 8051: a byte in the latch raises INT1; reading C002 takes it and tells the DSP (FLAG1)
	m_dsp.onDspByte = [this](uint8_t _b)
	{
		if (onDspByte) onDspByte(_b);
		dspFrameByte(_b);
		m_toHost = _b;
		m_dsp.setHostReadDone(false);
		m_mcu->setSfrValue(TCON, m_mcu->sfrValue(TCON) | 0x08);
	};
	m_mcu->setXRead([this](uint16_t _a, uint8_t& _v)
	{
		if (_a == 0xC002)
		{
			_v = m_toHost;
			m_dsp.setHostReadDone(true);
			m_mcu->setSfrValue(TCON, m_mcu->sfrValue(TCON) & ~0x08);
			return true;
		}
		if (_a == 0xC004)	// USB chip, INT0
		{
			_v = m_midiByte;
			m_mcu->setSfrValue(TCON, m_mcu->sfrValue(TCON) & ~0x02);
			return true;
		}
		if (_a == 0xC006) { _v = panelRead(); return true; }
		if (_a >= 0xC000 && _a < 0xC010) { _v = 0xff; return true; }
		return false;
	});
	// the second serial port (MIDI out): one character time per byte, about 1000 instructions at 31250 baud
	m_mcu->setAltTx([this](uint8_t _b) { if (onMidiOut) onMidiOut(_b); }, 1000);
	m_mcu->setXWrite([this](uint16_t _a, uint8_t _v)
	{
		if (_a == 0xC006) { if (_v != 0xff) m_ledLatch = _v; return true; }
		if (_a == 0xC002) { if (onHostByte) onHostByte(_v); m_dsp.hostWrite(_v); return true; }
		if (_a >= 0xC008 && _a <= 0xC00B)
		{
			if (onLcdWrite) onLcdWrite(_a, _v);
			const int c = (_a - 0xC008) >> 1;
			if (!((_a - 0xC008) & 1))
			{
				if ((_v & 0xFC) == 0xB8) m_page[c] = _v & 3;
				else if (_v < 0x50) m_col[c] = _v;
			}
			else
			{
				if (m_col[c] < 61)
				{
					auto& cell = m_lcd[size_t(c * 244 + m_page[c] * 61 + m_col[c])];
					if (cell != _v) { cell = _v; ++m_lcdSerial; }
				}
				m_col[c] = std::min(m_col[c] + 1, 0x4F);
			}
			return true;
		}
		return _a >= 0xC000 && _a < 0xC010;
	});
	// P3.5: the latch to the DSP is free
	m_mcu->setExternalPins([this](int _port) -> uint8_t { return _port == 3 ? (m_dsp.hostLatchFree() ? 0xff : 0xdf) : 0xff; });
	m_error.clear();
	return true;
}

void PodMachine::frame(float _inL, float _inR, float& _outL, float& _outR)
{
	auto toFixed = [](float _x) { return int32_t(std::lrint(std::clamp(_x, -1.0f, 0.99999994f) * 2147483648.0)); };
	// The guitar input feeds two converter channels: left as is, right through +24 dB of analog gain (it clips first).
	// The kernel's input stage (PM 0x8909) uses the boosted channel / 16 while it is quiet and crossfades to the plain
	// one near full scale: a wider dynamic range. _inR is unused: the PODxt's guitar input is mono.
	(void)_inR;
	const int32_t in[2] = {toFixed(_inL), toFixed(16.0f * _inL)};
	int32_t out[2] = {0, 0};
	if (!m_mcu) { _outL = _outR = 0; return; }

	if (!m_midiQ.empty() && m_frames >= m_midiNext)
	{
		m_midiByte = m_midiQ.front();
		m_midiQ.pop_front();
		m_mcu->setSfrValue(TCON, m_mcu->sfrValue(TCON) | 0x02);
		m_midiNext = m_frames + kMidiFrames;
	}
	stepEncoders();
	m_dsp.frame(in, out);
	m_mcuBudget += kMcuCyclesPerFrame;
	while (m_mcuBudget > 0)
		m_mcuBudget -= m_mcu->step();
	m_tapAvg += ((m_mcu->sfrValue(0x90) & 0x80 ? 1.0f : 0.0f) - m_tapAvg) * (1.0f / 128.0f);
	++m_frames;
	_outL = float(out[0] / 2147483648.0);
	_outR = float(out[1] / 2147483648.0);
}

uint8_t PodMachine::panelRead()
{
	const uint8_t p1 = m_mcu->sfrValue(0x90);
	if (!(p1 & 0x08)) return uint8_t(~(m_buttons >> 6) & 0xff | 0x80);	// SAVE .. TUNER
	if (!(p1 & 0x10)) return uint8_t(~m_buttons & 0x3f | 0xc0);			// EDIT, soft 1..4, TAP
	// the line pairs: AMP MODELS 0/1, SELECT 2/3, EFFECT TWEAK 4/5, EFFECTS 6/7
	static constexpr int shift[4] = {0, 2, 6, 4};
	uint8_t v = 0;
	for (int e = 0; e < 4; ++e) v |= uint8_t(m_enc[size_t(e)].lines << shift[e]);
	return v;
}

void PodMachine::turnEncoder(int _e, int _detents)
{
	if (_e >= 0 && _e < 4) m_enc[size_t(_e)].pending += _detents;
}

// One detent is four quadrature states, each held for kStepFrames so the timer interrupt (one sample about every
// 4.4 frames) sees every one: 11 -> 01 -> 00 -> 10 -> 11 counts one way, 11 -> 10 -> 00 -> 01 -> 11 the other
void PodMachine::stepEncoders()
{
	constexpr int kStepFrames = 24;
	static constexpr uint8_t fwd[4] = {1, 0, 2, 3}, back[4] = {2, 0, 1, 3};
	for (auto& e : m_enc)
	{
		if (e.pending == 0 || m_frames < e.next) continue;
		const bool up = e.pending > 0;
		e.lines = (up ? fwd : back)[e.phase];
		e.next = m_frames + kStepFrames;
		if (++e.phase == 4) { e.phase = 0; e.pending += up ? -1 : 1; }
	}
}

// DSP -> 8051 messages are F0 <command> ... F7; only the edit buffer (74) is kept, for onTone
void PodMachine::dspFrameByte(const uint8_t _b)
{
	if (_b == 0xF0) m_dspFrameLen = 0;
	if (m_dspFrameLen < m_dspFrame.size()) m_dspFrame[m_dspFrameLen] = _b;
	++m_dspFrameLen;
	if (m_dspFrameLen == 2 && m_dspFrame[1] != 0x74) m_dspFrameLen = m_dspFrame.size() + 1;	// not one: wait for the next F0
	if (_b == 0xF7 && m_dspFrameLen == m_dspFrame.size() && m_dspFrame[1] == 0x74 && onTone) onTone(m_dspFrame.data() + 2);
}

int PodMachine::param(const int _cc)
{
	if (_cc < 0 || _cc > 127) return -1;
	return static_cast<int>(m_dsp.cpu.dm_peek(0x1B9F8 + static_cast<uint32_t>(_cc)) & 0x7f);
}
