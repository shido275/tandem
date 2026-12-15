#include "MainComponent.h"
#include "UiKit.h"

#include <algorithm>

namespace tandem
{
using ui::Icon;

namespace
{
constexpr int toolbarH = 40;
constexpr int pad = 12;
constexpr int devicesW = 250;
constexpr int routesW = 330;
constexpr int cardH = 54;
constexpr int cardGap = 6;
constexpr int packRowH = 48;
constexpr int packListW = 420;

juce::String typeName(ModDeviceType type)
{
    switch (type)
    {
        case ModDeviceType::lfo: return "LFO";
        case ModDeviceType::envelope: return "ENVELOPE";
        case ModDeviceType::random: return "RANDOM";
        case ModDeviceType::step: return "STEP";
        case ModDeviceType::macro: return "MACRO";
    }

    return "LFO";
}

juce::String targetName(ModTarget target)
{
    switch (target)
    {
        case ModTarget::volume: return "VOLUME";
        case ModTarget::pan: return "PAN";
        case ModTarget::lowpass: return "LOW-PASS";
        case ModTarget::drive: return "DRIVE";
    }

    return "VOLUME";
}

juce::Colour typeColour(ModDeviceType type)
{
    switch (type)
    {
        case ModDeviceType::lfo: return Colour::accent;
        case ModDeviceType::envelope: return Colour::amber;
        case ModDeviceType::random: return juce::Colour(0xfff37996);
        case ModDeviceType::step: return ui::accentBlue;
        case ModDeviceType::macro: return juce::Colour(0xffb18cf2);
    }

    return Colour::accent;
}

ModDeviceType typeFromString(const juce::String& text)
{
    if (text.equalsIgnoreCase("envelope")) return ModDeviceType::envelope;
    if (text.equalsIgnoreCase("random")) return ModDeviceType::random;
    if (text.equalsIgnoreCase("step")) return ModDeviceType::step;
    if (text.equalsIgnoreCase("macro")) return ModDeviceType::macro;
    return ModDeviceType::lfo;
}

ModTarget targetFromString(const juce::String& text)
{
    if (text.equalsIgnoreCase("pan")) return ModTarget::pan;
    if (text.equalsIgnoreCase("lowpass") || text.equalsIgnoreCase("low-pass"))
        return ModTarget::lowpass;
    if (text.equalsIgnoreCase("drive")) return ModTarget::drive;
    return ModTarget::volume;
}

juce::File packFolder()
{
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
        .getChildFile("Tandem")
        .getChildFile("Modulations");
}

juce::String builtInPack(const juce::String& name, const juce::String& description,
                         const juce::String& devices, const juce::String& routes)
{
    return "{\"name\":\"" + name + "\",\"author\":\"Tandem\",\"description\":\""
           + description + "\",\"devices\":" + devices + ",\"routes\":" + routes + "}";
}
} // namespace

ModulationsPanel::ModulationsPanel(Project& projectToUse) : project(projectToUse)
{
    packs.push_back({ "Slow Pulse", "Tandem",
                      "A slow sine LFO moves the track volume. Good for pads and drones.",
                      builtInPack("Slow Pulse", "A slow sine LFO moves the track volume.",
                                  "[{\"type\":\"lfo\",\"name\":\"Slow LFO\",\"rate\":0.25,\"depth\":1.0,\"shape\":\"sine\"}]",
                                  "[{\"device\":0,\"target\":\"volume\",\"amount\":0.35}]"),
                      {}, true });
    packs.push_back({ "Wide Drift", "Tandem",
                      "A very slow triangle LFO moves the pan from left to right.",
                      builtInPack("Wide Drift", "A very slow triangle LFO moves the pan.",
                                  "[{\"type\":\"lfo\",\"name\":\"Drift LFO\",\"rate\":0.08,\"depth\":1.0,\"shape\":\"triangle\"}]",
                                  "[{\"device\":0,\"target\":\"pan\",\"amount\":0.6}]"),
                      {}, true });
    packs.push_back({ "Pump Envelope", "Tandem",
                      "A repeating envelope ducks the volume. Use it for rhythmic pumping.",
                      builtInPack("Pump Envelope", "A repeating envelope ducks the volume.",
                                  "[{\"type\":\"envelope\",\"name\":\"Pump\",\"rate\":2.0,\"depth\":1.0}]",
                                  "[{\"device\":0,\"target\":\"volume\",\"amount\":-0.45}]"),
                      {}, true });
    packs.push_back({ "Step Filter", "Tandem",
                      "A step sequencer opens and closes the low-pass filter.",
                      builtInPack("Step Filter", "A step sequencer moves the low-pass filter.",
                                  "[{\"type\":\"step\",\"name\":\"Filter Steps\",\"rate\":4.0,\"depth\":1.0,\"steps\":8,\"stepValues\":[0.8,0.2,-0.4,0.5,-0.8,0.1,0.6,-0.2]}]",
                                  "[{\"device\":0,\"target\":\"lowpass\",\"amount\":0.7}]"),
                      {}, true });
    packs.push_back({ "Macro Drive", "Tandem",
                      "A macro knob adds drive to the track. Turn the macro to set the amount.",
                      builtInPack("Macro Drive", "A macro knob adds drive to the track.",
                                  "[{\"type\":\"macro\",\"name\":\"Drive Macro\",\"macro\":0.5}]",
                                  "[{\"device\":0,\"target\":\"drive\",\"amount\":0.5}]"),
                      {}, true });

    scanPacks();
}

Track* ModulationsPanel::track() const
{
    if (trackIndex < 0 || trackIndex >= static_cast<int>(project.tracks.size()))
        return nullptr;

    return project.tracks[static_cast<size_t>(trackIndex)].get();
}

void ModulationsPanel::setTrack(int index)
{
    trackIndex = juce::jlimit(0, juce::jmax(0, static_cast<int>(project.tracks.size()) - 1), index);
    selectedDevice = 0;
    deviceScroll = 0.0f;
    repaint();
}

void ModulationsPanel::showDemoRack()
{
    auto* current = track();

    if (current == nullptr || !current->modRack.devices.empty())
        return;

    ModDevice lfo;
    lfo.name = "Slow LFO";
    lfo.type = ModDeviceType::lfo;
    lfo.rate = 0.25f;
    lfo.depth = 1.0f;
    lfo.shape = "sine";

    ModDevice step;
    step.name = "Filter Steps";
    step.type = ModDeviceType::step;
    step.rate = 4.0f;
    step.depth = 1.0f;
    step.steps = 8;

    {
        const juce::SpinLock::ScopedLockType lock(project.structureLock);
        current->modRack.devices.push_back(lfo);
        current->modRack.devices.push_back(step);
        current->modRack.routes.push_back({ 0, ModTarget::volume, 0.35f });
        current->modRack.routes.push_back({ 1, ModTarget::lowpass, 0.7f });
    }
    selectedDevice = 0;
    repaint();
}

void ModulationsPanel::showPacks()
{
    view = View::packs;
    repaint();
}

void ModulationsPanel::scanPacks()
{
    const auto folder = packFolder();
    folder.createDirectory();

    const auto builtInCount = 5;
    packs.resize(static_cast<size_t>(builtInCount));

    for (const auto& file : folder.findChildFiles(juce::File::findFiles, false, "*.tandemmod"))
    {
        const auto text = file.loadFileAsString();
        auto parsed = juce::JSON::parse(text);
        auto* object = parsed.getDynamicObject();

        if (object == nullptr)
            continue;

        PackInfo info;
        info.name = object->getProperty("name").toString();
        info.author = object->getProperty("author").toString();
        info.description = object->getProperty("description").toString();
        info.json = text;
        info.file = file;
        info.builtIn = false;

        if (info.name.isEmpty())
            info.name = file.getFileNameWithoutExtension();
        if (info.author.isEmpty())
            info.author = "User";

        packs.push_back(std::move(info));
    }

    selectedPack = juce::jlimit(0, juce::jmax(0, static_cast<int>(packs.size()) - 1), selectedPack);
    repaint();
}

juce::Rectangle<int> ModulationsPanel::deviceCardBounds(int index) const
{
    return { pad, 52 + index * (cardH + cardGap) - juce::roundToInt(deviceScroll), devicesW, cardH };
}

juce::Rectangle<int> ModulationsPanel::deviceToggleBounds(int index) const
{
    auto card = deviceCardBounds(index);
    return { card.getX() + 10, card.getY() + 10, 12, 12 };
}

juce::Rectangle<int> ModulationsPanel::deviceRemoveBounds(int index) const
{
    auto card = deviceCardBounds(index);
    return { card.getRight() - 24, card.getY() + 8, 16, 16 };
}

juce::Rectangle<int> ModulationsPanel::routeBounds(int index) const
{
    return { getWidth() - routesW - pad, 70 + index * 46, routesW, 42 };
}

juce::Rectangle<int> ModulationsPanel::routeAmountBounds(int index) const
{
    auto row = routeBounds(index);
    return { row.getX() + 196, row.getY() + 15, row.getWidth() - 238, 12 };
}

juce::Rectangle<int> ModulationsPanel::routeRemoveBounds(int index) const
{
    auto row = routeBounds(index);
    return { row.getRight() - 24, row.getY() + 12, 16, 16 };
}

juce::Rectangle<int> ModulationsPanel::packBounds(int index) const
{
    return { pad, 52 + index * packRowH - juce::roundToInt(packScroll), packListW, packRowH - 4 };
}

juce::Rectangle<int> ModulationsPanel::packButtonBounds(int index) const
{
    const int y = getHeight() - 44;
    const int x = packListW + 24;

    switch (index)
    {
        case 0: return { x, y, 110, 28 };
        case 1: return { x + 118, y, 110, 28 };
        case 2: return { x + 236, y, 90, 28 };
        case 3: return { x + 334, y, 120, 28 };
    }

    return {};
}

juce::Rectangle<int> ModulationsPanel::sliderBounds(int which) const
{
    const int editorX = pad + devicesW + pad;
    const int editorW = getWidth() - editorX - routesW - pad * 2;
    return { editorX + 12, 170 + which * 32, editorW - 24, 22 };
}

juce::Rectangle<int> ModulationsPanel::shapeBounds(int index) const
{
    auto row = sliderBounds(2);
    const int width = row.getWidth() / 4;
    return { row.getX() + index * width, row.getY(), width - 4, row.getHeight() };
}

juce::Rectangle<int> ModulationsPanel::stepBarBounds(int index) const
{
    auto* current = track();

    if (current == nullptr || current->modRack.devices.empty())
        return {};

    const auto& device = current->modRack.devices[static_cast<size_t>(
        juce::jlimit(0, static_cast<int>(current->modRack.devices.size()) - 1, selectedDevice))];
    const int count = juce::jlimit(2, 16, device.steps);
    const int editorX = pad + devicesW + pad;
    const int editorW = getWidth() - editorX - routesW - pad * 2;
    const int width = (editorW - 24) / count;
    return { editorX + 12 + index * width, 258, juce::jmax(4, width - 3), 34 };
}

juce::Rectangle<int> ModulationsPanel::addDeviceBounds() const
{
    return { getWidth() - 112, 8, 100, 24 };
}

juce::Rectangle<int> ModulationsPanel::bypassBounds() const
{
    return { getWidth() - 196, 8, 76, 24 };
}

juce::Rectangle<int> ModulationsPanel::viewRackBounds() const
{
    return { getWidth() - 330, 8, 60, 24 };
}

juce::Rectangle<int> ModulationsPanel::viewPacksBounds() const
{
    return { getWidth() - 268, 8, 64, 24 };
}

juce::Rectangle<int> ModulationsPanel::addRouteBounds() const
{
    return { getWidth() - routesW - pad, getHeight() - 44, routesW, 28 };
}

void ModulationsPanel::addDevice(ModDeviceType type)
{
    auto* current = track();

    if (current == nullptr)
        return;

    if (onBeforeEdit)
        onBeforeEdit();

    ModDevice device;
    device.type = type;
    device.name = typeName(type) + " " + juce::String(static_cast<int>(current->modRack.devices.size()) + 1);
    device.rate = type == ModDeviceType::lfo ? 0.5f : (type == ModDeviceType::step ? 4.0f : 1.0f);
    device.depth = 1.0f;
    device.macro = 0.5f;
    device.steps = 8;
    device.shape = "sine";

    {
        const juce::SpinLock::ScopedLockType lock(project.structureLock);
        current->modRack.devices.push_back(device);
    }

    selectedDevice = static_cast<int>(current->modRack.devices.size()) - 1;

    if (onChanged)
        onChanged();

    repaint();
}

void ModulationsPanel::removeDevice(int index)
{
    auto* current = track();

    if (current == nullptr || index < 0 || index >= static_cast<int>(current->modRack.devices.size()))
        return;

    if (onBeforeEdit)
        onBeforeEdit();

    {
        const juce::SpinLock::ScopedLockType lock(project.structureLock);
        current->modRack.devices.erase(current->modRack.devices.begin() + index);

        auto& routes = current->modRack.routes;
        routes.erase(std::remove_if(routes.begin(), routes.end(),
                                    [index](const ModRoute& route) { return route.device == index; }),
                     routes.end());

        for (auto& route : routes)
            if (route.device > index)
                --route.device;
    }

    selectedDevice = juce::jlimit(0, juce::jmax(0, static_cast<int>(current->modRack.devices.size()) - 1),
                                  selectedDevice);

    if (onChanged)
        onChanged();

    repaint();
}

void ModulationsPanel::addRoute(int device, ModTarget target)
{
    auto* current = track();

    if (current == nullptr || device < 0 || device >= static_cast<int>(current->modRack.devices.size()))
        return;

    if (onBeforeEdit)
        onBeforeEdit();

    {
        const juce::SpinLock::ScopedLockType lock(project.structureLock);
        current->modRack.routes.push_back({ device, target, 0.5f });
    }

    if (onChanged)
        onChanged();

    repaint();
}

void ModulationsPanel::runPack(int index)
{
    if (index < 0 || index >= static_cast<int>(packs.size()))
        return;

    auto* current = track();

    if (current == nullptr)
        return;

    const auto& pack = packs[static_cast<size_t>(index)];
    auto parsed = juce::JSON::parse(pack.json);
    auto* object = parsed.getDynamicObject();

    if (object == nullptr)
    {
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                               "Pack could not run",
                                               "The pack file is not valid JSON.");
        return;
    }

    auto* deviceArray = object->getProperty("devices").getArray();

    if (deviceArray == nullptr || deviceArray->isEmpty())
    {
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                               "Pack could not run",
                                               "The pack has no devices.");
        return;
    }

    if (onBeforeEdit)
        onBeforeEdit();

    const int base = static_cast<int>(current->modRack.devices.size());

    {
        const juce::SpinLock::ScopedLockType lock(project.structureLock);

        for (const auto& entry : *deviceArray)
        {
            auto* item = entry.getDynamicObject();

            if (item == nullptr)
                continue;

            ModDevice device;
            device.type = typeFromString(item->getProperty("type").toString());
            device.name = item->getProperty("name").toString();

            if (device.name.isEmpty())
                device.name = typeName(device.type) + " " + juce::String(base + 1);

            device.rate = static_cast<float>(item->getProperty("rate"));
            device.depth = static_cast<float>(item->getProperty("depth"));
            device.macro = static_cast<float>(item->getProperty("macro"));
            device.steps = juce::jlimit(2, 16, static_cast<int>(item->getProperty("steps")));
            device.shape = item->getProperty("shape").toString();

            if (device.rate <= 0.0f)
                device.rate = 0.5f;
            if (device.depth <= 0.0f)
                device.depth = 1.0f;
            if (device.shape.isEmpty())
                device.shape = "sine";

            if (auto* values = item->getProperty("stepValues").getArray())
            {
                device.stepValues.clear();

                for (const auto& value : *values)
                    device.stepValues.push_back(static_cast<float>(value));
            }

            if (device.stepValues.empty())
                device.stepValues = { 0.8f, 0.2f, -0.4f, 0.5f, -0.8f, 0.1f, 0.6f, -0.2f };

            current->modRack.devices.push_back(std::move(device));
        }

        if (auto* routeArray = object->getProperty("routes").getArray())
        {
            for (const auto& entry : *routeArray)
            {
                auto* item = entry.getDynamicObject();

                if (item == nullptr)
                    continue;

                ModRoute route;
                route.device = base + static_cast<int>(item->getProperty("device"));
                route.target = targetFromString(item->getProperty("target").toString());
                route.amount = static_cast<float>(item->getProperty("amount"));

                if (route.device >= 0
                    && route.device < static_cast<int>(current->modRack.devices.size()))
                    current->modRack.routes.push_back(route);
            }
        }
    }

    selectedDevice = base;
    view = View::rack;

    if (onChanged)
        onChanged();

    repaint();
}

void ModulationsPanel::installPack()
{
    const auto folder = packFolder();
    folder.createDirectory();

    fileChooser = std::make_unique<juce::FileChooser>("Install modulation pack", folder,
                                                      "*.tandemmod");
    auto safe = juce::Component::SafePointer<ModulationsPanel>(this);

    fileChooser->launchAsync(juce::FileBrowserComponent::openMode
                                 | juce::FileBrowserComponent::canSelectFiles,
                             [safe, folder](const juce::FileChooser& chooser)
                             {
                                 if (safe == nullptr)
                                     return;

                                 const auto source = chooser.getResult();

                                 if (!source.existsAsFile())
                                     return;

                                 const auto target = folder.getChildFile(source.getFileName());

                                 if (source == target || source.copyFileTo(target))
                                 {
                                     safe->scanPacks();
                                     safe->selectedPack = static_cast<int>(safe->packs.size()) - 1;
                                     safe->repaint();
                                 }
                                 else
                                 {
                                     juce::AlertWindow::showMessageBoxAsync(
                                         juce::MessageBoxIconType::WarningIcon,
                                         "Pack could not be installed",
                                         "The file could not be copied to the Modulations folder.");
                                 }
                             });
}

void ModulationsPanel::openPackFolder()
{
    const auto folder = packFolder();
    folder.createDirectory();
    folder.revealToUser();
}

void ModulationsPanel::paint(juce::Graphics& g)
{
    g.fillAll(Colour::panel);
    g.setColour(Colour::lineSoft);
    g.drawHorizontalLine(toolbarH - 1, 0.0f, static_cast<float>(getWidth()));

    g.setFont(ui::mono(8.0f, true));
    g.setColour(Colour::accent);
    g.drawText("MODULATIONS", pad, 0, 110, toolbarH, juce::Justification::centredLeft);

    auto* current = track();
    g.setFont(ui::sans(12.0f, true));
    g.setColour(Colour::text);
    g.drawText(current != nullptr ? current->name : "No track", 118, 0,
               juce::jmax(0, getWidth() - 470), toolbarH, juce::Justification::centredLeft);

    auto drawSegment = [&](juce::Rectangle<int> area, const juce::String& text, bool active)
    {
        g.setColour(active ? Colour::accent.withAlpha(0.16f) : Colour::panelRaised);
        g.fillRoundedRectangle(area.toFloat(), 4.0f);
        g.setColour(active ? Colour::accent.withAlpha(0.55f) : Colour::line);
        g.drawRoundedRectangle(area.toFloat(), 4.0f, 1.0f);
        g.setFont(ui::mono(7.0f, true));
        g.setColour(active ? Colour::accent : Colour::muted);
        g.drawText(text, area, juce::Justification::centred);
    };

    drawSegment(viewRackBounds(), "RACK", view == View::rack);
    drawSegment(viewPacksBounds(), "PACKS", view == View::packs);

    auto bypass = bypassBounds();
    const bool bypassed = current != nullptr && current->modRack.bypass;
    g.setColour(bypassed ? Colour::danger.withAlpha(0.16f) : Colour::panelRaised);
    g.fillRoundedRectangle(bypass.toFloat(), 4.0f);
    g.setColour(bypassed ? Colour::danger.withAlpha(0.55f) : Colour::line);
    g.drawRoundedRectangle(bypass.toFloat(), 4.0f, 1.0f);
    g.setFont(ui::mono(7.0f, true));
    g.setColour(bypassed ? Colour::danger : Colour::muted);
    g.drawText("BYPASS", bypass, juce::Justification::centred);

    auto add = addDeviceBounds();
    g.setColour(Colour::accent.withAlpha(0.12f));
    g.fillRoundedRectangle(add.toFloat(), 4.0f);
    g.setColour(Colour::accent.withAlpha(0.5f));
    g.drawRoundedRectangle(add.toFloat(), 4.0f, 1.0f);
    g.setFont(ui::mono(7.0f, true));
    g.setColour(Colour::accent);
    g.drawText("+ DEVICE", add, juce::Justification::centred);

    if (current == nullptr)
        return;

    if (view == View::packs)
    {
        g.setFont(ui::mono(6.5f, true));
        g.setColour(Colour::dim);
        g.drawText("PACKS & SCRIPTS", pad, 40, packListW, 12, juce::Justification::centredLeft);

        g.saveState();
        g.reduceClipRegion(0, 48, packListW + pad, getHeight() - 48);

        for (int index = 0; index < static_cast<int>(packs.size()); ++index)
        {
            auto row = packBounds(index);

            if (row.getBottom() < 48 || row.getY() > getHeight())
                continue;

            const bool selected = index == selectedPack;
            g.setColour(selected ? Colour::panelHigh : Colour::panelRaised);
            g.fillRoundedRectangle(row.toFloat(), 4.0f);
            g.setColour(selected ? Colour::accent.withAlpha(0.5f) : Colour::lineSoft);
            g.drawRoundedRectangle(row.toFloat(), 4.0f, 1.0f);

            g.setFont(ui::sans(12.0f, true));
            g.setColour(Colour::text);
            g.drawText(packs[static_cast<size_t>(index)].name, row.getX() + 12, row.getY() + 6,
                       row.getWidth() - 110, 16, juce::Justification::centredLeft);

            g.setFont(ui::mono(6.5f));
            g.setColour(Colour::muted);
            g.drawText(packs[static_cast<size_t>(index)].author, row.getX() + 12, row.getY() + 24,
                       row.getWidth() - 110, 12, juce::Justification::centredLeft);

            g.setFont(ui::mono(6.0f, true));
            g.setColour(packs[static_cast<size_t>(index)].builtIn ? Colour::accent : Colour::amber);
            g.drawText(packs[static_cast<size_t>(index)].builtIn ? "BUILT-IN" : "USER",
                       row.getRight() - 76, row.getY() + 14, 64, 12,
                       juce::Justification::centredRight);
        }

        g.restoreState();

        if (selectedPack >= 0 && selectedPack < static_cast<int>(packs.size()))
        {
            const auto& pack = packs[static_cast<size_t>(selectedPack)];
            const int x = packListW + 24;
            const int width = getWidth() - x - pad;

            g.setFont(ui::mono(6.5f, true));
            g.setColour(Colour::dim);
            g.drawText("PACK", x, 40, width, 12, juce::Justification::centredLeft);

            g.setFont(ui::sans(18.0f, true));
            g.setColour(Colour::text);
            g.drawText(pack.name, x, 58, width, 24, juce::Justification::centredLeft);

            g.setFont(ui::mono(7.0f));
            g.setColour(Colour::muted);
            g.drawText(pack.author + (pack.builtIn ? "  /  BUILT-IN" : "  /  USER SCRIPT"),
                       x, 84, width, 14, juce::Justification::centredLeft);

            g.setFont(ui::sans(12.0f));
            g.setColour(Colour::textSoft);
            g.drawFittedText(pack.description, x, 102, width, 70,
                             juce::Justification::topLeft, 4);

            g.setColour(Colour::lineSoft);
            g.drawHorizontalLine(178, static_cast<float>(x), static_cast<float>(x + width));

            g.setFont(ui::mono(7.0f));
            g.setColour(Colour::dim);
            g.drawFittedText("Packs are JSON scripts. RUN adds their devices and routes to the "
                             "selected track. INSTALL copies a .tandemmod file into the Modulations "
                             "folder. This is not a ReaScript or Lua engine.",
                             x, 188, width, 60, juce::Justification::topLeft, 4);

            const char* labels[] = { "RUN PACK", "INSTALL...", "REFRESH", "OPEN FOLDER" };

            for (int button = 0; button < 4; ++button)
            {
                auto area = packButtonBounds(button);
                const bool primary = button == 0;
                g.setColour(primary ? Colour::accent.withAlpha(0.16f) : Colour::panelRaised);
                g.fillRoundedRectangle(area.toFloat(), 4.0f);
                g.setColour(primary ? Colour::accent.withAlpha(0.55f) : Colour::line);
                g.drawRoundedRectangle(area.toFloat(), 4.0f, 1.0f);
                g.setFont(ui::mono(7.0f, true));
                g.setColour(primary ? Colour::accent : Colour::textSoft);
                g.drawText(labels[button], area, juce::Justification::centred);
            }
        }

        return;
    }

    g.setFont(ui::mono(6.5f, true));
    g.setColour(Colour::dim);
    g.drawText("RACK DEVICES", pad, 40, devicesW, 12, juce::Justification::centredLeft);

    g.saveState();
    g.reduceClipRegion(0, 48, devicesW + pad, getHeight() - 48);

    for (int index = 0; index < static_cast<int>(current->modRack.devices.size()); ++index)
    {
        auto card = deviceCardBounds(index);

        if (card.getBottom() < 48 || card.getY() > getHeight())
            continue;

        const auto& device = current->modRack.devices[static_cast<size_t>(index)];
        const bool selected = index == selectedDevice;
        g.setColour(selected ? Colour::panelHigh : Colour::panelRaised);
        g.fillRoundedRectangle(card.toFloat(), 4.0f);
        g.setColour(selected ? Colour::accent.withAlpha(0.55f) : Colour::lineSoft);
        g.drawRoundedRectangle(card.toFloat(), 4.0f, 1.0f);

        g.setColour(typeColour(device.type).withAlpha(device.enabled ? 0.9f : 0.3f));
        g.fillRoundedRectangle(card.getX() + 4.0f, card.getY() + 8.0f, 3.0f,
                               card.getHeight() - 16.0f, 1.5f);

        auto toggle = deviceToggleBounds(index);
        g.setColour(device.enabled ? typeColour(device.type) : Colour::line);
        g.fillEllipse(toggle.toFloat());

        g.setFont(ui::sans(12.0f, true));
        g.setColour(device.enabled ? Colour::text : Colour::muted);
        g.drawText(device.name, card.getX() + 30, card.getY() + 8, card.getWidth() - 60, 16,
                   juce::Justification::centredLeft);

        g.setFont(ui::mono(6.5f));
        g.setColour(Colour::muted);
        g.drawText(typeName(device.type), card.getX() + 30, card.getY() + 26,
                   card.getWidth() - 60, 12, juce::Justification::centredLeft);

        g.setFont(ui::mono(6.5f));
        g.setColour(Colour::dim);
        g.drawText(juce::String(device.rate, 2) + " Hz", card.getX() + 30, card.getY() + 38,
                   card.getWidth() - 60, 10, juce::Justification::centredLeft);

        auto remove = deviceRemoveBounds(index);
        g.setColour(Colour::dim);
        g.setFont(ui::sans(13.0f));
        g.drawText("x", remove, juce::Justification::centred);
    }

    g.restoreState();

    if (current->modRack.devices.empty())
    {
        g.setFont(ui::sans(11.0f));
        g.setColour(Colour::dim);
        g.drawFittedText("No devices. Press + DEVICE to start a rack.", pad, 60, devicesW, 40,
                         juce::Justification::topLeft, 2);
    }

    const int editorX = pad + devicesW + pad;
    const int editorW = getWidth() - editorX - routesW - pad * 2;

    g.setFont(ui::mono(6.5f, true));
    g.setColour(Colour::dim);
    g.drawText("DEVICE", editorX, 40, editorW, 12, juce::Justification::centredLeft);

    if (!current->modRack.devices.empty())
    {
        const int index = juce::jlimit(0, static_cast<int>(current->modRack.devices.size()) - 1,
                                       selectedDevice);
        const auto& device = current->modRack.devices[static_cast<size_t>(index)];

        g.setFont(ui::sans(14.0f, true));
        g.setColour(Colour::text);
        g.drawText(device.name, editorX, 56, editorW, 18, juce::Justification::centredLeft);

        auto preview = juce::Rectangle<int>(editorX + 12, 74, editorW - 24, 88);
        g.setColour(Colour::bg);
        g.fillRoundedRectangle(preview.toFloat(), 4.0f);
        g.setColour(Colour::lineSoft);
        g.drawRoundedRectangle(preview.toFloat(), 4.0f, 1.0f);

        for (int line = 1; line < 4; ++line)
        {
            g.setColour(Colour::lineSoft.withAlpha(0.7f));
            g.drawHorizontalLine(preview.getY() + preview.getHeight() * line / 4,
                                 static_cast<float>(preview.getX() + 4),
                                 static_cast<float>(preview.getRight() - 4));
        }

        const float centreY = static_cast<float>(preview.getCentreY());
        const auto amplitude = preview.getHeight() * 0.38f;
        juce::Path path;

        if (device.type == ModDeviceType::step)
        {
            const int count = juce::jlimit(2, 16, device.steps);
            const float width = static_cast<float>(preview.getWidth()) / count;

            for (int step = 0; step < count; ++step)
            {
                const float value = device.stepValues.empty()
                                        ? 0.0f
                                        : device.stepValues[static_cast<size_t>(
                                              step % static_cast<int>(device.stepValues.size()))];
                const float x = preview.getX() + step * width;
                const float y = centreY - value * amplitude;
                g.setColour(typeColour(device.type).withAlpha(0.7f));
                g.fillRoundedRectangle(x + 2.0f, juce::jmin(y, centreY), width - 4.0f,
                                       std::abs(y - centreY), 2.0f);
            }
        }
        else
        {
            for (int x = 0; x <= preview.getWidth(); ++x)
            {
                const double phase = static_cast<double>(x) / preview.getWidth();
                float value = 0.0f;

                if (device.type == ModDeviceType::lfo)
                {
                    if (device.shape == "triangle")
                        value = static_cast<float>(1.0 - 4.0 * std::abs(phase - 0.5));
                    else if (device.shape == "saw")
                        value = static_cast<float>(phase * 2.0 - 1.0);
                    else if (device.shape == "square")
                        value = phase < 0.5 ? 1.0f : -1.0f;
                    else
                        value = static_cast<float>(std::sin(phase * juce::MathConstants<double>::twoPi));
                }
                else if (device.type == ModDeviceType::envelope)
                {
                    value = phase < 0.08 ? static_cast<float>(phase / 0.08)
                                         : static_cast<float>(std::exp(-(phase - 0.08) * 6.0));
                }
                else if (device.type == ModDeviceType::random)
                {
                    const double step = std::floor(phase * 8.0);
                    const double hash = std::sin(step * 12.9898) * 43758.5453;
                    value = static_cast<float>((hash - std::floor(hash)) * 2.0 - 1.0);
                }
                else
                {
                    value = device.macro * 2.0f - 1.0f;
                }

                const float y = centreY - value * amplitude;

                if (x == 0)
                    path.startNewSubPath(static_cast<float>(preview.getX()), y);
                else
                    path.lineTo(static_cast<float>(preview.getX() + x), y);
            }

            g.setColour(typeColour(device.type));
            g.strokePath(path, juce::PathStrokeType(1.6f));
        }

        const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
        const double phase = std::fmod(now * device.rate + device.phase, 1.0);
        const float dotX = preview.getX() + static_cast<float>(phase) * preview.getWidth();
        const float dotY = centreY - evaluateModDevice(device, now) * amplitude;
        g.setColour(typeColour(device.type));
        g.fillEllipse(dotX - 3.0f, dotY - 3.0f, 6.0f, 6.0f);

        auto drawSlider = [&](int which, const juce::String& label, float value,
                              const juce::String& text)
        {
            auto row = sliderBounds(which);
            g.setFont(ui::mono(7.0f, true));
            g.setColour(Colour::muted);
            g.drawText(label, row.getX(), row.getY(), 76, row.getHeight(),
                       juce::Justification::centredLeft);

            auto track = row.withTrimmedLeft(80).withTrimmedRight(52).withSizeKeepingCentre(
                row.getWidth() - 132, 4);
            g.setColour(Colour::line);
            g.fillRoundedRectangle(track.toFloat(), 2.0f);
            g.setColour(typeColour(device.type));
            g.fillRoundedRectangle(track.toFloat().withWidth(track.getWidth() * value), 2.0f);
            g.fillEllipse(track.getX() + track.getWidth() * value - 4.0f,
                          track.getCentreY() - 4.0f, 8.0f, 8.0f);

            g.setFont(ui::mono(7.0f));
            g.setColour(Colour::textSoft);
            g.drawText(text, row.getRight() - 50, row.getY(), 50, row.getHeight(),
                       juce::Justification::centredRight);
        };

        if (device.type == ModDeviceType::macro)
        {
            drawSlider(2, "MACRO", device.macro, juce::String(device.macro, 2));
        }
        else
        {
            drawSlider(0, "RATE", (device.rate - 0.05f) / 9.95f, juce::String(device.rate, 2) + " Hz");
            drawSlider(1, "DEPTH", device.depth, juce::String(device.depth, 2));

            if (device.type == ModDeviceType::lfo)
            {
                const char* shapes[] = { "SINE", "TRI", "SAW", "SQR" };
                const char* values[] = { "sine", "triangle", "saw", "square" };

                for (int shape = 0; shape < 4; ++shape)
                {
                    auto area = shapeBounds(shape);
                    const bool active = device.shape == values[shape];
                    g.setColour(active ? Colour::accent.withAlpha(0.18f) : Colour::panelRaised);
                    g.fillRoundedRectangle(area.toFloat(), 3.0f);
                    g.setColour(active ? Colour::accent.withAlpha(0.5f) : Colour::lineSoft);
                    g.drawRoundedRectangle(area.toFloat(), 3.0f, 1.0f);
                    g.setFont(ui::mono(6.5f, true));
                    g.setColour(active ? Colour::accent : Colour::muted);
                    g.drawText(shapes[shape], area, juce::Justification::centred);
                }
            }
            else if (device.type == ModDeviceType::step)
            {
                g.setFont(ui::mono(7.0f, true));
                g.setColour(Colour::muted);
                g.drawText("STEPS", sliderBounds(2).getX(), sliderBounds(2).getY(), 76, 22,
                           juce::Justification::centredLeft);

                for (int step = 0; step < juce::jlimit(2, 16, device.steps); ++step)
                {
                    auto bar = stepBarBounds(step);
                    const float value = device.stepValues.empty()
                                            ? 0.0f
                                            : device.stepValues[static_cast<size_t>(
                                                  step % static_cast<int>(device.stepValues.size()))];
                    const float centre = bar.getCentreY();
                    const float y = centre - value * (bar.getHeight() * 0.5f - 2.0f);
                    g.setColour(Colour::lineSoft);
                    g.fillRoundedRectangle(bar.toFloat(), 2.0f);
                    g.setColour(typeColour(device.type).withAlpha(0.8f));
                    g.fillRoundedRectangle(bar.getX(), juce::jmin(y, centre), bar.getWidth(),
                                           std::abs(y - centre), 2.0f);
                }
            }
        }
    }
    else
    {
        g.setFont(ui::sans(11.0f));
        g.setColour(Colour::dim);
        g.drawFittedText("Add a device to edit it.", editorX, 60, editorW, 30,
                         juce::Justification::topLeft, 2);
    }

    const int routesX = getWidth() - routesW - pad;
    g.setFont(ui::mono(6.5f, true));
    g.setColour(Colour::dim);
    g.drawText("ROUTING", routesX, 40, routesW, 12, juce::Justification::centredLeft);

    for (int index = 0; index < static_cast<int>(current->modRack.routes.size()); ++index)
    {
        auto row = routeBounds(index);

        if (row.getBottom() > getHeight() - 48)
            break;

        const auto& route = current->modRack.routes[static_cast<size_t>(index)];
        g.setColour(Colour::panelRaised);
        g.fillRoundedRectangle(row.toFloat(), 4.0f);
        g.setColour(Colour::lineSoft);
        g.drawRoundedRectangle(row.toFloat(), 4.0f, 1.0f);

        const juce::String source = route.device >= 0
                                            && route.device < static_cast<int>(current->modRack.devices.size())
                                        ? current->modRack.devices[static_cast<size_t>(route.device)].name
                                        : "Missing";

        g.setFont(ui::sans(10.0f, true));
        g.setColour(Colour::textSoft);
        g.drawText(source, row.getX() + 10, row.getY() + 6, 110, 14,
                   juce::Justification::centredLeft);

        g.setFont(ui::mono(6.5f, true));
        g.setColour(Colour::accent);
        g.drawText(targetName(route.target), row.getX() + 10, row.getY() + 22, 110, 12,
                   juce::Justification::centredLeft);

        auto amount = routeAmountBounds(index);
        g.setColour(Colour::line);
        g.fillRoundedRectangle(amount.toFloat(), 2.0f);
        const float normalized = (route.amount + 1.0f) * 0.5f;
        g.setColour(Colour::accent);
        g.fillRoundedRectangle(amount.toFloat().withWidth(amount.getWidth() * normalized), 2.0f);
        g.fillEllipse(amount.getX() + amount.getWidth() * normalized - 4.0f,
                      amount.getCentreY() - 4.0f, 8.0f, 8.0f);

        g.setFont(ui::mono(6.5f));
        g.setColour(Colour::muted);
        g.drawText(juce::String(route.amount, 2), row.getRight() - 58, row.getY() + 12, 28, 12,
                   juce::Justification::centredRight);

        auto remove = routeRemoveBounds(index);
        g.setColour(Colour::dim);
        g.setFont(ui::sans(12.0f));
        g.drawText("x", remove, juce::Justification::centred);
    }

    auto addRoute = addRouteBounds();
    g.setColour(Colour::panelRaised);
    g.fillRoundedRectangle(addRoute.toFloat(), 4.0f);
    g.setColour(Colour::line);
    g.drawRoundedRectangle(addRoute.toFloat(), 4.0f, 1.0f);
    g.setFont(ui::mono(7.0f, true));
    g.setColour(Colour::textSoft);
    g.drawText("+ ROUTE", addRoute, juce::Justification::centred);
}

void ModulationsPanel::mouseDown(const juce::MouseEvent& event)
{
    auto* current = track();

    if (current == nullptr)
        return;

    const int x = event.x;
    const int y = event.y;

    if (y < toolbarH)
    {
        if (viewRackBounds().contains(x, y))
        {
            view = View::rack;
            repaint();
            return;
        }

        if (viewPacksBounds().contains(x, y))
        {
            view = View::packs;
            repaint();
            return;
        }

        if (bypassBounds().contains(x, y))
        {
            if (onBeforeEdit)
                onBeforeEdit();

            {
                const juce::SpinLock::ScopedLockType lock(project.structureLock);
                current->modRack.bypass = !current->modRack.bypass;
            }

            if (onChanged)
                onChanged();
            repaint();
            return;
        }

        if (addDeviceBounds().contains(x, y))
        {
            juce::PopupMenu menu;
            menu.addItem(1, "LFO");
            menu.addItem(2, "Envelope");
            menu.addItem(3, "Random");
            menu.addItem(4, "Step");
            menu.addItem(5, "Macro");
            auto safe = juce::Component::SafePointer<ModulationsPanel>(this);
            menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
                               [safe](int result)
                               {
                                   if (safe == nullptr || result == 0)
                                       return;

                                   safe->addDevice(static_cast<ModDeviceType>(result - 1));
                               });
            return;
        }

        return;
    }

    if (view == View::packs)
    {
        for (int index = 0; index < static_cast<int>(packs.size()); ++index)
        {
            if (packBounds(index).contains(x, y))
            {
                selectedPack = index;
                repaint();
                return;
            }
        }

        for (int button = 0; button < 4; ++button)
        {
            if (!packButtonBounds(button).contains(x, y))
                continue;

            if (button == 0)
                runPack(selectedPack);
            else if (button == 1)
                installPack();
            else if (button == 2)
                scanPacks();
            else
                openPackFolder();

            return;
        }

        return;
    }

    for (int index = 0; index < static_cast<int>(current->modRack.devices.size()); ++index)
    {
        if (deviceToggleBounds(index).contains(x, y))
        {
            if (onBeforeEdit)
                onBeforeEdit();

            {
                const juce::SpinLock::ScopedLockType lock(project.structureLock);
                current->modRack.devices[static_cast<size_t>(index)].enabled =
                    !current->modRack.devices[static_cast<size_t>(index)].enabled;
            }

            if (onChanged)
                onChanged();
            repaint();
            return;
        }

        if (deviceRemoveBounds(index).contains(x, y))
        {
            removeDevice(index);
            return;
        }

        if (deviceCardBounds(index).contains(x, y))
        {
            selectedDevice = index;
            repaint();
            return;
        }
    }

    if (!current->modRack.devices.empty())
    {
        const int index = juce::jlimit(0, static_cast<int>(current->modRack.devices.size()) - 1,
                                       selectedDevice);
        auto& device = current->modRack.devices[static_cast<size_t>(index)];

        for (int which = 0; which < 3; ++which)
        {
            if (!sliderBounds(which).contains(x, y))
                continue;

            if (device.type == ModDeviceType::macro)
            {
                if (which != 2)
                    continue;
            }
            else if (which == 2)
            {
                continue;
            }

            if (onBeforeEdit)
                onBeforeEdit();

            drag = which == 0 ? Drag::rate : (which == 1 ? Drag::depth : Drag::macro);
            dragIndex = index;
            dragArea = sliderBounds(which).withTrimmedLeft(80).withTrimmedRight(52);
            mouseDrag(event);
            return;
        }

        if (device.type == ModDeviceType::lfo)
        {
            for (int shape = 0; shape < 4; ++shape)
            {
                if (!shapeBounds(shape).contains(x, y))
                    continue;

                if (onBeforeEdit)
                    onBeforeEdit();

                const char* values[] = { "sine", "triangle", "saw", "square" };

                {
                    const juce::SpinLock::ScopedLockType lock(project.structureLock);
                    device.shape = values[shape];
                }

                if (onChanged)
                    onChanged();
                repaint();
                return;
            }
        }

        if (device.type == ModDeviceType::step)
        {
            for (int step = 0; step < juce::jlimit(2, 16, device.steps); ++step)
            {
                if (!stepBarBounds(step).contains(x, y))
                    continue;

                if (onBeforeEdit)
                    onBeforeEdit();

                drag = Drag::stepBar;
                dragIndex = step;
                dragArea = stepBarBounds(step);
                mouseDrag(event);
                return;
            }
        }
    }

    for (int index = 0; index < static_cast<int>(current->modRack.routes.size()); ++index)
    {
        if (routeRemoveBounds(index).contains(x, y))
        {
            if (onBeforeEdit)
                onBeforeEdit();

            {
                const juce::SpinLock::ScopedLockType lock(project.structureLock);
                current->modRack.routes.erase(current->modRack.routes.begin() + index);
            }

            if (onChanged)
                onChanged();
            repaint();
            return;
        }

        if (routeAmountBounds(index).contains(x, y))
        {
            if (onBeforeEdit)
                onBeforeEdit();
            drag = Drag::routeAmount;
            dragIndex = index;
            dragArea = routeAmountBounds(index);
            mouseDrag(event);
            return;
        }
    }

    if (addRouteBounds().contains(x, y))
    {
        if (current->modRack.devices.empty())
        {
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon,
                                                   "No devices",
                                                   "Add a device before you add a route.");
            return;
        }

        juce::PopupMenu menu;

        for (int index = 0; index < static_cast<int>(current->modRack.devices.size()); ++index)
            menu.addItem(index + 1, current->modRack.devices[static_cast<size_t>(index)].name);

        auto safe = juce::Component::SafePointer<ModulationsPanel>(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
                           [safe](int result)
                           {
                               if (safe == nullptr || result == 0)
                                   return;

                               juce::PopupMenu targets;
                               targets.addItem(1, "Volume");
                               targets.addItem(2, "Pan");
                               targets.addItem(3, "Low-pass");
                               targets.addItem(4, "Drive");
                               targets.showMenuAsync(
                                   juce::PopupMenu::Options().withTargetComponent(safe.getComponent()),
                                   [safe, result](int target)
                                   {
                                       if (safe == nullptr || target == 0)
                                           return;

                                       safe->addRoute(result - 1,
                                                      static_cast<ModTarget>(target - 1));
                                   });
                           });
    }
}

void ModulationsPanel::mouseDrag(const juce::MouseEvent& event)
{
    auto* current = track();

    if (current == nullptr || drag == Drag::none)
        return;

    if (drag == Drag::stepBar)
    {
        if (selectedDevice < 0
            || selectedDevice >= static_cast<int>(current->modRack.devices.size()))
            return;

        auto& device = current->modRack.devices[static_cast<size_t>(selectedDevice)];
        const int count = juce::jlimit(2, 16, device.steps);

        if (dragIndex < 0 || dragIndex >= count)
            return;

        const float value = juce::jlimit(-1.0f, 1.0f,
                                         (dragArea.getCentreY() - static_cast<float>(event.y))
                                             / (dragArea.getHeight() * 0.5f));

        {
            const juce::SpinLock::ScopedLockType lock(project.structureLock);

            if (device.stepValues.size() < static_cast<size_t>(count))
                device.stepValues.resize(static_cast<size_t>(count), 0.0f);

            device.stepValues[static_cast<size_t>(dragIndex)] = value;
        }

        repaint();
        return;
    }

    if (drag == Drag::routeAmount)
    {
        if (dragIndex < 0 || dragIndex >= static_cast<int>(current->modRack.routes.size()))
            return;

        const float normalized = juce::jlimit(
            0.0f, 1.0f, (event.x - dragArea.getX()) / static_cast<float>(juce::jmax(1, dragArea.getWidth())));

        {
            const juce::SpinLock::ScopedLockType lock(project.structureLock);
            current->modRack.routes[static_cast<size_t>(dragIndex)].amount = normalized * 2.0f - 1.0f;
        }

        repaint();
        return;
    }

    if (selectedDevice < 0 || selectedDevice >= static_cast<int>(current->modRack.devices.size()))
        return;

    auto& device = current->modRack.devices[static_cast<size_t>(selectedDevice)];
    const float normalized = juce::jlimit(
        0.0f, 1.0f, (event.x - dragArea.getX()) / static_cast<float>(juce::jmax(1, dragArea.getWidth())));

    {
        const juce::SpinLock::ScopedLockType lock(project.structureLock);

        if (drag == Drag::rate)
            device.rate = 0.05f + normalized * 9.95f;
        else if (drag == Drag::depth)
            device.depth = normalized;
        else if (drag == Drag::macro)
            device.macro = normalized;
    }

    repaint();
}

void ModulationsPanel::mouseUp(const juce::MouseEvent&)
{
    if (drag != Drag::none)
    {
        drag = Drag::none;
        dragIndex = -1;

        if (onChanged)
            onChanged();
    }
}

void ModulationsPanel::mouseWheelMove(const juce::MouseEvent& event,
                                      const juce::MouseWheelDetails& wheel)
{
    auto* current = track();

    if (current == nullptr)
        return;

    if (view == View::packs)
    {
        const int content = static_cast<int>(packs.size()) * packRowH;
        const int visible = getHeight() - 52;
        packScroll = juce::jlimit(0.0f, static_cast<float>(juce::jmax(0, content - visible)),
                                  packScroll - wheel.deltaY * 120.0f);
        repaint();
        return;
    }

    if (event.x < devicesW + pad)
    {
        const int content = static_cast<int>(current->modRack.devices.size()) * (cardH + cardGap);
        const int visible = getHeight() - 52;
        deviceScroll = juce::jlimit(0.0f, static_cast<float>(juce::jmax(0, content - visible)),
                                    deviceScroll - wheel.deltaY * 120.0f);
        repaint();
    }
}

void ModulationsPanel::mouseMove(const juce::MouseEvent&)
{
}
} // namespace tandem
