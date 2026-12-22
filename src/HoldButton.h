#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

struct HoldButton final : juce::TextButton
{
    int duration{};
    std::function<void()> longPress;
    bool fired{};
    void advance(int elapsed)
    {
        if (!fired && longPress && elapsed >= duration)
        {
            fired = true;
            longPress();
        }
    }
    void checkHold() { if (isDown()) advance(getMillisecondsSinceButtonDown()); }
    void mouseDown(const juce::MouseEvent& e) override { fired=false; TextButton::mouseDown(e); }
    void mouseUp(const juce::MouseEvent& e) override
    {
        checkHold();
        TextButton::mouseUp(e);
        fired=false;
    }
};
