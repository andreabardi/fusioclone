#include "PluginProcessor.h"
#include <charconv>
#include "dsp/DspStage.h"

namespace fusioclone
{
PluginProcessor::PluginProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                      .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "Fusioclone", createParameterLayout())
{
    jassert(getParameters().size() == insertTarget);
    startTimerHz(60);
}

bool PluginProcessor::isBusesLayoutSupported(const BusesLayout& layout) const
{
    return layout.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
        && layout.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void PluginProcessor::prepareToPlay(double rate, int size)
{
    engine.prepare({rate, static_cast<juce::uint32>(std::max(1, size)), 2});
    setLatencySamples(engine.getLatencySamples());
}

void PluginProcessor::reset()
{
    engine.reset();
}

void PluginProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) noexcept
{
    juce::ScopedNoDenormals guard;
    // Keep host notifications and APVTS listeners off the audio thread.
    for (auto event : midi)
    {
        if (event.numBytes != 3 || (event.data[0] & 0xf0) != 0xb0) continue;
        const int key = 1 + (event.data[0] & 15) * 128 + event.data[1];
        const int target = learning.exchange(-1);
        for (int i = 0; i <= insertTarget; ++i)
        {
            if (i == target) bindings[i] = key;
            else if (target >= 0 && bindings[i] == key) bindings[i] = 0;
            if (bindings[i] == key) pending[i] = (key << 8) | event.data[2];
        }
    }
    midi.clear();
    engine.offline = isNonRealtime();
    engine.process(juce::dsp::AudioBlock<float>(buffer));
}

void PluginProcessor::applyMidi()
{
    for (int i = 0; i <= insertTarget; ++i)
    {
        const int message = pending[i].exchange(0);
        if (!message || (message >> 8) != bindings[i]) continue;
        const int value = message & 127;
        if (i == insertTarget) engine.insertIn = value >= 64;
        else
        {
            auto* p = getParameters()[i];
            p->beginChangeGesture();
            p->setValueNotifyingHost(value / 127.f);
            p->endChangeGesture();
        }
    }
}

juce::ValueTree PluginProcessor::snapshot()
{
    auto tree = parameters.copyState();
    tree.setProperty("insertIn", engine.insertIn.load(), nullptr);
    return tree;
}

void PluginProcessor::restore(const juce::ValueTree& tree)
{
    learning = -1;
    for (auto& m : pending) m = 0;
    engine.insertIn = bool(tree.getProperty("insertIn", false));
    parameters.replaceState(tree);
}

bool PluginProcessor::savePreset(const juce::File& file)
{
    return file.replaceWithText(snapshot().toXmlString());
}

bool PluginProcessor::loadPreset(const juce::File& file)
{
    if (file.getSize() > 1024 * 1024) return false;
    auto tree = juce::ValueTree::fromXml(file.loadFileAsString());
    if (!tree.hasType("Fusioclone") || tree.getNumChildren() != insertTarget) return false;
    for (auto* p : getParameters())
    {
        auto* param = static_cast<juce::RangedAudioParameter*>(p);
        const auto child = tree.getChildWithProperty("id", param->paramID);
        double value{};
        if (!child.hasType("PARAM")) return false;
        const auto text = child["value"].toString().toStdString();
        const auto end = text.data() + text.size();
        auto result = std::from_chars(text.data(), end, value);
        auto range = param->getNormalisableRange();
        if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(value)
            || value < range.start || value > range.end) return false;
    }
    restore(tree);
    return true;
}

void PluginProcessor::getStateInformation(juce::MemoryBlock& destination)
{
    auto xml = snapshot().createXml();
    auto* map = xml->createNewChildElement("Midi");
    for (int i = 0; i <= insertTarget; ++i)
        map->setAttribute("p" + juce::String(i), bindings[i].load());
    copyXmlToBinary(*xml, destination);
}

void PluginProcessor::setStateInformation(const void* data, int size)
{
    if (auto xml = getXmlFromBinary(data, size))
        if (xml->hasTagName(parameters.state.getType().toString()))
        {
            auto* map = xml->getChildByName("Midi");
            for (int i = 0; i <= insertTarget; ++i)
                bindings[i] = map ? map->getIntAttribute("p" + juce::String(i)) : 0;
            if (map) xml->removeChildElement(map, true);
            restore(juce::ValueTree::fromXml(*xml));
        }
}
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new fusioclone::PluginProcessor();
}
