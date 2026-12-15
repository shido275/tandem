#include "PreferencesComponent.h"
#include "Theme.h"

namespace tandem
{
namespace
{
juce::Font mono(float height, bool bold = false)
{
    return juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), height,
                                        bold ? juce::Font::bold : juce::Font::plain));
}

juce::Label* makeLabel(juce::Component& parent, const juce::String& text, float height, juce::Colour colour)
{
    auto* label = new juce::Label();
    label->setText(text, juce::dontSendNotification);
    label->setFont(mono(height));
    label->setColour(juce::Label::textColourId, colour);
    parent.addAndMakeVisible(label);
    return label;
}

//==============================================================================
class AudioPage final : public juce::Component
{
public:
    explicit AudioPage(AudioEngine& engineToUse)
        : engine(engineToUse),
          selector(engineToUse.devices(), 0, 2, 1, 2, true, false, true, false)
    {
        addAndMakeVisible(selector);

        panelButton.setButtonText(
            juce::SystemStats::getOperatingSystemName().containsIgnoreCase("Windows")
                ? "ASIO CONTROL PANEL"
                : "DRIVER CONTROL PANEL");
        panelButton.onClick = [this]
        {
            if (auto* device = engine.devices().getCurrentAudioDevice())
                if (device->hasControlPanel())
                {
                    device->showControlPanel();
                    return;
                }

            status.setText("No driver control panel is active. Select ASIO on Windows first.",
                           juce::dontSendNotification);
        };
        addAndMakeVisible(panelButton);

        status.setFont(mono(9.0f));
        status.setColour(juce::Label::textColourId, Colour::muted);
        addAndMakeVisible(status);

        refresh();
    }

    void refresh()
    {
        auto type = engine.devices().getCurrentAudioDeviceType();
        auto* device = engine.devices().getCurrentAudioDevice();
        const bool asio = type.containsIgnoreCase("ASIO");

        juce::String text = "Driver: " + (type.isEmpty() ? "none" : type);

        if (asio)
            text << "   ·   ASIO active";
        else
            text << "   ·   ASIO needs a Windows build with an ASIO driver installed";

        if (device != nullptr && device->hasControlPanel())
            text << "   ·   driver panel available";

        panelButton.setEnabled(device != nullptr && device->hasControlPanel());
        status.setText(text, juce::dontSendNotification);
    }

    void resized() override
    {
        auto area = getLocalBounds();
        auto footer = area.removeFromBottom(52);
        selector.setBounds(area);

        panelButton.setBounds(footer.removeFromTop(24).removeFromLeft(190));
        footer.removeFromTop(4);
        status.setBounds(footer);
    }

private:
    AudioEngine& engine;
    juce::AudioDeviceSelectorComponent selector;
    juce::TextButton panelButton;
    juce::Label status;
};

//==============================================================================
class MetronomePage final : public juce::Component
{
public:
    explicit MetronomePage(Project& projectToUse) : project(projectToUse)
    {
        enabled.setButtonText("Click during playback and recording");
        enabled.setToggleState(project.metronome.load(), juce::dontSendNotification);
        enabled.onClick = [this] { project.metronome.store(enabled.getToggleState()); };
        addAndMakeVisible(enabled);

        levelTitle = makeLabel(*this, "CLICK LEVEL", 8.0f, Colour::muted);
        level.setSliderStyle(juce::Slider::LinearHorizontal);
        level.setTextBoxStyle(juce::Slider::TextBoxRight, false, 54, 20);
        level.setRange(0.0, 1.0, 0.01);
        level.setValue(project.metronomeLevel.load(), juce::dontSendNotification);
        level.onValueChange = [this] { project.metronomeLevel.store(static_cast<float>(level.getValue())); };
        addAndMakeVisible(level);

        soundTitle = makeLabel(*this, "CLICK SOUND", 8.0f, Colour::muted);
        sound.addItem("Click", 1);
        sound.addItem("Wood", 2);
        sound.addItem("Beep", 3);
        sound.setSelectedItemIndex(project.clickSound.load(), juce::dontSendNotification);
        sound.onChange = [this] { project.clickSound.store(sound.getSelectedItemIndex()); };
        addAndMakeVisible(sound);

        note = makeLabel(*this,
                         "The first beat of each bar is accented. "
                         "The transport CLICK button is the master switch.",
                         9.5f, Colour::dim);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(Colour::panel.darker(0.15f));
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(18, 14);
        enabled.setBounds(area.removeFromTop(28));
        area.removeFromTop(14);

        levelTitle->setBounds(area.removeFromTop(14));
        level.setBounds(area.removeFromTop(28));
        area.removeFromTop(14);

        soundTitle->setBounds(area.removeFromTop(14));
        sound.setBounds(area.removeFromTop(26).removeFromLeft(220));
        area.removeFromTop(18);

        note->setBounds(area.removeFromTop(40));
    }

private:
    Project& project;
    juce::ToggleButton enabled;
    juce::Label* levelTitle = nullptr;
    juce::Label* soundTitle = nullptr;
    juce::Label* note = nullptr;
    juce::Slider level;
    juce::ComboBox sound;
};

//==============================================================================
class ProjectPage final : public juce::Component
{
public:
    explicit ProjectPage(Project& projectToUse) : project(projectToUse)
    {
        tempoTitle = makeLabel(*this, "TEMPO", 8.0f, Colour::muted);
        tempo.setSliderStyle(juce::Slider::LinearHorizontal);
        tempo.setTextBoxStyle(juce::Slider::TextBoxRight, false, 70, 20);
        tempo.setRange(40.0, 240.0, 1.0);
        tempo.setValue(project.bpm.load(), juce::dontSendNotification);
        tempo.setTextValueSuffix(" BPM");
        tempo.onValueChange = [this] { project.bpm.store(tempo.getValue()); };
        addAndMakeVisible(tempo);

        barsTitle = makeLabel(*this, "ARRANGEMENT LENGTH", 8.0f, Colour::muted);
        bars.addItem("4 bars", 1);
        bars.addItem("8 bars", 2);
        bars.addItem("16 bars", 3);
        bars.addItem("32 bars", 4);
        const int barCount = project.bars.load();
        bars.setSelectedItemIndex(barCount == 4 ? 0 : barCount == 8 ? 1 : barCount == 16 ? 2 : 3,
                                  juce::dontSendNotification);
        bars.onChange = [this]
        {
            const int values[4] = { 4, 8, 16, 32 };
            project.bars.store(values[juce::jlimit(0, 3, bars.getSelectedItemIndex())]);
        };
        addAndMakeVisible(bars);

        makeLabel(*this, "TIME SIGNATURE", 8.0f, Colour::muted)->setBounds(18, 208, 200, 14);
        makeLabel(*this, "4 / 4   ·   fixed in this build", 10.0f, Colour::textSoft)->setBounds(18, 224, 300, 18);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(Colour::panel.darker(0.15f));
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(18, 14);
        tempoTitle->setBounds(area.removeFromTop(14));
        tempo.setBounds(area.removeFromTop(28));

        area.removeFromTop(16);
        barsTitle->setBounds(area.removeFromTop(14));
        bars.setBounds(area.removeFromTop(26).removeFromLeft(220));
    }

private:
    Project& project;
    juce::Label* tempoTitle = nullptr;
    juce::Label* barsTitle = nullptr;
    juce::Slider tempo;
    juce::ComboBox bars;
};

//==============================================================================
class InfoPage final : public juce::Component
{
public:
    explicit InfoPage(AudioEngine& engineToUse) : engine(engineToUse)
    {
        addAndMakeVisible(title);
        title.setText("AUDIO DRIVER INFORMATION", juce::dontSendNotification);
        title.setFont(mono(8.0f, true));
        title.setColour(juce::Label::textColourId, Colour::muted);

        refreshButton.setButtonText("REFRESH");
        refreshButton.onClick = [this] { refresh(); };
        addAndMakeVisible(refreshButton);

        for (int index = 0; index < 6; ++index)
        {
            auto* caption = makeLabel(*this, {}, 8.0f, Colour::muted);
            auto* value = makeLabel(*this, {}, 10.5f, Colour::textSoft);
            captions.add(caption);
            values.add(value);
        }

        note = makeLabel(*this,
                         "ASIO is a Windows driver model. Tandem asks JUCE for the driver list, "
                         "so a Windows build shows ASIO, WASAPI, DirectSound and MME. "
                         "macOS uses CoreAudio and Linux uses ALSA.",
                         9.5f, Colour::dim);

        refresh();
    }

    void refresh()
    {
        auto& devices = engine.devices();
        auto* device = devices.getCurrentAudioDevice();
        auto type = devices.getCurrentAudioDeviceType();
        const bool asio = type.containsIgnoreCase("ASIO");

        const juce::String names[6] = { "DRIVER TYPE", "DEVICE", "SAMPLE RATE", "BUFFER SIZE",
                                        "OUTPUT LATENCY", "ASIO" };

        juce::String entries[6];
        entries[0] = type.isEmpty() ? "No driver open" : type;
        entries[1] = device != nullptr ? device->getName() : "No device open";

        if (device != nullptr)
        {
            const double rate = device->getCurrentSampleRate();
            entries[2] = juce::String(rate / 1000.0, 1) + " kHz";
            entries[3] = juce::String(device->getCurrentBufferSizeSamples()) + " samples";
            entries[4] = juce::String(rate > 0.0
                                          ? device->getOutputLatencyInSamples() / rate * 1000.0
                                          : 0.0,
                                      2)
                         + " ms";
        }
        else
        {
            entries[2] = "—";
            entries[3] = "—";
            entries[4] = "—";
        }

        entries[5] = asio ? "Active"
                          : (juce::SystemStats::getOperatingSystemName().containsIgnoreCase("Windows")
                                 ? "Not active. Select ASIO in Devices."
                                 : "Not available on this system");

        for (int index = 0; index < 6; ++index)
        {
            captions[index]->setText(names[index], juce::dontSendNotification);
            values[index]->setText(entries[index], juce::dontSendNotification);
            values[index]->setColour(juce::Label::textColourId,
                                     (index == 5 && asio) ? Colour::accent : Colour::textSoft);
        }
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(Colour::panel.darker(0.15f));
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(18, 14);
        auto head = area.removeFromTop(24);
        title.setBounds(head.removeFromLeft(320));
        refreshButton.setBounds(head.removeFromRight(84).withSizeKeepingCentre(84, 22));
        area.removeFromTop(8);

        for (int index = 0; index < 6; ++index)
        {
            auto row = area.removeFromTop(38);
            captions[index]->setBounds(row.removeFromTop(14));
            values[index]->setBounds(row);
        }

        note->setBounds(area.removeFromTop(56));
    }

private:
    AudioEngine& engine;
    juce::Label title;
    juce::TextButton refreshButton;
    juce::OwnedArray<juce::Label> captions;
    juce::OwnedArray<juce::Label> values;
    juce::Label* note = nullptr;
};
} // namespace

//==============================================================================
PreferencesComponent::PreferencesComponent(AudioEngine& engineToUse, Project& projectToUse)
    : engine(engineToUse), project(projectToUse)
{
    heading.setText("Preferences", juce::dontSendNotification);
    heading.setFont(juce::Font(juce::FontOptions(19.0f, juce::Font::bold)));
    heading.setColour(juce::Label::textColourId, Colour::text);
    addAndMakeVisible(heading);

    subheading.setText("TANDEM NATIVE · AUDIO, MIDI AND SESSION SETTINGS", juce::dontSendNotification);
    subheading.setFont(mono(8.0f));
    subheading.setColour(juce::Label::textColourId, Colour::muted);
    addAndMakeVisible(subheading);

    pages.add(new AudioPage(engine));
    pages.add(new MetronomePage(project));
    pages.add(new ProjectPage(project));
    pages.add(new InfoPage(engine));

    for (auto* page : pages)
        addChildComponent(page);

    const juce::String names[4] = { "Audio Devices", "Metronome", "Project", "Driver Info" };

    for (int index = 0; index < 4; ++index)
    {
        auto* button = new juce::TextButton(names[index]);
        button->setClickingTogglesState(false);
        button->setColour(juce::TextButton::buttonOnColourId, Colour::accent.withAlpha(0.12f));
        button->setColour(juce::TextButton::textColourOnId, Colour::accent);
        button->onClick = [this, index] { selectPage(index); };
        pageButtons.add(button);
        addAndMakeVisible(button);
    }

    selectPage(0);
}

PreferencesComponent::~PreferencesComponent() = default;

void PreferencesComponent::paint(juce::Graphics& g)
{
    g.fillAll(Colour::panel);

    g.setColour(Colour::bg);
    g.fillRect(0, 0, 176, getHeight());

    g.setColour(Colour::line);
    g.fillRect(0, 55, getWidth(), 1);
    g.fillRect(176, 55, 1, getHeight() - 55);

    g.setColour(Colour::dim);
    g.setFont(mono(8.0f, true));
    g.drawText("PAGES", 14, 70, 130, 14, juce::Justification::centredLeft);
}

void PreferencesComponent::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop(56);

    heading.setBounds(header.removeFromLeft(220).withTrimmedTop(10).reduced(18, 0));
    subheading.setBounds(header.removeFromLeft(360).withTrimmedTop(26).reduced(0, 0));

    auto left = area.removeFromLeft(177);
    auto list = left.reduced(10, 8);
    list.removeFromTop(22);

    for (auto* button : pageButtons)
    {
        button->setBounds(list.removeFromTop(28));
        list.removeFromTop(4);
    }

    area.reduce(0, 0);
    for (auto* page : pages)
        page->setBounds(area);
}

void PreferencesComponent::selectPage(int index)
{
    currentPage = juce::jlimit(0, pages.size() - 1, index);

    for (int i = 0; i < pages.size(); ++i)
    {
        pages[i]->setVisible(i == currentPage);
        pageButtons[i]->setToggleState(i == currentPage, juce::dontSendNotification);
    }

    if (auto* audioPage = dynamic_cast<AudioPage*>(pages[currentPage]))
        audioPage->refresh();

    if (auto* infoPage = dynamic_cast<InfoPage*>(pages[currentPage]))
        infoPage->refresh();

    resized();
}
} // namespace tandem
