#include <juce_audio_processors/juce_audio_processors.h>
#include <iostream>

int main(int argc, char** argv)
{
    using namespace juce;
    ScopedJuceInitialiser_GUI gui;
    if (argc != 2) return 1;
    AudioPluginFormatManager formats;
    auto* vst = new VST3PluginFormat;
    formats.addFormat(vst);
    OwnedArray<PluginDescription> types;
    vst->findAllTypesForFile(types, String(argv[1]));
    if (types.isEmpty()) return 2;
    String error;
    auto p = formats.createPluginInstance(*types[0],48000,128,error);
    if (!p) { std::cerr << error; return 3; }
    if (p->getBusCount(true)!=2 || p->getBusCount(false)!=2 || !p->enableAllBuses()) return 4;
    for (bool input : {true,false})
    for (int i : {0,1})
    {
        auto* bus=p->getBus(input,i);
        std::cout << bus->getName() << ": " << bus->getNumberOfChannels() << '\n';
        if (bus->getNumberOfChannels()!=2) return 5;
    }
    // INSERT is session state, not a host parameter. Keep serialized lengths intact.
    MemoryBlock state;
    p->getStateInformation(state);
    auto xml=AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    auto* part=xml ? xml->getChildByName("IComponent") : nullptr;
    MemoryBlock data;
    if (!part || !data.fromBase64Encoding(part->getAllSubText())) return 6;
    const std::string flag="insertIn=\"0\"";
    auto* bytes=static_cast<char*>(data.getData());
    const auto offset=std::string(bytes,data.getSize()).find(flag);
    if (offset==std::string::npos) return 6;
    bytes[offset+flag.size()-2]='1';
    part->deleteAllChildElements();
    part->addTextElement(data.toBase64Encoding());
    AudioProcessor::copyXmlToBinary(*xml,state);
    p->setStateInformation(state.getData(),int(state.getSize()));
    p->prepareToPlay(48000,128);
    const int latency=p->getLatencySamples();
    std::cout << "Reported latency " << latency << '\n';
    AudioBuffer<float> block(4,128);
    MidiBuffer midi;
    block.clear();
    for (int n=0;n<40;++n)
    {
        block.clear(0,0,128);
        block.clear(1,0,128);
        for (int c : {0,1})
        {
            if (n==24+c*4) block.setSample(c,0,.25f);
            block.applyGain(c+2,0,128,.5f);
        }
        p->processBlock(block,midi);
        for (int c : {0,1})
        for (int i=0;i<128;++i)
        {
            const auto time=(n-24-c*4)*128+i;
            const float send=block.getSample(c+2,i), out=block.getSample(c,i);
            if (send || out) std::cout << c << " t=" << time << " send=" << send << " out=" << out << '\n';
            if (send!=(time==latency/2 ? .25f : 0.f) || out!=(time==128+latency ? .125f : 0.f)) return 7;
        }
    }
    p->releaseResources();
    return latency==92 ? 0 : 8;
}
