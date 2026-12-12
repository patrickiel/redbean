// Redbean, a proof of concept that runs a Line 6 PODxt: the face of the unit in a WebView, and the unit's own firmware running behind it
// (sim/podmachine: the 8051 host and the SHARC DSP, emulated). The firmware comes from the user's update file
// (PODxt_3_01.xtf), unpacked once into the app data folder; nothing of Line 6's is built into the plugin.
// The eight amp knobs, the pedals, the effect switches and tap tempo are host parameters; they reach the firmware as
// the MIDI controllers the unit answers to, and MIDI from the host goes to the unit's MIDI in. Without firmware a simple stand-in amp plays (StandIn).

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_dsp/juce_dsp.h>

#include "BinaryData.h"
#include "Resampler.h"
#include "l6t.h"
#include "tone.h"
#include "podmachine.h"

#include <thread>

#if JUCE_LINUX || JUCE_BSD
 #include <dlfcn.h>
#endif

namespace
{
	const char* const g_knobIds[] = {"drive", "bass", "mid", "treble", "presence", "chanvol", "output", "reverb"};
	const char* const g_knobNames[] = {"Drive", "Bass", "Middle", "Treble", "Presence", "Channel Volume", "Output", "Reverb"};
	constexpr int g_numKnobs = 8;

	// host parameters beyond the knobs on the face: the pedals, the effect switches and tap tempo, as the MIDI CCs the
	// unit answers to (MIDI CC Reference, PODxt column; each checked against the firmware). Switches follow the unit
	// (presets, the panel's buttons); the pedals are realtime and kept out of presets, and a tap is a trigger.
	struct Control
	{
		enum Kind { Pedal, Switch, Tap };
		const char* id;
		const char* name;
		int cc;
		Kind kind;
		int defaultValue;	// Pedal: 0..127, otherwise 0 / 1
	};
	constexpr Control g_controls[] = {
		{"wahpos", "Wah Position", 4, Control::Pedal, 64},
		{"volpedal", "Volume Pedal", 7, Control::Pedal, 127},
		{"gate", "Noise Gate On", 22, Control::Switch, 0},
		{"stomp", "Stomp On", 25, Control::Switch, 0},
		{"comp", "Comp On", 26, Control::Switch, 0},
		{"delay", "Delay On", 28, Control::Switch, 0},
		{"reverbon", "Reverb On", 36, Control::Switch, 0},
		{"wah", "Wah On", 43, Control::Switch, 0},
		{"mod", "Mod On", 50, Control::Switch, 0},
		{"eq", "EQ On", 63, Control::Switch, 0},
		{"tap", "Tap Tempo", 64, Control::Tap, 0}};
	constexpr int g_numControls = static_cast<int>(std::size(g_controls));

	constexpr int g_pageW = 670, g_pageH = 474;		// the stage plus the top bar, as fit() in ui/index.html

	juce::WebBrowserComponent::Options baseOptions()
	{
		return juce::WebBrowserComponent::Options{}
#if JUCE_WINDOWS
			.withBackend(juce::WebBrowserComponent::Options::Backend::webview2)
			.withWinWebView2Options(juce::WebBrowserComponent::Options::WinWebView2{}
				.withUserDataFolder(juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Redbean").getChildFile("WebView2")))
#endif
			.withNativeIntegrationEnabled();
	}

	bool webViewAvailable()
	{
#if JUCE_LINUX || JUCE_BSD
		static const bool installed = []
		{
			for (const char* name : {"libwebkit2gtk-4.1.so.0", "libwebkit2gtk-4.0.so.37"})
				if (void* lib = dlopen(name, RTLD_LAZY | RTLD_LOCAL)) { dlclose(lib); return true; }
			return false;
		}();
		if (!installed) return false;
#endif
		return juce::WebBrowserComponent::areOptionsSupported(baseOptions());
	}
}

// stand-in sound, so the panel can be played: a generic amp, voiced a little by the Amp Models position
class StandIn
{
public:
	void prepare(double _sr, int _block)
	{
		m_sr = _sr;
		const juce::dsp::ProcessSpec spec{_sr, static_cast<juce::uint32>(_block), 2};
		for (auto* f : {&m_inHp, &m_preEmph, &m_bass, &m_mid, &m_treble, &m_presence, &m_cabHp, &m_cabLp1, &m_cabLp2, &m_cabPeak})
			f->prepare(spec), f->reset();
		m_reverb.prepare(spec); m_reverb.reset();
		m_dirty = true;
	}

	void set(const std::array<int, 8>& _k, int _amp)
	{
		if (_k != m_k || _amp != m_amp) { m_k = _k; m_amp = _amp; m_dirty = true; }
	}

	void process(juce::AudioBuffer<float>& _buf)
	{
		if (m_dirty) update();
		juce::dsp::AudioBlock<float> block(_buf);
		juce::dsp::ProcessContextReplacing<float> ctx(block);
		m_inHp.process(ctx); m_preEmph.process(ctx);
		for (int c = 0; c < _buf.getNumChannels(); ++c)
		{
			auto* d = _buf.getWritePointer(c);
			for (int i = 0; i < _buf.getNumSamples(); ++i)
			{
				const float x = d[i] * m_gain;
				d[i] = std::tanh(x + m_bias) - std::tanh(m_bias);	// asymmetric soft clip: even harmonics
			}
		}
		m_bass.process(ctx); m_mid.process(ctx); m_treble.process(ctx); m_presence.process(ctx);
		m_cabHp.process(ctx); m_cabPeak.process(ctx); m_cabLp1.process(ctx); m_cabLp2.process(ctx);
		_buf.applyGain(m_level);
		m_reverb.process(ctx);
		_buf.applyGain(m_output);
	}

private:
	using Filter = juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>, juce::dsp::IIR::Coefficients<float>>;
	static float norm(int _v) { return static_cast<float>(_v) / 127.0f; }

	void update()
	{
		m_dirty = false;
		using C = juce::dsp::IIR::Coefficients<float>;
		const double sr = m_sr;
		const float drive = norm(m_k[0]), bass = norm(m_k[1]), mid = norm(m_k[2]), treble = norm(m_k[3]), pres = norm(m_k[4]);
		const float chan = norm(m_k[5]), out = norm(m_k[6]), rev = norm(m_k[7]);
		// models further along the list are voiced hotter (the manual's list runs roughly clean → high gain)
		const float heat = static_cast<float>(m_amp) / 35.0f;
		const float gainDb = 0.0f + 46.0f * drive * (0.45f + 0.75f * heat);
		m_gain = juce::Decibels::decibelsToGain(gainDb);
		m_bias = 0.15f + 0.2f * heat;
		*m_inHp.state = *C::makeHighPass(sr, 70.0);
		*m_preEmph.state = *C::makeHighShelf(sr, 700.0, 0.7, juce::Decibels::decibelsToGain(3.0f + 6.0f * heat));
		*m_bass.state = *C::makeLowShelf(sr, 120.0, 0.7, juce::Decibels::decibelsToGain(-12.0f + 24.0f * bass));
		*m_mid.state = *C::makePeakFilter(sr, 650.0, 0.8, juce::Decibels::decibelsToGain(-12.0f + 24.0f * mid));
		*m_treble.state = *C::makeHighShelf(sr, 2200.0, 0.7, juce::Decibels::decibelsToGain(-12.0f + 24.0f * treble));
		*m_presence.state = *C::makePeakFilter(sr, 4500.0, 1.0, juce::Decibels::decibelsToGain(-6.0f + 12.0f * pres));
		*m_cabHp.state = *C::makeHighPass(sr, 90.0, 0.8);
		*m_cabPeak.state = *C::makePeakFilter(sr, 2400.0, 1.2, juce::Decibels::decibelsToGain(4.0f));
		*m_cabLp1.state = *C::makeLowPass(sr, 5200.0, 0.75);
		*m_cabLp2.state = *C::makeLowPass(sr, 6000.0, 0.6);
		// louder drive needs less make-up; Chan Vol and Output as on the unit
		m_level = juce::Decibels::decibelsToGain(-6.0f - 0.25f * gainDb) * (chan * 2.0f);
		m_output = out * out * 2.0f;
		juce::dsp::Reverb::Parameters p;
		p.roomSize = 0.55f; p.damping = 0.45f; p.width = 1.0f; p.wetLevel = 0.5f * rev; p.dryLevel = 1.0f - 0.35f * rev;
		m_reverb.setParameters(p);
	}

	double m_sr = 48000.0;
	std::array<int, 8> m_k{64, 64, 64, 64, 64, 64, 64, 64};
	int m_amp = 18;
	bool m_dirty = true;
	float m_gain = 1.0f, m_bias = 0.2f, m_level = 1.0f, m_output = 0.5f;
	Filter m_inHp, m_preEmph, m_bass, m_mid, m_treble, m_presence, m_cabHp, m_cabLp1, m_cabLp2, m_cabPeak;
	juce::dsp::Reverb m_reverb;
};

// ---------------------------------------------------------------------------------------------- the firmware file
namespace firmware
{
	constexpr size_t kFlashSize = 0x100000;

	bool looksLikeFlash(const std::vector<uint8_t>& _f)
	{
		return _f.size() == kFlashSize && _f[0x10002] == 0x5F && _f[0x10003] == 0x10 && _f[0x10004] == 0x10 && _f[0x10005] == 0xCD;
	}

	// PODxt_3_01.xtf (an IFF FORM: one of its chunks is the zlib-packed 1 MB flash image), or that image itself
	std::vector<uint8_t> unpack(const juce::MemoryBlock& _file, juce::String& _error)
	{
		const auto* b = static_cast<const uint8_t*>(_file.getData());
		const size_t n = _file.getSize();
		if (n == kFlashSize)
		{
			std::vector<uint8_t> f(b, b + n);
			if (looksLikeFlash(f)) return f;
		}
		auto be32 = [&](size_t _o) { return uint32_t(b[_o]) << 24 | uint32_t(b[_o + 1]) << 16 | uint32_t(b[_o + 2]) << 8 | b[_o + 3]; };
		if (n < 12 || std::memcmp(b, "FORM", 4) != 0)
		{
			_error = "Not a PODxt .xtf file";
			return {};
		}
		const size_t end = std::min(n, size_t(8) + be32(4));
		for (size_t p = 12; p + 8 <= end;)
		{
			const size_t len = be32(p + 4);
			const size_t d = p + 8;
			if (d + len > n) break;
			if (len > 2 && b[d] == 0x78)	// zlib
			{
				juce::MemoryInputStream raw(b + d, len, false);
				juce::GZIPDecompressorInputStream z(&raw, false, juce::GZIPDecompressorInputStream::zlibFormat);
				juce::MemoryBlock out;
				z.readIntoMemoryBlock(out);
				std::vector<uint8_t> f(static_cast<const uint8_t*>(out.getData()), static_cast<const uint8_t*>(out.getData()) + out.getSize());
				if (looksLikeFlash(f)) return f;
			}
			p = d + len + (len & 1);
		}
		_error = "Needs firmware 3.01";
		return {};
	}

	juce::File storedImage()
	{
		return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Redbean").getChildFile("flash.bin");
	}
}

// ---------------------------------------------------------------------------------------------- processor
class PodProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
	// CC numbers of the amp knobs, as the unit sends and receives them (manual, MIDI appendix); Output is the analog
	// master volume, applied here
	static constexpr int kKnobCc[g_numKnobs] = {13, 14, 15, 16, 21, 17, -1, 18};
	static constexpr int kPrimeFrames = 64;		// machine frames of output kept ahead of the host

	PodProcessor()
		: AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
										  .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
		  m_state(*this, nullptr, "Redbean", layout())
	{
		for (int i = 0; i < g_numKnobs; ++i)
		{
			m_knobs[static_cast<size_t>(i)] = m_state.getRawParameterValue(g_knobIds[i]);
			m_fromUnit[static_cast<size_t>(i)].store(-1);
		}
		for (int i = 0; i < g_numControls; ++i)
		{
			m_controls[static_cast<size_t>(i)] = m_state.getRawParameterValue(g_controls[i].id);
			m_ctlFromUnit[static_cast<size_t>(i)].store(-1);
		}
		m_ctlApplied.fill(-1);
		m_flashCopy.resize(firmware::kFlashSize);
		startTimerHz(30);
		const auto stored = firmware::storedImage();
		juce::MemoryBlock mb;
		if (stored.existsAsFile() && stored.loadFileAsData(mb))
		{
			juce::String err;
			auto flash = firmware::unpack(mb, err);
			if (!flash.empty()) boot(std::move(flash));
			else setStatus(err);
		}
		else
			setStatus("No firmware: drop a .xtf here");
	}

	~PodProcessor() override
	{
		stopTimer();
		if (m_bootThread.joinable()) m_bootThread.join();
		// the audio has stopped: keep what the unit wrote, even in the middle of a save (the firmware recovers from that
		// as from a power cut: it starts from the preset bank whose last write completed)
		if (m_machine != nullptr && m_flashPending) handOverFlash();
		storeFlash();
		delete m_ready.exchange(nullptr);
		delete m_retired.exchange(nullptr);
		delete m_machine;
	}

	static juce::AudioProcessorValueTreeState::ParameterLayout layout()
	{
		juce::AudioProcessorValueTreeState::ParameterLayout l;
		for (int i = 0; i < g_numKnobs; ++i)
			l.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{g_knobIds[i], 1}, g_knobNames[i], 0, 127, 64));
		for (const auto& c : g_controls)
		{
			if (c.kind == Control::Pedal)
				l.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{c.id, 1}, c.name, 0, 127, c.defaultValue));
			else
				l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{c.id, 1}, c.name, c.defaultValue != 0));
		}
		return l;
	}

	juce::AudioProcessorValueTreeState& state() { return m_state; }

	const juce::String getName() const override { return "Redbean"; }
	bool acceptsMidi() const override { return true; }
	bool producesMidi() const override { return false; }
	double getTailLengthSeconds() const override { return 0.0; }
	int getNumPrograms() override { return 1; }
	int getCurrentProgram() override { return 0; }
	void setCurrentProgram(int) override {}
	const juce::String getProgramName(int) override { return {}; }
	void changeProgramName(int, const juce::String&) override {}

	bool isBusesLayoutSupported(const BusesLayout& _l) const override
	{
		const auto in = _l.getMainInputChannelSet(), out = _l.getMainOutputChannelSet();
		return out == juce::AudioChannelSet::stereo() && (in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono());
	}

	void prepareToPlay(double _sr, int _block) override
	{
		m_standIn.prepare(_sr, _block);
		m_sampleRate = _sr;
		m_toMachine.setRates(_sr, PodMachine::kRate);
		m_fromMachine.setRates(PodMachine::kRate, _sr);
		primeOutput();
		m_inL.resize(4096); m_inR.resize(4096); m_outL.resize(4096); m_outR.resize(4096);
		const double latency = StreamResampler::Delay + (kPrimeFrames + StreamResampler::Delay) / PodMachine::kRate * _sr;
		setLatencySamples(juce::roundToInt(latency));
	}
	void releaseResources() override {}

	// ------------------------------------------------------------------ firmware (message thread)
	// a file from the user: unpack, keep a copy for next time, start it
	bool installFirmware(const juce::MemoryBlock& _file, juce::String& _message)
	{
		juce::String err;
		auto flash = firmware::unpack(_file, err);
		if (flash.empty()) { _message = err; return false; }
		const auto f = firmware::storedImage();
		f.getParentDirectory().createDirectory();
		f.replaceWithData(flash.data(), flash.size());
		boot(std::move(flash));
		_message = "Firmware installed";
		return true;
	}

	// ------------------------------------------------------------------ tones (message thread)
	// a tone into the unit's edit buffer, from the next audio block
	bool loadTone(const tone::Bytes& _tone)
	{
		if (!m_running) return false;
		const juce::SpinLock::ScopedLockType l(m_toneLock);
		m_toneIn = _tone;
		m_toneInPending = true;
		return true;
	}
	// ask the unit for its edit buffer; takeTone has it once the unit has answered
	bool requestTone()
	{
		if (!m_running) return false;
		m_toneAnswered = false;
		m_toneWanted = true;
		return true;
	}
	bool takeTone(tone::Bytes& _tone)
	{
		if (!m_toneAnswered.exchange(false, std::memory_order_acquire)) return false;
		_tone = m_toneOut;		// the audio thread writes it only after another requestTone
		return true;
	}

	juce::String status() const { const juce::ScopedLock l(m_statusLock); return m_status; }
	bool firmwareRunning() const { return m_running.load(); }
	bool firmwareStarting() const { return m_starting.load(); }

	// the LCD as the firmware last drew it (editor timer): true if it changed since _serial
	bool lcd(std::array<uint8_t, PodMachine::kLcdBytes>& _out, uint32_t& _serial) const
	{
		for (int tries = 0; tries < 4; ++tries)
		{
			const uint32_t s0 = m_lcdSeq.load(std::memory_order_acquire);
			if (s0 & 1) continue;
			if (s0 == _serial) return false;
			_out = m_lcdShared;
			std::atomic_thread_fence(std::memory_order_acquire);
			if (m_lcdSeq.load(std::memory_order_relaxed) == s0) { _serial = s0; return true; }
		}
		return false;
	}

	// the panel's endless knobs and buttons (message thread): they reach the unit as its own panel lines
	void panelEncoder(const juce::String& _id, int _delta)
	{
		// encoder lines 0/1 .. 6/7; the UI's positive delta is clockwise, PodMachine's negative one
		static const char* const ids[4] = {"amp", "select", "effects", "tweak"};
		for (int e = 0; e < 4; ++e)
			if (_id == ids[e]) m_encDelta[static_cast<size_t>(e)] -= _delta;
	}
	void panelButton(const juce::String& _id, bool _down)
	{
		const int b = buttonIndex(_id);
		if (b < 0) return;
		if (_down) m_buttonsDown |= 1u << b;
		else m_buttonsDown &= ~(1u << b);
	}
	static int buttonIndex(const juce::String& _id)
	{
		static const std::pair<const char*, int> map[] = {
			{"edit", PodMachine::Edit}, {"soft1", PodMachine::Soft1}, {"soft2", PodMachine::Soft2}, {"soft3", PodMachine::Soft3},
			{"soft4", PodMachine::Soft4}, {"tap", PodMachine::Tap}, {"save", PodMachine::Save}, {"comp", PodMachine::Comp},
			{"stomp", PodMachine::Stomp}, {"mod", PodMachine::Mod}, {"delay", PodMachine::Delay}, {"cab", PodMachine::Cab},
			{"tune", PodMachine::Tuner}};
		for (const auto& [id, b] : map)
			if (_id == id) return b;
		return -1;
	}

	// a knob held in the editor's hand: the unit does not move it meanwhile (message thread)
	void setKnobHeld(int _i, bool _held) { m_knobHeld[static_cast<size_t>(_i)] = _held; }

	// the unit moved a knob (a new preset or amp model, MIDI): the parameter follows, so the page and the host see it.
	// Runs from the processor's own timer and from the editor's (some hosts drive only the editor's).
	void timerCallback() override { followUnit(); storeFlash(); }

	// "Knobs follow presets" (on by default, saved with the project): whether the unit's own changes move the knobs
	bool knobsFollow() const { return m_follow.load(); }
	void setKnobsFollow(bool _on)
	{
		m_follow = _on;
		m_state.state.setProperty(kFollowProp, _on, nullptr);
		m_unitApplied.fill(-1);		// switched on: catch up with the unit at once
		m_ctlApplied.fill(-1);
	}

	void followUnit()
	{
		if (!m_follow) return;
		for (int k = 0; k < g_numKnobs; ++k)
		{
			const auto u = static_cast<size_t>(k);
			const int f = m_fromUnit[u].load(std::memory_order_relaxed);
			if (f < 0 || f == m_unitApplied[u]) continue;
			m_unitApplied[u] = f;
			if (m_knobHeld[u]) continue;
			auto* p = m_state.getParameter(g_knobIds[k]);
			if (juce::roundToInt(p->convertFrom0to1(p->getValue())) == f) continue;
			p->beginChangeGesture();
			p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(f)));
			p->endChangeGesture();
		}
		// the effect switches, as a preset or the panel's buttons set them
		for (int c = 0; c < g_numControls; ++c)
		{
			const auto u = static_cast<size_t>(c);
			const int f = m_ctlFromUnit[u].load(std::memory_order_relaxed);
			if (f < 0 || f == m_ctlApplied[u]) continue;
			m_ctlApplied[u] = f;
			auto* p = m_state.getParameter(g_controls[c].id);
			if (juce::roundToInt(p->convertFrom0to1(p->getValue())) == f) continue;
			p->beginChangeGesture();
			p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(f)));
			p->endChangeGesture();
		}
	}


	// LEDs as the firmware lights them: bit n = PodMachine::Button n lit
	uint32_t leds() const { return m_leds.load(std::memory_order_relaxed); }

	// ------------------------------------------------------------------ audio
	void processBlock(juce::AudioBuffer<float>& _buf, juce::MidiBuffer& _midi) override
	{
		juce::ScopedNoDenormals noDenormals;
		const int n = _buf.getNumSamples();
		if (getTotalNumInputChannels() == 1 && _buf.getNumChannels() > 1)
			_buf.copyFrom(1, 0, _buf, 0, 0, n);
		std::array<int, g_numKnobs> k{};
		for (int i = 0; i < g_numKnobs; ++i)
			k[static_cast<size_t>(i)] = juce::roundToInt(m_knobs[static_cast<size_t>(i)]->load());
		std::array<int, g_numControls> ctl{};		// Pedal 0..127, otherwise 0 / 1
		for (int i = 0; i < g_numControls; ++i)
			ctl[static_cast<size_t>(i)] = juce::roundToInt(m_controls[static_cast<size_t>(i)]->load());

		if (auto* fresh = m_ready.exchange(nullptr))
		{
			delete m_retired.exchange(m_machine);	// the previous unit, if the editor's timer has not freed it yet
			m_machine = fresh;
			m_machineGen = m_readyGen.load();
			m_flashSerialSeen = 0;					// anything it wrote while starting is kept too
			m_flashPending = false;					// ... and nothing of the unit it replaces
			m_sentKnobs = k;						// the preset's own settings stand until a knob moves
			m_unitKnobs.fill(-1);					// ... and the knobs follow them
			m_ctlSent = ctl;
			m_ctlUnit.fill(-1);
			primeOutput();
			m_running = true;
		}

		if (m_machine == nullptr)
		{
			m_standIn.set(k, 18);
			m_standIn.process(_buf);
			return;
		}

		// MIDI: from the host, then the panel's, then knobs that moved
		for (const auto m : _midi)
		{
			if (m.numBytes > 0) m_machine->midiMessage(m.data, static_cast<size_t>(m.numBytes));
		}
		// the panel: buttons held at least kMinHoldFrames so the firmware's scan sees short clicks
		{
			const uint32_t want = m_buttonsDown.load(std::memory_order_relaxed);
			const uint64_t now = m_machine->frames();
			for (int b = 0; b < PodMachine::NumButtons; ++b)
			{
				const bool w = (want >> b) & 1, held = (m_buttonsHeld >> b) & 1;
				if (w && !held) { m_buttonsHeld |= 1u << b; m_pressedAt[static_cast<size_t>(b)] = now; m_machine->setButton(b, true); }
				else if (!w && held && now - m_pressedAt[static_cast<size_t>(b)] >= kMinHoldFrames) { m_buttonsHeld &= ~(1u << b); m_machine->setButton(b, false); }
			}
			for (int e = 0; e < 4; ++e)
				if (const int d = m_encDelta[static_cast<size_t>(e)].exchange(0)) m_machine->turnEncoder(e, d);
		}
		// tones: one to load (if the message thread is not writing it just now, else next block), a request for the unit's
		{
			const juce::SpinLock::ScopedTryLockType l(m_toneLock);
			if (l.isLocked() && m_toneInPending)
			{
				m_toneInPending = false;
				m_machine->loadTone(m_toneIn.data());
			}
		}
		if (m_toneWanted.exchange(false))
		{
			m_toneAsked = true;
			m_machine->requestTone();
		}
		// a knob that moved goes to the unit, unless the unit already has that value (it moved the knob itself)
		for (int i = 0; i < g_numKnobs; ++i)
		{
			const auto u = static_cast<size_t>(i);
			if (kKnobCc[i] < 0 || k[u] == m_sentKnobs[u]) continue;
			m_sentKnobs[u] = k[u];
			if (k[u] == m_unitKnobs[u]) continue;
			const uint8_t b[3] = {0xB0, uint8_t(kKnobCc[i]), uint8_t(k[u])};
			m_machine->midiMessage(b, 3);
		}
		// ... and so does a pedal or switch that moved; a tap is each off-to-on
		for (int i = 0; i < g_numControls; ++i)
		{
			const auto u = static_cast<size_t>(i);
			const auto& c = g_controls[i];
			if (ctl[u] == m_ctlSent[u]) continue;
			const bool tap = c.kind == Control::Tap && ctl[u] != 0;
			m_ctlSent[u] = ctl[u];
			if (c.kind == Control::Tap ? !tap : ctl[u] == m_ctlUnit[u]) continue;
			const int v = c.kind == Control::Pedal ? ctl[u] : 127 * (ctl[u] != 0);
			const uint8_t b[3] = {0xB0, uint8_t(c.cc), uint8_t(v)};
			m_machine->midiMessage(b, 3);
		}

		// into the unit at its rate, through it, and back
		const float* inL = _buf.getReadPointer(0);
		const float* inR = _buf.getNumChannels() > 1 ? _buf.getReadPointer(1) : inL;
		m_toMachine.push(inL, inR, static_cast<size_t>(n));
		for (size_t avail; (avail = std::min(m_toMachine.available(), m_inL.size())) > 0;)
		{
			m_toMachine.pull(m_inL.data(), m_inR.data(), avail);
			for (size_t i = 0; i < avail; ++i)
			{
				// the guitar input is mono
				const float x = 0.5f * (m_inL[i] + m_inR[i]);
				m_machine->frame(x, x, m_outL[i], m_outR[i]);
			}
			m_fromMachine.push(m_outL.data(), m_outR.data(), avail);
		}
		auto* outL = _buf.getWritePointer(0);
		auto* outR = _buf.getNumChannels() > 1 ? _buf.getWritePointer(1) : nullptr;
		const size_t have = std::min(m_fromMachine.available(), static_cast<size_t>(n));
		std::vector<float>& tmpR = m_tmpR;
		tmpR.resize(static_cast<size_t>(n));
		m_fromMachine.pull(outL, tmpR.data(), have);
		for (size_t i = have; i < static_cast<size_t>(n); ++i) outL[i] = tmpR[i] = 0.0f;
		const float o = static_cast<float>(k[6]) / 64.0f, vol = o * o;	// 64 = unity, 127 = +12 dB
		for (int i = 0; i < n; ++i)
		{
			outL[i] *= vol;
			if (outR) outR[i] = tmpR[static_cast<size_t>(i)] * vol;
		}

		// the LCD, for the editor
		if (m_machine->lcdSerial() != m_lcdSerialSeen)
		{
			m_lcdSerialSeen = m_machine->lcdSerial();
			const uint32_t s = m_lcdSeq.load(std::memory_order_relaxed);
			m_lcdSeq.store(s + 1, std::memory_order_relaxed);
			std::atomic_thread_fence(std::memory_order_release);
			m_lcdShared = m_machine->lcd();
			m_lcdSeq.store(s + 2, std::memory_order_release);
		}
		{
			const uint8_t l = m_machine->ledLatch();
			uint32_t leds = 0;
			static constexpr int bit[8] = {-1, PodMachine::Delay, PodMachine::Mod, PodMachine::Stomp, PodMachine::Comp, PodMachine::Cab, PodMachine::Tuner, PodMachine::Save};
			for (int i = 1; i < 8; ++i)
				if (l & (1 << i)) leds |= 1u << bit[i];
			if (m_machine->tapLed() > 0.5f) leds |= 1u << PodMachine::Tap;
			m_leds.store(leds, std::memory_order_relaxed);
		}
		// the unit's own knob values (preset and amp model changes, MIDI, the firmware's edits): the editor follows them
		for (int i = 0; i < g_numKnobs; ++i)
		{
			const auto u = static_cast<size_t>(i);
			if (kKnobCc[i] < 0) continue;
			const int v = m_machine->param(kKnobCc[i]);
			if (v != m_unitKnobs[u]) { m_unitKnobs[u] = v; m_fromUnit[u].store(v, std::memory_order_relaxed); }
		}
		// the switches as the unit holds them (on at 64 and up, as it reads them)
		for (int i = 0; i < g_numControls; ++i)
		{
			if (g_controls[i].kind != Control::Switch) continue;
			const auto u = static_cast<size_t>(i);
			const int v = m_machine->param(g_controls[i].cc) >= 64 ? 1 : 0;
			if (v != m_ctlUnit[u]) { m_ctlUnit[u] = v; m_ctlFromUnit[u].store(v, std::memory_order_relaxed); }
		}
		// the flash: once the firmware has left it alone for a while (a save is a few seconds of writes), hand a copy over
		// to be stored
		if (m_machine->flashSerial() != m_flashSerialSeen)
		{
			m_flashSerialSeen = m_machine->flashSerial();
			m_flashChangedAt = m_machine->frames();
			m_flashPending = true;
		}
		else if (m_flashPending && m_machine->frames() - m_flashChangedAt >= kFlashQuietFrames)
			handOverFlash();
		if (!m_machine->fault().empty() && !m_faultReported.exchange(true))
			m_faultPending = true;
	}

	bool takeFault() { return m_faultPending.exchange(false); }
	juce::String faultText() const { return m_machine ? juce::String(m_machine->fault()) : juce::String(); }
	void freeRetired() { delete m_retired.exchange(nullptr); }

	bool hasEditor() const override { return true; }
	juce::AudioProcessorEditor* createEditor() override;

	void getStateInformation(juce::MemoryBlock& _dest) override
	{
		if (auto xml = m_state.copyState().createXml())
			copyXmlToBinary(*xml, _dest);
	}
	void setStateInformation(const void* _data, int _size) override
	{
		if (auto xml = getXmlFromBinary(_data, _size))
			if (xml->hasTagName(m_state.state.getType()))
			{
				m_state.replaceState(juce::ValueTree::fromXml(*xml));
				setKnobsFollow(static_cast<bool>(m_state.state.getProperty(kFollowProp, true)));
			}
	}

private:
	void setStatus(const juce::String& _s) { const juce::ScopedLock l(m_statusLock); m_status = _s; }

	// audio thread (PodMachine::onTone): the unit's edit buffer, kept if requestTone asked for it
	void tookTone(const uint8_t* _tone)
	{
		if (!m_toneAsked.exchange(false)) return;
		std::copy(_tone, _tone + PodMachine::kToneBytes, m_toneOut.begin());
		m_toneAnswered.store(true, std::memory_order_release);
	}

	// audio thread (or after it has stopped): copy the unit's flash for storeFlash, unless the message thread is reading
	// the last copy (then the next block tries again)
	void handOverFlash()
	{
		const juce::SpinLock::ScopedTryLockType l(m_flashLock);
		if (!l.isLocked()) return;
		const auto& f = m_machine->flash();
		std::copy(f.begin(), f.begin() + static_cast<std::ptrdiff_t>(std::min(f.size(), m_flashCopy.size())), m_flashCopy.begin());
		m_flashCopyGen = m_machineGen;
		m_flashPending = false;
		m_flashToStore = true;
	}

	// message thread: the unit's flash replaces the stored image, so its presets are there next time. Not if another
	// firmware has been installed since that unit started.
	void storeFlash()
	{
		if (!m_flashToStore.exchange(false)) return;
		std::vector<uint8_t> f;
		{
			const juce::SpinLock::ScopedLockType l(m_flashLock);
			if (m_flashCopyGen != m_bootGen) return;
			f = m_flashCopy;
		}
		const auto file = firmware::storedImage();
		if (!file.replaceWithData(f.data(), f.size()))
			setStatus("Presets not saved");
	}

	void primeOutput()
	{
		m_toMachine.reset();
		m_fromMachine.reset();
		std::vector<float> z(kPrimeFrames + StreamResampler::Delay, 0.0f);
		m_fromMachine.push(z.data(), z.data(), z.size());
	}

	// boot a unit away from the audio thread: the firmware's start-up (about 3 s of the unit's time) runs here
	void boot(std::vector<uint8_t> _flash)
	{
		if (m_bootThread.joinable()) m_bootThread.join();
		freeRetired();
		m_starting = true;
		setStatus("Starting...");
		const uint32_t gen = ++m_bootGen;
		m_bootThread = std::thread([this, gen, flash = std::move(_flash)]
		{
			auto m = std::make_unique<PodMachine>();
			m->onTone = [this](const uint8_t* _tone) { tookTone(_tone); };
			if (!m->load(flash))
			{
				setStatus(juce::String("Error: ") + m->error());
				m_starting = false;
				return;
			}
			float l, r;
			for (int i = 0; i < static_cast<int>(3.2 * PodMachine::kRate); ++i)
				m->frame(0.0f, 0.0f, l, r);
			if (!m->fault().empty())
				setStatus(juce::String("Stopped: ") + m->fault());
			else
				setStatus("Firmware 3.01");
			m_readyGen = gen;
			delete m_ready.exchange(m.release());
			m_starting = false;
		});
	}

	juce::AudioProcessorValueTreeState m_state;
	std::array<std::atomic<float>*, g_numKnobs> m_knobs{};
	StandIn m_standIn;

	// the unit: booted on m_bootThread, handed to the audio thread through m_ready
	std::thread m_bootThread;
	std::atomic<PodMachine*> m_ready{nullptr}, m_retired{nullptr};
	PodMachine* m_machine = nullptr;			// audio thread
	std::atomic<bool> m_running{false}, m_starting{false}, m_faultReported{false}, m_faultPending{false};
	juce::CriticalSection m_statusLock;
	juce::String m_status;

	double m_sampleRate = 48000.0;
	StreamResampler m_toMachine, m_fromMachine;
	std::vector<float> m_inL, m_inR, m_outL, m_outR, m_tmpR;
	std::array<int, g_numKnobs> m_sentKnobs{};				// parameter values last acted on (audio thread)
	std::array<int, g_numKnobs> m_unitKnobs{};				// the unit's own values as last read (audio thread)
	std::array<std::atomic<int>, g_numKnobs> m_fromUnit{};	// ... published for the message thread, -1 = none yet
	std::array<int, g_numKnobs> m_unitApplied{-1, -1, -1, -1, -1, -1, -1, -1};	// message thread
	std::array<bool, g_numKnobs> m_knobHeld{};
	std::array<std::atomic<float>*, g_numControls> m_controls{};
	std::array<int, g_numControls> m_ctlSent{};				// as m_sentKnobs, for g_controls
	std::array<int, g_numControls> m_ctlUnit{};				// as m_unitKnobs (switches only)
	std::array<std::atomic<int>, g_numControls> m_ctlFromUnit{};	// as m_fromUnit
	std::array<int, g_numControls> m_ctlApplied{};			// as m_unitApplied
	std::atomic<bool> m_follow{true};

	// tones: one to load (m_toneLock), the unit's answer to a request
	juce::SpinLock m_toneLock;
	tone::Bytes m_toneIn{};
	bool m_toneInPending = false;
	std::atomic<bool> m_toneWanted{false}, m_toneAsked{false}, m_toneAnswered{false};
	tone::Bytes m_toneOut{};
	static constexpr const char* kFollowProp = "knobsFollowPresets";

	// the panel: buttons wanted down (message thread), as held (audio thread), encoder turns not yet applied
	static constexpr uint64_t kMinHoldFrames = static_cast<uint64_t>(0.08 * PodMachine::kRate);
	std::atomic<uint32_t> m_buttonsDown{0};
	uint32_t m_buttonsHeld = 0;
	std::array<uint64_t, PodMachine::NumButtons> m_pressedAt{};
	std::array<std::atomic<int>, 4> m_encDelta{};
	std::atomic<uint32_t> m_leds{0};

	std::array<uint8_t, PodMachine::kLcdBytes> m_lcdShared{};
	std::atomic<uint32_t> m_lcdSeq{0};
	uint32_t m_lcdSerialSeen = 0;				// audio thread

	// the unit's flash, stored back to firmware::storedImage() once the firmware has stopped writing for kFlashQuietFrames
	static constexpr uint64_t kFlashQuietFrames = static_cast<uint64_t>(1.0 * PodMachine::kRate);
	uint32_t m_bootGen = 0;						// message thread: boots started
	std::atomic<uint32_t> m_readyGen{0};		// the boot m_ready's unit came from
	uint32_t m_machineGen = 0;					// audio thread: ... and m_machine's
	uint32_t m_flashSerialSeen = 0;				// audio thread
	uint64_t m_flashChangedAt = 0;				// audio thread, in the unit's frames
	bool m_flashPending = false;				// audio thread: changes not handed over yet
	juce::SpinLock m_flashLock;
	std::vector<uint8_t> m_flashCopy;			// under m_flashLock: the last copy handed over ...
	uint32_t m_flashCopyGen = 0;				// ... and the boot of the unit it came from
	std::atomic<bool> m_flashToStore{false};
	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PodProcessor)
};

// ---------------------------------------------------------------------------------------------- update check
// Tells the face when a newer release is out; it downloads and installs nothing. At most once a day, and only while a
// window is open, it asks GitHub's API for the latest release: one GET, with this version in the User-Agent. What it
// learnt is kept in Redbean/update.json next to flash.bin, with the version the user chose to skip; "check": false
// there turns it off. On Linux JUCE loads libcurl only when the request is made: without libcurl there is no check.
class UpdateCheck : private juce::Thread
{
public:
	struct Release { juce::String version, url; };

	UpdateCheck() : Thread("Redbean update check") {}

	~UpdateCheck() override
	{
		signalThreadShouldExit();
		{
			const juce::SpinLock::ScopedLockType l(m_lock);
			if (m_stream != nullptr) m_stream->cancel();
		}
		stopThread(10000);
	}

	// each window calls it when it opens; the first one in this process starts the check
	void start() { if (!m_started.exchange(true)) startThread(juce::Thread::Priority::low); }

	// the newer release once known, else empty; serial() changes whenever it does
	uint32_t serial() const { return m_serial.load(); }
	Release newer() const { const juce::SpinLock::ScopedLockType l(m_lock); return m_newer; }

	// the user doesn't want to hear about this version again
	void skip()
	{
		const auto r = newer();
		if (r.version.isEmpty()) return;
		auto state = load();
		state.getDynamicObject()->setProperty("skipped", r.version);
		store(state);
		publish({});
	}

	// x.y.z against x.y.z, as numbers; a missing part counts as 0
	static int compare(const juce::String& _a, const juce::String& _b)
	{
		juce::StringArray a, b;
		a.addTokens(_a, ".", "");
		b.addTokens(_b, ".", "");
		for (int i = 0; i < 3; ++i)
			if (const int d = a[i].getIntValue() - b[i].getIntValue()) return d;
		return 0;
	}

private:
	static constexpr const char* kApi = "https://api.github.com/repos/patrickiel/redbean/releases/latest";
	static constexpr const char* kReleases = "https://github.com/patrickiel/redbean/releases/";	// the only pages it opens
	static constexpr juce::int64 kInterval = 24 * 60 * 60 * 1000;

	static juce::File file() { return firmware::storedImage().getSiblingFile("update.json"); }

	static juce::var load()
	{
		auto v = juce::JSON::parse(file());
		return v.isObject() ? v : juce::var(new juce::DynamicObject());
	}

	static void store(const juce::var& _state)
	{
		file().getParentDirectory().createDirectory();
		file().replaceWithText(juce::JSON::toString(_state));
	}

	void publish(Release _r)
	{
		{
			const juce::SpinLock::ScopedLockType l(m_lock);
			m_newer = std::move(_r);
		}
		++m_serial;
	}

	void run() override
	{
		auto state = load();
		auto* o = state.getDynamicObject();
		if (!static_cast<bool>(state.getProperty("check", true))) return;

		const auto now = juce::Time::currentTimeMillis();
		const auto checked = static_cast<juce::int64>(state.getProperty("checked", 0));
		if (now - checked >= kInterval || now < checked)
		{
			juce::WebInputStream s(juce::URL(kApi), false);
			s.withExtraHeaders("Accept: application/vnd.github+json\r\nUser-Agent: Redbean/" JucePlugin_VersionString)
				.withConnectionTimeout(8000);
			{
				const juce::SpinLock::ScopedLockType l(m_lock);
				m_stream = &s;
			}
			const bool connected = !threadShouldExit() && s.connect(nullptr);
			const auto text = connected ? s.readEntireStreamAsString() : juce::String();
			{
				const juce::SpinLock::ScopedLockType l(m_lock);
				m_stream = nullptr;
			}
			if (threadShouldExit() || !connected) return;	// offline: the next window to open in a new process tries again

			// any answer counts as a check, so that an error (GitHub's rate limit) isn't asked again for a day
			o->setProperty("checked", now);
			const auto json = juce::JSON::parse(text);
			const auto version = json["tag_name"].toString().trimCharactersAtStart("vV");
			const auto url = json["html_url"].toString();
			if (s.getStatusCode() == 200 && version.isNotEmpty() && url.startsWith(kReleases))
			{
				o->setProperty("latest", version);
				o->setProperty("url", url);
			}
			store(state);
		}

		const Release latest{state["latest"].toString(), state["url"].toString()};
		if (compare(latest.version, JucePlugin_VersionString) > 0 && latest.version != state["skipped"].toString()
			&& latest.url.startsWith(kReleases))
			publish(latest);
	}

	mutable juce::SpinLock m_lock;
	Release m_newer;					// under m_lock
	juce::WebInputStream* m_stream = nullptr;	// under m_lock: the request under way, to cancel it
	std::atomic<uint32_t> m_serial{0};
	std::atomic<bool> m_started{false};
};

// ---------------------------------------------------------------------------------------------- editor
class PodEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
	explicit PodEditor(PodProcessor& _p) : AudioProcessorEditor(_p), m_proc(_p)
	{
		m_sent.fill(-1);
		m_browser = std::make_unique<Browser>(baseOptions()
			.withKeepPageLoadedWhenBrowserIsHidden()
			.withResourceProvider([](const juce::String& _path) -> std::optional<juce::WebBrowserComponent::Resource>
			{
				if (_path == "/" || _path == "/index.html")
				{
					const auto* p = reinterpret_cast<const std::byte*>(BinaryData::index_html);
					return juce::WebBrowserComponent::Resource{{p, p + BinaryData::index_htmlSize}, "text/html; charset=utf-8"};
				}
				return std::nullopt;
			})
			.withEventListener("redbean", [this](const juce::var& _m) { onUiEvent(_m); }),
			[this] { m_loaded = true; call("setOption", {juce::var("follow"), juce::var(m_proc.knobsFollow())}); m_sent.fill(-1); m_lcdSerial = 0; m_ledsShown = 0xffffffff; m_mode = Mode::unknown; m_statusShown.clear(); m_updateSerial = ~0u; });
		addAndMakeVisible(*m_browser);
		setResizable(true, true);
		setResizeLimits(g_pageW * 2 / 3, g_pageH * 2 / 3, g_pageW * 3, g_pageH * 3);
		setSize(g_pageW * 3 / 2, g_pageH * 3 / 2);
		m_browser->goToURL(juce::WebBrowserComponent::getResourceProviderRoot());
		m_updates->start();
		startTimerHz(30);
	}

	~PodEditor() override
	{
		stopTimer();
		for (int i = 0; i < g_numKnobs; ++i)
			if (m_dragging[static_cast<size_t>(i)]) param(i)->endChangeGesture();
	}

	void resized() override { m_browser->setBounds(getLocalBounds()); }

private:
	enum class Mode { unknown, demo, starting, firmware };
	enum class ToneWanted { none, save, mergeL6t };

	struct Browser : juce::WebBrowserComponent
	{
		Browser(const Options& _o, std::function<void()> _f) : WebBrowserComponent(_o), onLoaded(std::move(_f)) {}
		void pageFinishedLoading(const juce::String&) override { if (onLoaded) onLoaded(); }
		std::function<void()> onLoaded;
	};

	juce::RangedAudioParameter* param(int _i) const { return m_proc.state().getParameter(g_knobIds[_i]); }
	static int indexOf(const juce::String& _id)
	{
		for (int i = 0; i < g_numKnobs; ++i) if (_id == g_knobIds[i]) return i;
		return -1;
	}

	void call(const juce::String& _fn, const juce::Array<juce::var>& _args)
	{
		if (!m_loaded) return;
		auto* o = new juce::DynamicObject();
		o->setProperty("fn", _fn);
		o->setProperty("args", _args);
		m_browser->emitEventIfBrowserIsVisible("redbean", juce::var(o));
	}

	void install(const juce::MemoryBlock& _data)
	{
		juce::String msg;
		m_proc.installFirmware(_data, msg);
		call("note", {msg});
	}

	// a tone file from the user: .syx (the unit's SysEx) goes in as it is; a .l6t (Line 6 Edit) sets what it holds over
	// the unit's current tone, so that waits for the unit to send it
	void loadTone(const juce::MemoryBlock& _data)
	{
		const auto* d = static_cast<const uint8_t*>(_data.getData());
		if (_data.getSize() >= 12 && std::memcmp(d, "FORM", 4) == 0)
		{
			if (!askTone(ToneWanted::mergeL6t)) return;
			m_l6t = _data;
			return;
		}
		tone::Bytes t{};
		if (!tone::fromSyx(d, _data.getSize(), t))
			call("note", {"No PODxt tone in that file: a .l6t, or a .syx with an edit buffer or patch dump"});
		else if (!m_proc.loadTone(t))
			call("note", {"No firmware running: load the firmware first"});
		else
			call("note", {"Loaded tone: " + juce::String(tone::name(t))});
	}

	// asks the unit for its tone; toneAnswered acts on the answer
	bool askTone(ToneWanted _for)
	{
		if (!m_proc.requestTone()) { call("note", {"No firmware running: load the firmware first"}); return false; }
		m_toneWanted = _for;
		m_toneAskedAt = juce::Time::getMillisecondCounter();
		return true;
	}

	void toneAnswered()
	{
		if (m_toneWanted == ToneWanted::none) return;
		tone::Bytes t{};
		if (!m_proc.takeTone(t))
		{
			if (juce::Time::getMillisecondCounter() - m_toneAskedAt > 3000)
			{
				m_toneWanted = ToneWanted::none;
				call("note", {"The unit did not send its tone"});
			}
			return;
		}
		const auto wanted = std::exchange(m_toneWanted, ToneWanted::none);
		if (wanted == ToneWanted::mergeL6t)
		{
			std::string err;
			std::vector<std::string> warnings;
			if (!l6t::toTone(static_cast<const uint8_t*>(m_l6t.getData()), m_l6t.getSize(), t, err, warnings))
				call("note", {"Could not read the tone: " + juce::String(err)});
			else if (!m_proc.loadTone(t))
				call("note", {"No firmware running: load the firmware first"});
			else
				call("note", {"Loaded tone: " + juce::String(tone::name(t)) + (warnings.empty() ? "" : " (" + juce::String(warnings.front()) + ")"), 4000});
			m_l6t.reset();
			return;
		}
		saveTone(t);
	}

	// a save dialog for the unit's tone, named after it: .l6t (Line 6 Edit) unless the user picks .syx
	void saveTone(const tone::Bytes& _tone)
	{
		auto name = juce::File::createLegalFileName(juce::String(tone::name(_tone)));
		if (name.isEmpty()) name = "tone";
		m_chooser = std::make_unique<juce::FileChooser>("Save the tone: .l6t (Line 6 Edit) or .syx (SysEx)", m_toneDir.getChildFile(name + ".l6t"), "*.l6t;*.syx");
		m_chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
								   | juce::FileBrowserComponent::warnAboutOverwriting,
							   [this, _tone](const juce::FileChooser& _c)
			{
				auto f = _c.getResult();
				if (f == juce::File()) return;
				if (!f.hasFileExtension("syx") && !f.hasFileExtension("l6t")) f = f.withFileExtension("l6t");
				m_toneDir = f.getParentDirectory();
				std::string err;
				const auto data = f.hasFileExtension("syx") ? tone::toSyx(_tone) : l6t::fromTone(_tone, err);
				if (data.empty())
					call("note", {"Could not save as .l6t: " + juce::String(err) + ". Save as .syx instead", 4000});
				else
					call("note", {f.replaceWithData(data.data(), data.size()) ? "Saved tone: " + juce::String(tone::name(_tone))
																			   : "Could not write " + f.getFullPathName()});
			});
	}

	void onUiEvent(const juce::var& _m)
	{
		const auto type = _m["type"].toString();
		const auto id = _m["id"].toString();
		const int i = indexOf(id);
		if (type == "option" && id == "follow") { m_proc.setKnobsFollow(static_cast<bool>(_m["on"])); return; }
		if (type == "openUpdate")
		{
			if (const auto r = m_updates->newer(); r.url.isNotEmpty()) juce::URL(r.url).launchInDefaultBrowser();
			return;
		}
		if (type == "skipUpdate") { m_updates->skip(); return; }
		if (type == "knob" && i >= 0)
		{
			auto* p = param(i);
			const int v = juce::jlimit(0, 127, static_cast<int>(_m["value"]));
			m_sent[static_cast<size_t>(i)] = v;
			if (!m_dragging[static_cast<size_t>(i)]) p->beginChangeGesture();
			p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(v)));
			if (!m_dragging[static_cast<size_t>(i)]) p->endChangeGesture();
		}
		else if (type == "gesture" && i >= 0)
		{
			const bool begin = static_cast<bool>(_m["begin"]);
			if (begin != m_dragging[static_cast<size_t>(i)])
			{
				m_dragging[static_cast<size_t>(i)] = begin;
				m_proc.setKnobHeld(i, begin);
				begin ? param(i)->beginChangeGesture() : param(i)->endChangeGesture();
			}
		}
		else if (type == "encoder")
			m_proc.panelEncoder(id, static_cast<int>(_m["delta"]));
		else if (type == "button")
			m_proc.panelButton(id, static_cast<bool>(_m["down"]));
		else if (type == "addFirmware")
		{
			m_chooser = std::make_unique<juce::FileChooser>("PODxt update file (PODxt_3_01.xtf)", juce::File(), "*.xtf;*.bin");
			m_chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this](const juce::FileChooser& _c)
			{
				const auto f = _c.getResult();
				juce::MemoryBlock mb;
				if (f.existsAsFile() && f.loadFileAsData(mb)) install(mb);
			});
		}
		else if (type == "loadTone")
		{
			m_chooser = std::make_unique<juce::FileChooser>("PODxt tone: .l6t (Line 6 Edit) or .syx (SysEx)", m_toneDir, "*.l6t;*.syx");
			m_chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this](const juce::FileChooser& _c)
			{
				const auto f = _c.getResult();
				juce::MemoryBlock mb;
				if (!f.existsAsFile() || !f.loadFileAsData(mb)) return;
				m_toneDir = f.getParentDirectory();
				loadTone(mb);
			});
		}
		else if (type == "toneData")
		{
			juce::MemoryOutputStream out;
			if (juce::Base64::convertFromBase64(out, _m["data"].toString()))
				loadTone(out.getMemoryBlock());
			else
				call("note", {"Could not read the dropped file"});
		}
		else if (type == "saveTone")
			askTone(ToneWanted::save);
		else if (type == "firmwareData")
		{
			juce::MemoryOutputStream out;
			if (juce::Base64::convertFromBase64(out, _m["data"].toString()))
				install(out.getMemoryBlock());
			else
				call("note", {"Could not read the dropped file"});
		}
	}

	void timerCallback() override
	{
		m_proc.followUnit();
		toneAnswered();

		m_proc.freeRetired();
		if (!m_loaded) return;

		// what the face shows: the firmware's LCD, or the demo while there is none
		const Mode mode = m_proc.firmwareRunning() ? Mode::firmware : m_proc.firmwareStarting() ? Mode::starting : Mode::demo;
		if (mode != m_mode)
		{
			m_mode = mode;
			if (mode == Mode::demo) call("askFirmware", {});
			else call("stopDemo", {});
			if (mode == Mode::starting) call("lcdMessage", {"STARTING..."});
			m_lcdSerial = 0;
		}
		const auto status = m_proc.status();
		if (status != m_statusShown) { m_statusShown = status; call("setStatus", {status}); }
		if (m_proc.takeFault()) call("note", {"The emulated DSP stopped: " + m_proc.faultText()});
		if (const auto serial = m_updates->serial(); serial != m_updateSerial)
		{
			m_updateSerial = serial;
			call("setUpdate", {m_updates->newer().version});
		}

		if (mode == Mode::firmware)
		{
			const uint32_t leds = m_proc.leds();
			if (leds != m_ledsShown)
			{
				static const char* const names[PodMachine::NumButtons] = {"edit", "soft1", "soft2", "soft3", "soft4", "tap", "save", "comp", "stomp", "mod", "delay", "cab", "tune"};
				auto* o = new juce::DynamicObject();
				for (int b = 0; b < PodMachine::NumButtons; ++b)
					o->setProperty(names[b], (leds >> b) & 1 ? "on" : "off");
				call("setLeds", {juce::var(o)});
				m_ledsShown = leds;
			}
		}
		if (mode == Mode::firmware && m_proc.lcd(m_lcd, m_lcdSerial))
			call("setLcd", {juce::Base64::toBase64(m_lcd.data(), m_lcd.size())});

		// automation, project loads and the unit move the knobs on the page
		for (int k = 0; k < g_numKnobs; ++k)
		{
			const int v = juce::roundToInt(param(k)->convertFrom0to1(param(k)->getValue()));
			if (v != m_sent[static_cast<size_t>(k)])
			{
				m_sent[static_cast<size_t>(k)] = v;
				// two vars, spelt out: {const char*, int} would pick Array's (pointer, count) constructor
				call("setKnob", {juce::var(juce::String(g_knobIds[k])), juce::var(v)});
			}
		}
	}

	PodProcessor& m_proc;
	std::unique_ptr<Browser> m_browser;
	std::unique_ptr<juce::FileChooser> m_chooser;
	juce::File m_toneDir = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
	ToneWanted m_toneWanted = ToneWanted::none;	// what the unit's tone was asked for
	juce::uint32 m_toneAskedAt = 0;
	juce::MemoryBlock m_l6t;					// a .l6t waiting for the unit's tone
	bool m_loaded = false;
	Mode m_mode = Mode::unknown;
	juce::String m_statusShown;
	std::array<uint8_t, PodMachine::kLcdBytes> m_lcd{};
	uint32_t m_lcdSerial = 0;
	uint32_t m_ledsShown = 0xffffffff;
	std::array<int, g_numKnobs> m_sent{};
	std::array<bool, g_numKnobs> m_dragging{};
	juce::SharedResourcePointer<UpdateCheck> m_updates;	// one for all windows of this process
	uint32_t m_updateSerial = ~0u;				// the update state the face shows
	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PodEditor)
};

juce::AudioProcessorEditor* PodProcessor::createEditor()
{
	if (webViewAvailable())
		return new PodEditor(*this);
	return new juce::GenericAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
	return new PodProcessor();
}
