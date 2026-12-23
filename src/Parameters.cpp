#include "Parameters.h"

namespace fusioclone
{
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    // Keep host IDs and choice order in sync with Appendix A.
    auto continuous = [&](const char* id, const char* name, float low, float high, float initial,
                          float step = 0.0f, float skew = 1.0f)
    {
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{ id, 1 }, name, juce::NormalisableRange<float>{ low, high, step, skew }, initial));
    };
    auto toggle = [&](const char* id, const char* name)
    {
        layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{ id, 1 }, name, false));
    };
    auto choice = [&](const char* id, const char* name, juce::StringArray items, int initial)
    {
        layout.add(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID{ id, 1 }, name, items, initial));
    };

    continuous("input_trim_db", "Input Trim (dB)", -12, 12, 0, 0.1f);
    continuous("output_trim_db", "Output Trim (dB)", -12, 12, 0, 0.1f);
    choice("bypass_mode", "Bypass", { "Off", "Red (True)", "White (Post-Trim)" }, 0);
    choice("meter_source_mode", "Meter Source", { "Auto", "Input", "Output" }, 0);
    choice("hpf_freq_hz", "HPF", { "OFF", "30 Hz", "40 Hz", "50 Hz" }, 0);
    toggle("drive_enabled", "Vintage Drive In");
    continuous("drive_amount", "Drive", 1, 11, 1, 0.1f);
    continuous("drive_density", "Density", 0, 1, 0.5f);
    toggle("analog_noise_enabled", "Analog Noise");
    toggle("violet_eq_enabled", "Violet EQ In");
    choice("violet_lf_freq_hz", "Low Frequency", { "30 Hz", "50 Hz", "70 Hz", "90 Hz" }, 1);
    continuous("violet_lf_gain_db", "Low Gain (dB)", -9, 9, 0, 0.1f);
    choice("violet_hf_freq_khz", "High Frequency", { "8 kHz", "12 kHz", "16 kHz", "20 kHz" }, 1);
    continuous("violet_hf_gain_db", "High Gain (dB)", -9, 9, 0, 0.1f);
    toggle("hf_comp_enabled", "HF Compressor In");
    choice("hf_comp_mode", "Compressor Mode", { "HF Comp", "Stereo LMC" }, 0);
    continuous("hf_comp_threshold_db", "Threshold (dB)", -10, 10, 0, 0.1f);
    continuous("hf_comp_xover_khz", "X-Over (kHz)", 3, 20, 15, 0, 0.5f);
    continuous("lmc_wet_dry_pct", "LMC Wet/Dry (%)", 0, 100, 50, 0.5f);
    toggle("hf_comp_listen", "HF Compressor Listen");
    toggle("stereo_img_enabled", "Stereo Image In");
    continuous("stereo_width", "Width", -6, 6, 0, 0.1f);
    continuous("stereo_space_db", "Space (dB)", -12, 12, 0, 0.1f);
    toggle("transformer_enabled", "Transformer In");
    choice("insert_routing", "Insert Routing", { "Standard", "Pre-EQ", "M/S", "M/S Pre-EQ" }, 0);
    choice("oversampling_mode", "Oversampling", { "Eco (2x)", "HQ (4x)", "Ultra (8x)" }, 1);
    continuous("ui_panel_brightness", "Panel Brightness", 0.2f, 1, 0.85f);
    continuous("drive_makeup_db", "Drive Makeup (dB)", -6, 6, 0, 0.1f);
    return layout;
}
}
