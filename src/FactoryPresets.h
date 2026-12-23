#pragma once

namespace fusioclone
{
struct FactoryPreset
{
    const char* group;
    const char* name;
    // Zero Drive or crossover excludes that section. Frequencies use choice indices for EQ.
    float drive{}, density=.5f;
    int low=1;
    float bass{};
    int high=1;
    float treble{}, crossover{}, threshold{}, width{}, space{};
    bool iron{}, hpf50{};
    float makeup{};
};

inline constexpr FactoryPreset factoryPresets[] {
    {"", "Neutral"},
    {"Vintage Drive", "Drum Bus Glue", 9.5f,.25f},
    {"Vintage Drive", "Warm Thick Bass", 6,.5f},
    {"Vintage Drive", "Crunch Guitar", 9.5f,.75f},
    {"Violet EQ", "Balanced Mix", 0,.5f,1,3,0,2},
    {"Violet EQ", "Airy Vocal", 0,.5f,1,-3,1,4},
    {"Violet EQ", "Moody Synth", 0,.5f,3,4,0,-6},
    {"HF Compressor", "Smooth Cymbals", .0f,.5f,1,0,1,0,10,0},
    {"HF Compressor", "Crisp Acoustic", 0,.5f,1,0,1,0,12,3},
    {"HF Compressor", "Vocal De-esser", 0,.5f,1,0,1,0,8,-3},
    {"Stereo Image", "Spacious Pad", 0,.5f,1,0,1,0,0,0,6,9.6f},
    {"Stereo Image", "Focused Strings", 0,.5f,1,0,1,0,0,0,-3.6f},
    {"Stereo Image", "Vocal Side Balance", 0,.5f,1,0,1,0,0,0,0,-1.5f},
    {"Transformer", "Punchy Drums", 5,.5f,1,0,1,0,0,0,0,0,true},
    {"Transformer", "Rich Bass", 0,.5f,1,3,1,0,0,0,0,0,true},
    {"Transformer", "Lively Electric", 0,.5f,1,0,1,2,0,0,0,0,true},
    {"Full chain", "Warm and Smooth", 3,.8f,1,2,0,-1.5f,10,-4,1.5f,0,true},
    {"Full chain", "Bright and Clear", 9,.25f,3,-2,1,2,10,4,-1.5f},
    {"Full chain", "Vintage Lo-Fi", 9,.85f,1,0,1,-5,10,4,1,0,true,true},
    {"Full chain", "Warm and Punchy", 5,.5f,1,3,3,-3,8,-4,1,0,true},
    {"Full chain", "Bright and Airy", 2,.5f,3,1.5f,1,4.5f,16,4,1.5f},
    {"Full chain", "Vintage Crunch", 10,.6f,3,-3,3,6,16,-4,-1,0,true},
    {"Demo 180s", "Drums - Violet", 5.5f,.5f,1,4.3f,3,2.5f,0,0,0,0,false,false,3.6f},
    {"Demo 180s", "Drums - HF", 5.5f,.5f,1,4.3f,3,2.5f,4,-2.5f,1,4,false,false,3.6f},
    {"Demo 180s", "Drums - Iron", 5.5f,.5f,1,4.3f,3,2.5f,4,-2.5f,1,4,true,false,3.6f}
};
}
