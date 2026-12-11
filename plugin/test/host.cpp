// Loads the built VST3 the way a JUCE host does, waits for the firmware to start, plays plucked notes through it,
// turns the Drive knob, pulls the volume pedal down for a second, and reports level, the effect switches and speed. Usage: redbeanhost <Redbean.vst3> [out.wav]
#include <chrono>
#include <cstdio>
#include <random>
#include <thread>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

int main(int argc, char** argv)
{
	juce::ScopedJuceInitialiser_GUI gui;
	juce::VST3PluginFormat fmt;
	juce::OwnedArray<juce::PluginDescription> found;
	fmt.findAllTypesForFile(found, argv[1]);
	if (found.isEmpty()) { std::printf("scan: none\n"); return 1; }
	juce::String err;
	const double sr = 48000.0; const int bs = 256;
	auto inst = fmt.createInstanceFromDescription(*found[0], sr, bs, err);
	if (!inst) { std::printf("instantiate failed: %s\n", err.toRawUTF8()); return 1; }
	inst->prepareToPlay(sr, bs);
	std::printf("latency %d samples\n", inst->getLatencySamples());
	juce::AudioBuffer<float> buf(2, bs); juce::MidiBuffer midi;
	std::mt19937 rng(1); std::vector<float> ks; size_t kp = 0; int note = 0;
	const double notes[] = {82.4, 110, 146.8, 196, 246.9, 329.6};
	juce::AudioBuffer<float> rec(2, int(sr * 14));
	auto* drive = inst->getParameters()[0];
	auto byName = [&](const char* _n) -> juce::AudioProcessorParameter* {
		for (auto* p : inst->getParameters()) if (p->getName(64) == _n) return p;
		return nullptr; };
	auto* volPedal = byName("Volume Pedal");
	const char* const switches[] = {"Noise Gate On", "Stomp On", "Comp On", "Delay On", "Reverb On", "Wah On", "Mod On", "EQ On"};
	double procSecs = 0; long pos = 0;
	for (int sec = 0; sec < 14; ++sec)
	{
		if (sec == 2) std::this_thread::sleep_for(std::chrono::seconds(3));	// let the boot thread finish
		if (sec == 10) drive->setValue(1.0f);
		if (sec == 8 && volPedal) volPedal->setValue(0.0f);
		if (sec == 9 && volPedal) volPedal->setValue(1.0f);
		if (sec == 6) midi.addEvent(juce::MidiMessage::programChange(1, 5), 0);	// a preset with its own knob settings
		double e = 0;
		for (int b = 0; b < int(sr) / bs; ++b)
		{
			for (int i = 0; i < bs; ++i)
			{
				float x = 0;
				if (sec >= 3)
				{
					if ((pos % long(sr)) == 0) { ks.assign(size_t(sr / notes[note++ % 6]), 0); for (auto& v : ks) v = std::uniform_real_distribution<float>(-1, 1)(rng); kp = 0; }
					if (!ks.empty()) { size_t n = (kp + 1) % ks.size(); float y = 0.996f * 0.5f * (ks[kp] + ks[n]); x = ks[kp] * 0.3f; ks[kp] = y; kp = n; }
				}
				buf.setSample(0, i, x); buf.setSample(1, i, x); ++pos;
			}
			auto t0 = std::chrono::steady_clock::now();
			inst->processBlock(buf, midi);
			midi.clear();
			procSecs += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
			for (int i = 0; i < bs; ++i) e += buf.getSample(0, i) * buf.getSample(0, i);
			const int at = sec * int(sr) + b * bs;
			if (at + bs <= rec.getNumSamples()) for (int c = 0; c < 2; ++c) rec.copyFrom(c, at, buf, c, 0, bs);
		}
		juce::MessageManager::getInstance()->runDispatchLoopUntil(60);	// the plugin's timers (knobs follow the unit)
		std::printf("sec %2d out rms %.4f  knobs", sec, std::sqrt(e / sr));
		for (int k = 0; k < 8; ++k) std::printf(" %3d", juce::roundToInt(inst->getParameters()[k]->getValue() * 127));
		std::printf("  switches ");
		for (const char* n : switches) if (auto* p = byName(n)) std::printf("%d", p->getValue() >= 0.5f);
		std::printf("\n");
	}
	std::printf("processBlock: %.2f s for 14 s of audio (%.1fx realtime)\n", procSecs, 14 / procSecs);
	if (argc > 2)
	{
		juce::WavAudioFormat wav;
		auto os = juce::File(argv[2]).createOutputStream();
		os->setPosition(0); os->truncate();
		std::unique_ptr<juce::AudioFormatWriter> w(wav.createWriterFor(os.release(), sr, 2, 16, {}, 0));
		w->writeFromAudioSampleBuffer(rec, 0, rec.getNumSamples());
	}
	inst->releaseResources();
	inst.reset();
	std::printf("unloaded\n");
	return 0;
}
