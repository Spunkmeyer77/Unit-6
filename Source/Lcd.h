#pragma once
#include "Processor.h"

// The display: sound name, value of the control being moved, browser, saving and renaming.
class Lcd : public juce::Component, private juce::Timer {
public:
    explicit Lcd(Unit6Processor&);
    ~Lcd() override;
    void showValue(const juce::String& name, const juce::String& value);
    void message(const juce::String& text);
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    static juce::Font font(float height);
    enum class Page { Main, Browse, SaveMenu, NameNew, NameChange, Remove };
    Page page = Page::Main;
    enum class Tab { Set1, Set2, Set3, User, Favourites } tab = Tab::Set1;
    void tabForCurrent();
    void go(Page);
    juce::TextEditor entry;
    std::function<void()> pick;   // confirms the name being typed
private:
    struct Zone { juce::Rectangle<float> r; juce::String text; std::function<void()> act; bool enabled = true; };
    void timerCallback() override;
    void build();
    void refreshRows();
    void text(juce::Graphics&, const juce::String&, juce::Rectangle<float>, float h, juce::Justification, float alpha = 1) const;
    void confirmName();
    juce::Rectangle<float> rowArea(int i) const { return { 14, 40.f+(float)i*27, (float)getWidth()-40, 27 }; }
    static constexpr int ROWS = 5;
    Unit6Processor& proc; std::vector<Zone> zones; std::vector<int> rows; int top = 0, hover = -1, target = -1; float dragFrom = 0; int dragTop = 0; bool dragged = false;
    juce::String valueName, valueText, note, last; juce::uint32 valueUntil = 0, noteUntil = 0;
};
