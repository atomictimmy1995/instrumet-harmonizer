// Runs audio through the real plugin processor offline and writes a stereo WAV.
//
//   ih_render <input.wav | --demo> <output.wav> [options]
//
// Options:
//   --button N          harmony button to use, 1-8 (default: the plugin's default)
//   --sequence A,B,C    step through these buttons...
//   --every SECONDS     ...switching every SECONDS (default 1.0)
//   --humanize X        0-1
//   --dry X             level of your sound, 0-1
//   --harmony X         level of the harmonies, 0-1
//   --aligned           delay your sound to line up with the harmonies (Live off)
//
// Input files can be WAV, AIFF or FLAC, mono or stereo (stereo is used as is).

#include "../Tools/DemoPhrase.h"
#include "PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <iostream>

namespace
{
void setParam (InstrumentHarmonizerProcessor& proc, const juce::String& id, float value)
{
    auto* param = proc.getState().getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (value));
}

int usage()
{
    std::cerr << "usage: ih_render <input.wav | --demo> <output.wav> [--button N] [--sequence A,B,C --every SECONDS]\n"
                 "                 [--humanize X] [--dry X] [--harmony X] [--aligned]\n";
    return 1;
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit; // message thread for the processor's async updates

    juce::StringArray args;
    for (int i = 1; i < argc; ++i)
        args.add (argv[i]);
    if (args.size() < 2)
        return usage();

    // Read the input.
    juce::AudioBuffer<float> input;
    double sampleRate = demo::phraseSampleRate;

    if (args[0] == "--demo")
    {
        const auto phrase = demo::synthPhrase();
        input.setSize (1, static_cast<int> (phrase.size()));
        input.copyFrom (0, 0, phrase.data(), static_cast<int> (phrase.size()));
    }
    else
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (juce::File::getCurrentWorkingDirectory().getChildFile (args[0])));
        if (reader == nullptr)
        {
            std::cerr << "cannot read " << args[0] << "\n";
            return 1;
        }
        sampleRate = reader->sampleRate;
        const auto channels = static_cast<int> (juce::jmin (2u, reader->numChannels));
        input.setSize (channels, static_cast<int> (reader->lengthInSamples));
        reader->read (&input, 0, input.getNumSamples(), 0, true, channels > 1);
    }

    InstrumentHarmonizerProcessor proc;
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (input.getNumChannels() == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
    layout.outputBuses.add (juce::AudioChannelSet::stereo());
    proc.setBusesLayout (layout);

    // Options.
    juce::Array<int> sequence;
    double every = 1.0;
    for (int i = 2; i < args.size(); ++i)
    {
        const auto& a = args[i];
        const auto next = i + 1 < args.size() ? args[i + 1] : juce::String();
        if (a == "--button")          { proc.setActivePreset (next.getIntValue() - 1); ++i; }
        else if (a == "--sequence")   { for (auto& s : juce::StringArray::fromTokens (next, ",", "")) sequence.add (s.getIntValue() - 1); ++i; }
        else if (a == "--every")      { every = next.getDoubleValue(); ++i; }
        else if (a == "--humanize")   { setParam (proc, ParamIDs::humanize, next.getFloatValue()); ++i; }
        else if (a == "--dry")        { setParam (proc, ParamIDs::dry, next.getFloatValue()); ++i; }
        else if (a == "--harmony")    { setParam (proc, ParamIDs::harmony, next.getFloatValue()); ++i; }
        else if (a == "--aligned")    { setParam (proc, ParamIDs::live, 0.0f); }
        else return usage();
    }

    constexpr int blockSize = 256;
    proc.setRateAndBufferSizeDetails (sampleRate, blockSize);
    proc.prepareToPlay (sampleRate, blockSize);

    // Process, with a short tail so the harmonies can finish.
    const auto tail = static_cast<int> (0.2 * sampleRate);
    const auto total = input.getNumSamples() + tail;
    juce::AudioBuffer<float> output (2, total);
    juce::AudioBuffer<float> block (juce::jmax (2, input.getNumChannels()), blockSize);
    juce::MidiBuffer midi;
    const auto switchEvery = juce::jmax (1, static_cast<int> (every * sampleRate));

    for (int pos = 0; pos < total; pos += blockSize)
    {
        if (! sequence.isEmpty())
            proc.setActivePreset (sequence[(pos / switchEvery) % sequence.size()]);

        const auto n = juce::jmin (blockSize, total - pos);
        block.setSize (block.getNumChannels(), n, false, false, true);
        block.clear();
        for (int ch = 0; ch < input.getNumChannels(); ++ch)
            if (pos < input.getNumSamples())
                block.copyFrom (ch, 0, input, ch, pos, juce::jmin (n, input.getNumSamples() - pos));

        proc.processBlock (block, midi);
        for (int ch = 0; ch < 2; ++ch)
            output.copyFrom (ch, pos, block, ch, 0, n);
    }

    // Write a 24-bit WAV.
    const auto outFile = juce::File::getCurrentWorkingDirectory().getChildFile (args[1]);
    outFile.deleteFile();
    std::unique_ptr<juce::OutputStream> stream (outFile.createOutputStream());
    juce::WavAudioFormat wav;
    const auto options = juce::AudioFormatWriter::Options {}.withSampleRate (sampleRate).withNumChannels (2).withBitsPerSample (24);
    auto writer = stream != nullptr ? wav.createWriterFor (stream, options) : nullptr; // takes ownership of the stream
    if (writer == nullptr)
    {
        std::cerr << "cannot write " << args[1] << "\n";
        return 1;
    }
    writer->writeFromAudioSampleBuffer (output, 0, total);
    writer.reset(); // finish the file

    std::cout << "wrote " << outFile.getFullPathName() << " (peak " << output.getMagnitude (0, total) << ")\n";
    return 0;
}
