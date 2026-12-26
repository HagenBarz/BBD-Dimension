/*
  ==============================================================================
    BBD Dimension editor
  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

BBDDimensionAudioProcessorEditor::BBDDimensionAudioProcessorEditor(BBDDimensionAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    setLookAndFeel(&dimensionLookAndFeel);

    setSize(520, 220);
    setResizable(true, true);
    getConstrainer()->setFixedAspectRatio(520.0 / 220.0);
    setResizeLimits(520, 220, 1040, 440);

    titleLabel.setText("BBD DIMENSION", juce::NotificationType::dontSendNotification);
    titleLabel.setFont(juce::FontOptions().withHeight(24.0f).withStyle("Bold"));
    titleLabel.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(titleLabel);

    vintageToggle.setButtonText("VINTAGE");
    vintageToggle.setToggleState(true, juce::dontSendNotification);
    addAndMakeVisible(vintageToggle);

    wetLabel.setText("WET", juce::dontSendNotification);
    wetLabel.setJustificationType(juce::Justification::centredRight);
    wetLabel.setBorderSize(juce::BorderSize<int>(0, 2, 0, 6));
    addAndMakeVisible(wetLabel);

    wetSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    wetSlider.setRange(0.0, 1.0, 0.01);
    wetSlider.setValue(0.5);
    addAndMakeVisible(wetSlider);

    addAndMakeVisible(modeSelector);

    vintageAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        audioProcessor.parameters, "vintage", vintageToggle);

    wetAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.parameters, "wet", wetSlider);

    modeAttachment = std::make_unique<MultiModeAttachment>(
        audioProcessor.parameters, modeSelector);

    resized();
}

BBDDimensionAudioProcessorEditor::~BBDDimensionAudioProcessorEditor()
{
    setLookAndFeel(nullptr);
}

void BBDDimensionAudioProcessorEditor::paint(juce::Graphics& g)
{
    // Subtle dark rack-panel gradient inspired by the SDD-320 faceplate
    juce::ColourGradient bg(juce::Colour::fromRGB(36, 36, 40), 0.0f, 0.0f,
                            juce::Colour::fromRGB(24, 24, 27), 0.0f, static_cast<float>(getHeight()), false);
    g.setGradientFill(bg);
    g.fillAll();

    // Subtle recessed control strip framing the bottom section
    auto bottomStrip = wetSlider.getBounds().getUnion(vintageToggle.getBounds()).toFloat().expanded(4.0f, 2.0f);
    if (!bottomStrip.isEmpty())
    {
        g.setColour(juce::Colour::fromRGB(19, 19, 22));
        g.fillRoundedRectangle(bottomStrip, 5.0f);
        g.setColour(juce::Colours::white.withAlpha(0.06f));
        g.drawRoundedRectangle(bottomStrip, 5.0f, 1.0f);
    }
}

void BBDDimensionAudioProcessorEditor::resized()
{
    using Track = juce::Grid::TrackInfo;
    using Fr = juce::Grid::Fr;

    grid.templateRows = { Track(Fr(2)), Track(Fr(5)), Track(Fr(2)) };
    grid.templateColumns = {
        Track(Fr(1)), Track(Fr(1)), Track(Fr(1)), Track(Fr(1)),
        Track(Fr(1)), Track(Fr(1)), Track(Fr(1)), Track(Fr(1)),
        Track(Fr(1)), Track(Fr(1)), Track(Fr(1)), Track(Fr(1))
    };
    grid.autoFlow = juce::Grid::AutoFlow::row;

    grid.items = {
        juce::GridItem(&titleLabel).withArea(1, 1, 2, 13),
        juce::GridItem(&modeSelector).withArea(2, 1, 3, 13),
        juce::GridItem(&vintageToggle).withArea(3, 1, 4, 4),
        juce::GridItem(&wetLabel).withArea(3, 4, 4, 6),
        juce::GridItem(&wetSlider).withArea(3, 6, 4, 13)
    };

    grid.performLayout(getLocalBounds().reduced(10, 6));

    // Scale title font
    auto titleArea = titleLabel.getBounds();
    titleLabel.setFont(juce::FontOptions().withHeight(titleArea.getHeight() * 0.65f).withStyle("Bold"));

    // Scale WET label font to match VINTAGE label height
    auto wetLabelArea = wetLabel.getBounds().reduced(4, 4);
    wetLabel.setFont(juce::FontOptions().withHeight(wetLabelArea.getHeight() * 0.40f).withStyle("Bold"));

    // Scale slider value text-box proportionally with window size
    auto sliderArea = wetSlider.getBounds();
    const int boxH = juce::jmax(18, static_cast<int>(sliderArea.getHeight() * 0.56f));
    const int boxW = juce::jmax(44, static_cast<int>(boxH * 2.1f));
    wetSlider.setTextBoxStyle(juce::Slider::TextBoxLeft, false, boxW, boxH);
}
