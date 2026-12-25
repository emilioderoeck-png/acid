// Headless screenshots of the editor.
//   shot [--preset N] [--mode follow|chords|keys] [--details] [--browser]
//        [--scale 1|2] [--seconds S] [--silent] [--input voice.wav] out.png
#include <juce_audio_formats/juce_audio_formats.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cstdio>

namespace
{
struct FakePlayHead : juce::AudioPlayHead
{
    double ppq = 0.0, bpm = 120.0;

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setPpqPosition (ppq);
        info.setBpm (bpm);
        info.setTimeSignature (TimeSignature { 4, 4 });
        info.setIsPlaying (true);
        return info;
    }
};

juce::AudioBuffer<float> loadVoice (const juce::File& file, double& rate)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples <= 0)
        return {};
    juce::AudioBuffer<float> buffer (1, (int) reader->lengthInSamples);
    reader->read (&buffer, 0, buffer.getNumSamples(), 0, true, false);
    rate = reader->sampleRate;
    return buffer;
}

void setChoice (VisorProcessor& p, const char* id, int index)
{
    if (auto* param = p.apvts.getParameter (id))
        param->setValueNotifyingHost (param->convertTo0to1 ((float) index));
}
}

int main (int argc, char** argv)
{
    int preset = 0, scale = 1;
    double seconds = 3.0;
    bool details = false, browser = false, silent = false;
    juce::String mode, output;
    juce::String input (VISOR_VOICE_WAV);

    for (int i = 1; i < argc; ++i)
    {
        const juce::String a (argv[i]);
        const juce::String next (i + 1 < argc ? argv[i + 1] : "");
        if      (a == "--preset")  { preset = next.getIntValue(); ++i; }
        else if (a == "--mode")    { mode = next; ++i; }
        else if (a == "--scale")   { scale = juce::jlimit (1, 4, next.getIntValue()); ++i; }
        else if (a == "--seconds") { seconds = next.getDoubleValue(); ++i; }
        else if (a == "--input")   { input = next; ++i; }
        else if (a == "--details") details = true;
        else if (a == "--browser") browser = true;
        else if (a == "--silent")  silent = true;
        else output = a;
    }

    if (output.isEmpty())
    {
        std::puts ("usage: shot [--preset N] [--mode follow|chords|keys] [--details] [--browser] [--scale 1|2] [--seconds S] [--silent] out.png");
        return 2;
    }

    const juce::ScopedJuceInitialiser_GUI juceInit;
    const auto cwd = juce::File::getCurrentWorkingDirectory();

    double rate = 48000.0;
    juce::AudioBuffer<float> voice;
    if (! silent)
    {
        voice = loadVoice (cwd.getChildFile (input), rate);
        if (voice.getNumSamples() == 0)
        {
            std::printf ("cannot read voice file %s\n", input.toRawUTF8());
            return 1;
        }
    }

    constexpr int block = 512;
    FakePlayHead head;
    VisorProcessor processor;
    processor.setPlayHead (&head);
    processor.setRateAndBufferSizeDetails (rate, block);
    processor.prepareToPlay (rate, block);
    processor.loadPreset (preset);
    if (mode == "follow") setChoice (processor, "noteMode", 0);
    if (mode == "chords") setChoice (processor, "noteMode", 1);
    if (mode == "keys" && VisorProcessor::isKeys) setChoice (processor, "noteMode", 2);
    processor.uiScale = 1.0f;

    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    auto* visor = dynamic_cast<VisorEditor*> (editor.get());
    if (visor == nullptr)
    {
        std::puts ("editor is not a VisorEditor");
        return 1;
    }
    visor->showDetails (details);
    visor->openPresetBrowser (browser);

    const int channels = juce::jmax (processor.getTotalNumInputChannels(), processor.getTotalNumOutputChannels());
    juce::AudioBuffer<float> buffer (channels, block);
    juce::MidiBuffer midi;
    if (VisorProcessor::isKeys)
        for (int note : { 57, 60, 64, 69 })
            midi.addEvent (juce::MidiMessage::noteOn (1, note, 0.8f), 0);

    const juce::int64 total = (juce::int64) (juce::jmax (0.0, seconds) * rate);
    const int tickEvery = (int) (rate / 30.0);
    juce::int64 done = 0, nextTick = 0;
    int position = 0;

    while (done < total)
    {
        buffer.clear();
        for (int i = 0; i < block && ! silent; ++i)
        {
            const float x = voice.getSample (0, position);
            position = (position + 1) % voice.getNumSamples();
            for (int ch = 0; ch < processor.getTotalNumInputChannels(); ++ch)
                buffer.setSample (ch, i, x);
        }
        processor.processBlock (buffer, midi);
        midi.clear();
        head.ppq += block * head.bpm / (60.0 * rate);
        done += block;

        while (nextTick <= done)
        {
            visor->tick (1.0 / 30.0);
            nextTick += tickEvery;
        }
    }

    // let parameter attachments and other async updates reach the components
    juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
    visor->tick (1.0 / 30.0);

    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, (float) scale);
    const auto file = cwd.getChildFile (output);
    file.getParentDirectory().createDirectory();
    file.deleteFile();
    juce::FileOutputStream stream (file);
    juce::PNGImageFormat png;
    if (! stream.openedOk() || ! png.writeImageToStream (image, stream))
    {
        std::puts ("could not write the PNG");
        return 1;
    }
    std::printf ("wrote %s (%d x %d)\n", file.getFullPathName().toRawUTF8(), image.getWidth(), image.getHeight());
    editor.reset();
    return 0;
}
