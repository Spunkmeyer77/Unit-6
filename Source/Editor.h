#pragma once
#include "Processor.h"
#include "Lcd.h"

// A picture kept at the exact size it has on screen, so it stays sharp at any window size.
class Art {
public:
    explicit Art(juce::Image i = {}) : full(std::move(i)) {}
    void draw(juce::Graphics&, juce::Rectangle<float> area, float angle = 0) const;
    juce::Image full;
private:
    mutable juce::Image fitted;
};

struct Artwork { Artwork(); Art panel, cap, skirt, sw[3], button[3][2], wheel[33], name, logo; };

class Unit6Editor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit Unit6Editor(Unit6Processor&);
    ~Unit6Editor() override;
    void paint(juce::Graphics&) override { }
    void resized() override;
    static constexpr int W = 1774, H = 887;
    Lcd& display() { return *lcd; }
    void openAbout(bool);
    juce::Component& panelView() { return panel; }
private:
    struct Panel; struct About;
    void timerCallback() override;
    Unit6Processor& proc; juce::SharedResourcePointer<Artwork> art;
    struct Back : juce::Component { Unit6Editor& ed; explicit Back(Unit6Editor& e) : ed(e) {} void paint(juce::Graphics&) override; void mouseUp(const juce::MouseEvent&) override; void mouseMove(const juce::MouseEvent&) override; } panel { *this };
    std::unique_ptr<Lcd> lcd; juce::OwnedArray<juce::Component> controls; std::vector<std::function<void()>> polls; std::unique_ptr<juce::Component> about;
    juce::ComponentBoundsConstrainer limits; juce::TooltipWindow tips { this, 900 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Unit6Editor)
};
