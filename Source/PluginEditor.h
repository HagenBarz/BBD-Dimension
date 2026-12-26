/*
  ==============================================================================
    BBD Dimension Editor

    Features an authentic Roland SDD-320 Dimension D 5-button selector
    (OFF, 1, 2, 3, 4) supporting multi-button combinations, plus a custom
    scalable hardware LookAndFeel for the Vintage switch and Wet fader.
  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"

//==============================================================================
/** Custom hardware-style LookAndFeel that scales cleanly with window size. */
class DimensionLookAndFeel : public juce::LookAndFeel_V4
{
public:
    DimensionLookAndFeel()
    {
        setColour(juce::Slider::textBoxTextColourId, juce::Colours::white.withAlpha(0.9f));
        setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour::fromRGB(18, 18, 20));
        setColour(juce::Slider::textBoxOutlineColourId, juce::Colour::fromRGB(55, 55, 62));
    }

    void drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float /*minSliderPos*/, float /*maxSliderPos*/,
                          const juce::Slider::SliderStyle /*style*/, juce::Slider& /*slider*/) override
    {
        const float fx = static_cast<float>(x);
        const float fy = static_cast<float>(y);
        const float fw = static_cast<float>(width);
        const float fh = static_cast<float>(height);
        const float cy = fy + fh * 0.5f;

        // Fader cap dimensions scale with component height
        const float capWidth  = juce::jmax(18.0f, fh * 0.52f);
        const float capHeight = juce::jmax(20.0f, fh * 0.72f);

        // Track geometry
        const float trackHeight = juce::jmax(5.0f, fh * 0.14f);
        const float trackX = fx + capWidth * 0.5f;
        const float trackW = juce::jmax(10.0f, fw - capWidth);

        // 1. Scale tick marks above & below the fader slot
        g.setColour(juce::Colours::white.withAlpha(0.28f));
        const int numTicks = 11;
        for (int i = 0; i < numTicks; ++i)
        {
            const float norm = static_cast<float>(i) / static_cast<float>(numTicks - 1);
            const float tx = trackX + norm * trackW;
            const bool isMajor = (i == 0 || i == 5 || i == 10);
            const float tickLen = isMajor ? (fh * 0.34f) : (fh * 0.22f);
            const float tickThick = isMajor ? 1.6f : 1.0f;
            g.fillRect(tx - tickThick * 0.5f, cy - tickLen, tickThick, tickLen * 2.0f);
        }

        // 2. Recessed fader slot (dark channel with bevel)
        juce::Rectangle<float> slotRect(trackX - 2.0f, cy - trackHeight * 0.5f, trackW + 4.0f, trackHeight);
        g.setColour(juce::Colour::fromRGB(10, 10, 12));
        g.fillRoundedRectangle(slotRect, trackHeight * 0.45f);
        g.setColour(juce::Colours::white.withAlpha(0.10f));
        g.drawRoundedRectangle(slotRect, trackHeight * 0.45f, 1.0f);

        // Subtle illuminated fill up to current fader position
        const float clampedPos = juce::jlimit(trackX, trackX + trackW, sliderPos);
        if (clampedPos > trackX + 1.0f)
        {
            juce::Rectangle<float> fillRect(trackX, cy - trackHeight * 0.22f,
                                            clampedPos - trackX, trackHeight * 0.44f);
            g.setColour(juce::Colour::fromRGB(230, 150, 45).withAlpha(0.55f));
            g.fillRoundedRectangle(fillRect, trackHeight * 0.22f);
        }

        // 3. Hardware Fader Cap (3D studio mixer cap with center indicator line)
        juce::Rectangle<float> capRect(clampedPos - capWidth * 0.5f,
                                       cy - capHeight * 0.5f,
                                       capWidth, capHeight);

        // Drop shadow
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.fillRoundedRectangle(capRect.translated(1.5f, 2.0f), 3.0f);

        // Outer dark bezel of cap
        g.setColour(juce::Colour::fromRGB(25, 25, 28));
        g.fillRoundedRectangle(capRect, 3.0f);

        // Metallic brushed body gradient (concave fader finger groove)
        auto bodyRect = capRect.reduced(1.5f, 1.5f);
        juce::ColourGradient capGrad(juce::Colour::fromRGB(95, 98, 105), bodyRect.getX(), bodyRect.getY(),
                                     juce::Colour::fromRGB(52, 54, 58), bodyRect.getRight(), bodyRect.getY(), false);
        capGrad.addColour(0.35, juce::Colour::fromRGB(42, 44, 48));
        capGrad.addColour(0.65, juce::Colour::fromRGB(42, 44, 48));
        g.setGradientFill(capGrad);
        g.fillRoundedRectangle(bodyRect, 2.2f);

        // Left & right raised shoulders of the fader cap
        const float shoulderW = bodyRect.getWidth() * 0.22f;
        g.setColour(juce::Colours::white.withAlpha(0.14f));
        g.fillRect(bodyRect.getX(), bodyRect.getY() + 1.0f, shoulderW, bodyRect.getHeight() - 2.0f);
        g.fillRect(bodyRect.getRight() - shoulderW, bodyRect.getY() + 1.0f, shoulderW, bodyRect.getHeight() - 2.0f);

        // Center indicator line (warm ivory/amber)
        const float lineW = juce::jmax(2.0f, capWidth * 0.11f);
        juce::Rectangle<float> centerLine(clampedPos - lineW * 0.5f,
                                          bodyRect.getY() + 2.0f,
                                          lineW,
                                          bodyRect.getHeight() - 4.0f);
        g.setColour(juce::Colour::fromRGB(240, 210, 120));
        g.fillRoundedRectangle(centerLine, 1.0f);
    }

    void drawToggleButton(juce::Graphics& g, juce::ToggleButton& button,
                          bool shouldDrawButtonAsHighlighted, bool /*shouldDrawButtonAsDown*/) override
    {
        auto area = button.getLocalBounds().toFloat().reduced(4.0f, 4.0f);
        const bool isOn = button.getToggleState();

        // Hardware push-button width proportional to height (matches SDD-320 switch style)
        const float btnH = juce::jmin(area.getHeight() * 0.82f, 44.0f);
        const float btnW = btnH * 1.35f;
        juce::Rectangle<float> swRect(area.getX() + 2.0f,
                                      area.getCentreY() - btnH * 0.5f,
                                      btnW, btnH);

        // Outer bezel
        g.setColour(juce::Colour::fromRGB(18, 18, 20));
        g.fillRoundedRectangle(swRect, 4.0f);

        // Cap body
        auto capRect = swRect.reduced(2.5f, isOn ? 3.2f : 2.0f);
        juce::Colour capCol = isOn ? juce::Colour::fromRGB(215, 195, 145)
                                   : juce::Colour::fromRGB(95, 95, 98);
        if (shouldDrawButtonAsHighlighted)
            capCol = capCol.brighter(0.08f);

        g.setColour(capCol);
        g.fillRoundedRectangle(capRect, 2.5f);

        // LED bar inside button cap
        auto ledRect = capRect.removeFromTop(capRect.getHeight() * 0.28f)
                              .reduced(capRect.getWidth() * 0.20f, 1.8f);
        g.setColour(isOn ? juce::Colour::fromRGB(80, 255, 100)
                         : juce::Colour::fromRGB(40, 45, 40));
        g.fillRoundedRectangle(ledRect, 1.5f);

        // ON / OFF text inside cap
        g.setColour(juce::Colours::black.withAlpha(isOn ? 0.90f : 0.70f));
        g.setFont(juce::FontOptions().withHeight(capRect.getHeight() * 0.55f).withStyle("Bold"));
        g.drawText(isOn ? "ON" : "OFF", capRect.toNearestInt(), juce::Justification::centred);

        // Scaled title text next to the hardware button
        auto textRect = area.withLeft(swRect.getRight() + area.getHeight() * 0.22f);
        g.setColour(juce::Colours::white.withAlpha(0.90f));
        g.setFont(juce::FontOptions().withHeight(area.getHeight() * 0.40f).withStyle("Bold"));
        g.drawText(button.getButtonText(), textRect.toNearestInt(), juce::Justification::centredLeft);
    }

    juce::Font getLabelFont(juce::Label& label) override
    {
        // Only auto-scale the Slider's internal value textbox; regular labels use their own font
        if (dynamic_cast<juce::Slider*>(label.getParentComponent()) != nullptr)
        {
            const float h = static_cast<float>(label.getHeight());
            return juce::FontOptions().withHeight(juce::jmax(11.0f, h * 0.58f)).withStyle("Bold");
        }
        return label.getFont();
    }
};

//==============================================================================
class ModeSelector : public juce::Component
{
public:
    ModeSelector() = default;

    // Callback receives bitmask (0 = Off, bit 0..3 = Mode 1..4)
    std::function<void(int)> onMaskChanged;

    void setModeMask(int maskIn)
    {
        maskIn &= 0x0F;
        if (modeMask != maskIn)
        {
            modeMask = maskIn;
            repaint();
        }
    }

    int getModeMask() const noexcept { return modeMask; }

    void paint(juce::Graphics& g) override
    {
        auto area = getLocalBounds().reduced(6, 2);
        const int titleHeight = juce::jmax(16, area.getHeight() / 4);
        const int numButtons = 5; // 0 (Off), 1, 2, 3, 4
        const int spacing = juce::jmax(6, area.getWidth() / 45);
        const int btnWidth = (area.getWidth() - spacing * (numButtons - 1)) / numButtons;
        const int btnHeight = area.getHeight() - titleHeight - 4;
        const int topY = area.getY() + titleHeight + 2;

        // Title + active combination readout
        g.setColour(juce::Colours::white.withAlpha(0.9f));
        g.setFont(juce::FontOptions().withHeight(static_cast<float>(titleHeight) * 0.82f).withStyle("Bold"));
        g.drawText("MODES", area.getX(), area.getY(), area.getWidth() / 2, titleHeight,
                   juce::Justification::centredLeft);

        g.setColour(juce::Colours::lightgrey.withAlpha(0.75f));
        g.setFont(juce::FontOptions().withHeight(static_cast<float>(titleHeight) * 0.70f));
//        g.drawText("Klick = Kombinieren (1-4) | Rechtsklick = Einzel-Modus",
//                   area.getX() + area.getWidth() / 2, area.getY(), area.getWidth() / 2, titleHeight,
//                   juce::Justification::centredRight);

        // Authentic Roland SDD-320 button cap colors:
        // 0: Ivory/Grey, 1: Yellow, 2: Amber, 3: Orange, 4: Red-Orange
        const juce::Colour capColours[numButtons] = {
            juce::Colour::fromRGB(205, 205, 198), // Off
            juce::Colour::fromRGB(230, 195,  55), // Mode 1
            juce::Colour::fromRGB(230, 150,  45), // Mode 2
            juce::Colour::fromRGB(220, 105,  40), // Mode 3
            juce::Colour::fromRGB(205,  60,  40)  // Mode 4
        };

        const char* labels[numButtons] = { "OFF", "1", "2", "3", "4" };

        for (int i = 0; i < numButtons; ++i)
        {
            const int x = area.getX() + i * (btnWidth + spacing);
            juce::Rectangle<float> r(static_cast<float>(x),
                                     static_cast<float>(topY),
                                     static_cast<float>(btnWidth),
                                     static_cast<float>(btnHeight));

            const bool isActive = (i == 0) ? (modeMask == 0)
                                           : ((modeMask & (1 << (i - 1))) != 0);

            // Outer bezel
            g.setColour(juce::Colour::fromRGB(22, 22, 24));
            g.fillRoundedRectangle(r, 4.0f);

            // Button body (slightly recessed when pressed)
            auto capRect = r.reduced(3.0f, isActive ? 4.0f : 2.5f);
            juce::Colour baseCol = capColours[i];
            if (!isActive)
                baseCol = baseCol.darker(0.45f).withMultipliedSaturation(0.75f);

            g.setColour(baseCol);
            g.fillRoundedRectangle(capRect, 3.0f);

            // LED indicator bar at top of button
            auto ledRect = capRect.removeFromTop(capRect.getHeight() * 0.24f).reduced(capRect.getWidth() * 0.22f, 2.0f);
            if (isActive)
            {
                const juce::Colour ledCol = (i == 0)
                    ? juce::Colour::fromRGB(120, 235, 120)
                    : juce::Colour::fromRGB(80, 255, 100);
                g.setColour(ledCol);
                g.fillRoundedRectangle(ledRect, 2.0f);
            }
            else
            {
                g.setColour(juce::Colour::fromRGB(45, 50, 45));
                g.fillRoundedRectangle(ledRect, 2.0f);
            }

            // Button label
            g.setColour(juce::Colours::black.withAlpha(isActive ? 0.92f : 0.75f));
            g.setFont(juce::FontOptions().withHeight(capRect.getHeight() * 0.58f).withStyle("Bold"));
            g.drawText(labels[i], capRect.toNearestInt(), juce::Justification::centred);
        }
    }

    void mouseDown(const juce::MouseEvent& event) override
    {
        auto area = getLocalBounds().reduced(6, 2);
        const int numButtons = 5;
        const int spacing = juce::jmax(6, area.getWidth() / 45);
        const int btnWidth = (area.getWidth() - spacing * (numButtons - 1)) / numButtons;

        for (int i = 0; i < numButtons; ++i)
        {
            const int x = area.getX() + i * (btnWidth + spacing);
            if (event.x >= x && event.x <= x + btnWidth)
            {
                int newMask = modeMask;

                if (i == 0)
                {
                    // Button 0 (Off) releases all mode buttons 1..4
                    newMask = 0;
                }
                else
                {
                    const int bit = 1 << (i - 1);
                    if (event.mods.isRightButtonDown() || event.mods.isAltDown())
                    {
                        // Right-click or Alt-click: exclusive solo selection of this mode
                        newMask = bit;
                    }
                    else
                    {
                        // Left-click: toggle this button freely to allow authentic combinations (e.g. 1+4, 2+3)
                        newMask ^= bit;
                    }
                }

                modeMask = newMask;
                repaint();
                if (onMaskChanged)
                    onMaskChanged(modeMask);
                break;
            }
        }
    }

private:
    int modeMask = 0x01; // Default: Mode 1
};

class MultiModeAttachment : private juce::AudioProcessorValueTreeState::Listener,
                            private juce::AsyncUpdater
{
public:
    MultiModeAttachment(juce::AudioProcessorValueTreeState& state,
                        ModeSelector& selectorToControl)
        : audioState(state), selector(selectorToControl)
    {
        for (const char* id : modeIDs)
            audioState.addParameterListener(id, this);

        selector.onMaskChanged = [this](int newMask)
        {
            if (updating)
                return;
            updating = true;

            for (int i = 0; i < 4; ++i)
            {
                const bool on = (newMask & (1 << i)) != 0;
                if (auto* param = audioState.getParameter(modeIDs[i]))
                    param->setValueNotifyingHost(on ? 1.0f : 0.0f);
            }

            updating = false;
        };

        updateSelectorFromParameters();
    }

    ~MultiModeAttachment() override
    {
        cancelPendingUpdate();
        for (const char* id : modeIDs)
            audioState.removeParameterListener(id, this);
    }

private:
    static constexpr const char* modeIDs[4] = { "mode1", "mode2", "mode3", "mode4" };

    void parameterChanged(const juce::String&, float) override
    {
        triggerAsyncUpdate();
    }

    void handleAsyncUpdate() override
    {
        updateSelectorFromParameters();
    }

    void updateSelectorFromParameters()
    {
        if (updating)
            return;
        updating = true;

        int mask = 0;
        for (int i = 0; i < 4; ++i)
        {
            if (audioState.getRawParameterValue(modeIDs[i])->load() > 0.5f)
                mask |= (1 << i);
        }

        selector.setModeMask(mask);
        updating = false;
    }

    juce::AudioProcessorValueTreeState& audioState;
    ModeSelector& selector;
    bool updating { false };
};

class BBDDimensionAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit BBDDimensionAudioProcessorEditor(BBDDimensionAudioProcessor&);
    ~BBDDimensionAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    BBDDimensionAudioProcessor& audioProcessor;
    DimensionLookAndFeel dimensionLookAndFeel;

    ModeSelector modeSelector;
    juce::Grid grid;
    juce::Label titleLabel;
    juce::Label wetLabel;
    juce::Slider wetSlider;
    juce::ToggleButton vintageToggle;

    std::unique_ptr<MultiModeAttachment> modeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> vintageAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> wetAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BBDDimensionAudioProcessorEditor)
};
