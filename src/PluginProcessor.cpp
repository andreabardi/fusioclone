#include "PluginProcessor.h"
#include <charconv>
#include "dsp/DspStage.h"

namespace fusioclone
{
PluginProcessor::PluginProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                      .withOutput("Output", juce::AudioChannelSet::stereo(), true)
                                      .withInput("Insert Return", juce::AudioChannelSet::stereo(), false)
                                      .withOutput("Insert Send", juce::AudioChannelSet::stereo(), false)),
      parameters(*this, nullptr, "Fusioclone", createParameterLayout())
{
    // MIDI slot 27 remains Insert In. Drive Makeup is host-only.
    jassert(getParameters().size() == insertTarget + 1);
    startTimerHz(60);
}

bool PluginProcessor::isBusesLayoutSupported(const BusesLayout& layout) const
{
    const auto validAux = [](const auto& buses) {
        return buses.size()==2 && (buses[1].isDisabled() || buses[1]==juce::AudioChannelSet::stereo());
    };
    return validAux(layout.inputBuses) && validAux(layout.outputBuses)
        && layout.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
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
    const bool aux = buffer.getNumChannels() >= 4;
    engine.process(juce::dsp::AudioBlock<float>(buffer),
                   aux && getTotalNumInputChannels()==4, aux && getTotalNumOutputChannels()==4);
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

static juce::ValueTree upgrade(juce::ValueTree tree)
{
    if (tree.isValid() && !tree.hasProperty("model"))
    {
        for (auto child : tree)
        {
            if (!child.hasProperty("value")) continue;
            const auto id = child["id"].toString();
            const auto text = child["value"].toString().toStdString();
            float v{};
            auto end = text.data()+text.size();
            auto parsed = std::from_chars(text.data(), end, v);
            if (parsed.ec != std::errc{} || parsed.ptr != end || !std::isfinite(v)) return {};
            if (id == "stereo_width")
            {
                if (v < 0 || v > 2) return {};
                child.setProperty("value", juce::jlimit(-6.f,6.f,juce::Decibels::gainToDecibels(v)),nullptr);
            }
            if (id == "hf_comp_threshold_db")
            {
                if (v < -24 || v > 12) return {};
                child.setProperty("value",v*(v<0 ? 10.f/24 : 10.f/12),nullptr);
            }
        }
        tree.setProperty("model",2,nullptr);
    }
    if (tree.hasType("Fusioclone") && int(tree["model"]) == 2)
    {
        if (!tree.getChildWithProperty("id", "drive_makeup_db").isValid())
        {
            juce::ValueTree makeup("PARAM");
            makeup.setProperty("id", "drive_makeup_db", nullptr);
            makeup.setProperty("value", 0.f, nullptr);
            tree.appendChild(makeup, nullptr);
        }
        tree.setProperty("model", 3, nullptr);
    }
    return tree;
}

juce::ValueTree PluginProcessor::snapshot()
{
    auto tree = parameters.copyState();
    tree.setProperty("model",3,nullptr);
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
    auto tree = upgrade(juce::ValueTree::fromXml(file.loadFileAsString()));
    if (!tree.hasType("Fusioclone") || tree.getNumChildren() != getParameters().size()) return false;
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
            auto tree = upgrade(juce::ValueTree::fromXml(*xml));
            if (tree.isValid()) restore(tree);
        }
}
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new fusioclone::PluginProcessor();
}
