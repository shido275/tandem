#include "MainComponent.h"
#include "ReaScriptLibrary.h"
#include "UiKit.h"

#include <algorithm>
#include <array>

namespace tandem
{
namespace
{
constexpr int pad = 12;
constexpr int rowH = 48;
constexpr int toolbarY = 8;

juce::String packageTag(const ReaPackPackage& package)
{
    if (package.isLuaScript())
        return "LUA";

    if (package.isScript())
    {
        for (const auto& source : package.sources)
        {
            if (source.file.endsWithIgnoreCase(".eel"))
                return "EEL";

            if (source.file.endsWithIgnoreCase(".py"))
                return "PY";
        }

        return "SCRIPT";
    }

    if (package.type.equalsIgnoreCase("effect"))
        return "JSFX";

    if (package.type.equalsIgnoreCase("extension"))
        return "EXT";

    if (package.type.equalsIgnoreCase("theme"))
        return "THEME";

    if (package.type.equalsIgnoreCase("langpack"))
        return "LANG";

    if (package.type.isEmpty())
        return "PACK";

    return package.type.toUpperCase().substring(0, 7);
}

juce::Colour packageColour(const ReaPackPackage& package)
{
    if (package.isLuaScript())
        return Colour::accent;

    if (package.isScript() || package.type.equalsIgnoreCase("effect"))
        return Colour::amber;

    return Colour::muted;
}
} // namespace

struct ScriptsPanel::Impl
{
    enum class View { scripts, addons };

    ScriptsPanel& owner;
    Project& project;
    ReaScriptEngine& engine;
    ReaScriptLibrary library;
    std::vector<ReaScriptEntry> scripts;
    View view = View::scripts;
    int selectedScript = 0;
    int selectedPackage = 0;
    float scriptScroll = 0.0f;
    float packageScroll = 0.0f;
    juce::String lastError;
    juce::String notice;
    std::unique_ptr<juce::FileChooser> fileChooser;

    Impl(ScriptsPanel& ownerToUse, Project& projectToUse, ReaScriptEngine& engineToUse)
        : owner(ownerToUse), project(projectToUse), engine(engineToUse), library()
    {
        rescan();
    }

    int listWidth() const
    {
        return juce::jlimit(250, 390, owner.getWidth() * 33 / 100);
    }

    int detailX() const { return pad + listWidth() + 24; }
    int detailWidth() const { return juce::jmax(200, owner.getWidth() - detailX() - pad); }

    juce::Rectangle<int> scriptsViewBounds() const
    {
        return { owner.getWidth() - 204, toolbarY, 88, 24 };
    }

    juce::Rectangle<int> addonsViewBounds() const
    {
        return { owner.getWidth() - 108, toolbarY, 96, 24 };
    }

    juce::Rectangle<int> scriptRowBounds(int index) const
    {
        return { pad, 52 + index * rowH - juce::roundToInt(scriptScroll), listWidth(), rowH - 4 };
    }

    juce::Rectangle<int> packageRowBounds(int index) const
    {
        return { pad, 52 + index * rowH - juce::roundToInt(packageScroll), listWidth(),
                 rowH - 4 };
    }

    juce::Rectangle<int> buttonBounds(int index) const
    {
        const int x = detailX();
        const int y = owner.getHeight() - 44;

        if (index == 0)
            return { x, y, 108, 28 };

        if (view == View::scripts)
        {
            if (index == 1)
                return { x + 116, y, 108, 28 };
            if (index == 2)
                return { x + 232, y, 78, 28 };
            return { x + 318, y, 110, 28 };
        }

        if (index == 1)
            return { x + 116, y, 140, 28 };
        if (index == 2)
            return { x + 264, y, 78, 28 };
        return { x + 350, y, 110, 28 };
    }

    void clampSelections()
    {
        selectedScript = juce::jlimit(0, juce::jmax(0, static_cast<int>(scripts.size()) - 1),
                                      selectedScript);
        selectedPackage = juce::jlimit(
            0, juce::jmax(0, static_cast<int>(library.getPackages().size()) - 1),
            selectedPackage);
        clampScroll();
    }

    void clampScroll()
    {
        const int visible = juce::jmax(1, owner.getHeight() - 52);
        const int scriptContent = static_cast<int>(scripts.size()) * rowH;
        const int packageContent = static_cast<int>(library.getPackages().size()) * rowH;
        scriptScroll = juce::jlimit(0.0f,
                                    static_cast<float>(juce::jmax(0, scriptContent - visible)),
                                    scriptScroll);
        packageScroll = juce::jlimit(0.0f,
                                     static_cast<float>(juce::jmax(0, packageContent - visible)),
                                     packageScroll);
    }

    void rescan()
    {
        scripts = library.scanScripts();
        library.scanRepositories();
        clampSelections();
    }

    void runSelected()
    {
        if (selectedScript < 0 || selectedScript >= static_cast<int>(scripts.size()))
            return;

        const auto entry = scripts[static_cast<size_t>(selectedScript)];
        notice.clear();
        lastError.clear();
        engine.clearOutput();
        engine.resetModified();
        engine.setResourcePath(entry.resourceRoot);

        if (owner.onBeforeRun)
            owner.onBeforeRun();

        juce::String error;
        const bool ok = engine.runFile(entry.file, error);

        if (!ok)
            lastError = error;

        if (engine.wasProjectModified() && owner.onAfterRun)
            owner.onAfterRun();

        owner.repaint();
    }

    void installScriptPrompt()
    {
        fileChooser = std::make_unique<juce::FileChooser>(
            "Install Lua ReaScript",
            juce::File::getSpecialLocation(juce::File::userHomeDirectory), "*.lua");

        juce::Component::SafePointer<ScriptsPanel> safe(&owner);
        fileChooser->launchAsync(juce::FileBrowserComponent::openMode
                                     | juce::FileBrowserComponent::canSelectFiles,
                                 [safe](const juce::FileChooser& chooser)
        {
            if (safe == nullptr)
                return;

            const auto file = chooser.getResult();

            if (file == juce::File())
                return;

            juce::String error;
            juce::File installed;

            if (!safe->impl->library.installScriptFile(file, error, &installed))
            {
                juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                                       "Install failed", error);
                return;
            }

            safe->impl->rescan();

            for (int index = 0; index < static_cast<int>(safe->impl->scripts.size()); ++index)
                if (safe->impl->scripts[static_cast<size_t>(index)].file == installed)
                {
                    safe->impl->view = View::scripts;
                    safe->impl->selectedScript = index;
                    break;
                }

            safe->impl->lastError.clear();
            safe->impl->notice = "Installed " + installed.getFileName() + ".";
            safe->repaint();
        });
    }

    void addRepository(const juce::String& source)
    {
        juce::String error;

        if (!library.importRepository(source, error))
        {
            lastError = error;
            owner.repaint();
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                                   "ReaPack repository", error);
            return;
        }

        lastError.clear();
        rescan();
        notice = "Repository loaded. " + juce::String(static_cast<int>(library.getPackages().size()))
                 + " package(s) available.";
        owner.repaint();
    }

    void addRepositoryPrompt()
    {
        auto* window = new juce::AlertWindow(
            "Add ReaPack repository",
            "Enter a ReaPack index.xml URL or the path to a local index.xml file.",
            juce::MessageBoxIconType::NoIcon);
        window->addTextEditor("source", "", "Index URL or path");
        window->addButton("Add", 1, juce::KeyPress(juce::KeyPress::returnKey));
        window->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));

        juce::Component::SafePointer<ScriptsPanel> safe(&owner);
        window->enterModalState(true, juce::ModalCallbackFunction::create(
            [safe, window](int result)
            {
                const auto source = window->getTextEditorContents("source");

                if (safe != nullptr && result == 1)
                    safe->impl->addRepository(source);

                delete window;
            }),
            true);
    }

    void installSelectedPackage()
    {
        const auto& packages = library.getPackages();

        if (selectedPackage < 0 || selectedPackage >= static_cast<int>(packages.size()))
            return;

        const auto package = packages[static_cast<size_t>(selectedPackage)];

        if (!package.isSupported())
        {
            juce::AlertWindow::showMessageBoxAsync(
                juce::MessageBoxIconType::InfoIcon, "Not supported in Tandem",
                "Only Lua ReaScript packages can run in Tandem. JSFX effects, themes, "
                "EEL2/Python scripts and compiled REAPER extensions (such as SWS) are not "
                "supported.");
            return;
        }

        juce::String error;

        if (!library.installPackage(package, error))
        {
            lastError = error;
            owner.repaint();
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                                   "Install failed", error);
            return;
        }

        lastError.clear();
        rescan();
        notice = "Installed " + package.name + ". Open SCRIPTS to run it.";
        owner.repaint();
    }

    void openFolder()
    {
        auto folder = view == View::scripts ? library.scriptsFolder() : library.addonsFolder();
        folder.createDirectory();
        folder.revealToUser();
    }

    void handleScriptButton(int button)
    {
        if (button == 0)
            runSelected();
        else if (button == 1)
            installScriptPrompt();
        else if (button == 2)
        {
            rescan();
            owner.repaint();
        }
        else if (button == 3)
            openFolder();
    }

    void handleAddonButton(int button)
    {
        if (button == 0)
            installSelectedPackage();
        else if (button == 1)
            addRepositoryPrompt();
        else if (button == 2)
        {
            rescan();
            owner.repaint();
        }
        else if (button == 3)
            openFolder();
    }

    void mouseDown(const juce::MouseEvent& event)
    {
        const auto point = event.getPosition();

        if (scriptsViewBounds().contains(point))
        {
            view = View::scripts;
            owner.repaint();
            return;
        }

        if (addonsViewBounds().contains(point))
        {
            view = View::addons;
            owner.repaint();
            return;
        }

        if (view == View::scripts)
        {
            if (point.getY() >= 52 && point.getY() < owner.getHeight() - 48)
            {
                for (int index = 0; index < static_cast<int>(scripts.size()); ++index)
                    if (scriptRowBounds(index).contains(point))
                    {
                        selectedScript = index;
                        lastError.clear();
                        notice.clear();
                        owner.repaint();
                        return;
                    }
            }

            for (int button = 0; button < 4; ++button)
                if (buttonBounds(button).contains(point))
                {
                    handleScriptButton(button);
                    return;
                }

            return;
        }

        const auto& packages = library.getPackages();

        if (point.getY() >= 52 && point.getY() < owner.getHeight() - 48)
        {
            for (int index = 0; index < static_cast<int>(packages.size()); ++index)
                if (packageRowBounds(index).contains(point))
                {
                    selectedPackage = index;
                    lastError.clear();
                    notice.clear();
                    owner.repaint();
                    return;
                }
        }

        for (int button = 0; button < 4; ++button)
            if (buttonBounds(button).contains(point))
            {
                handleAddonButton(button);
                return;
            }
    }

    void mouseWheel(const juce::MouseWheelDetails& wheel)
    {
        const int count = view == View::scripts ? static_cast<int>(scripts.size())
                                                : static_cast<int>(library.getPackages().size());
        const int content = count * rowH;
        const int visible = juce::jmax(1, owner.getHeight() - 52);
        const float maximum = static_cast<float>(juce::jmax(0, content - visible));
        float& scroll = view == View::scripts ? scriptScroll : packageScroll;
        scroll = juce::jlimit(0.0f, maximum, scroll - wheel.deltaY * 120.0f);
        owner.repaint();
    }

    void drawConsole(juce::Graphics& g, const juce::Rectangle<int>& area,
                     const juce::String& text, juce::Colour colour) const
    {
        g.setColour(Colour::panelHigh);
        g.fillRoundedRectangle(area.toFloat(), 4.0f);
        g.setColour(Colour::lineSoft);
        g.drawRoundedRectangle(area.toFloat(), 4.0f, 1.0f);

        auto lines = juce::StringArray::fromLines(text);

        while (!lines.isEmpty() && lines[lines.size() - 1].trim().isEmpty())
            lines.remove(lines.size() - 1);

        constexpr int lineH = 12;
        const int maximumLines = juce::jmax(1, (area.getHeight() - 8) / lineH);
        const int first = juce::jmax(0, lines.size() - maximumLines);
        g.setFont(ui::mono(6.5f));
        g.setColour(colour);

        for (int index = first; index < lines.size(); ++index)
            g.drawFittedText(lines[index], area.getX() + 8,
                             area.getY() + 4 + (index - first) * lineH, area.getWidth() - 16,
                             lineH, juce::Justification::centredLeft, 1);
    }

    void drawRow(juce::Graphics& g, const juce::Rectangle<int>& row, bool selected,
                 const juce::String& title, const juce::String& subtitle,
                 const juce::String& tag, juce::Colour tagColour) const
    {
        g.setColour(selected ? Colour::panelHigh : Colour::panelRaised);
        g.fillRoundedRectangle(row.toFloat(), 4.0f);
        g.setColour(selected ? Colour::accent.withAlpha(0.5f) : Colour::lineSoft);
        g.drawRoundedRectangle(row.toFloat(), 4.0f, 1.0f);

        constexpr int badgeWidth = 64;
        g.setFont(ui::sans(12.0f, true));
        g.setColour(Colour::text);
        g.drawFittedText(title, row.getX() + 12, row.getY() + 5,
                         row.getWidth() - 24 - badgeWidth - 4, 16,
                         juce::Justification::centredLeft, 1);
        g.setFont(ui::mono(6.5f));
        g.setColour(Colour::muted);
        g.drawFittedText(subtitle, row.getX() + 12, row.getY() + 24,
                         row.getWidth() - 24 - badgeWidth - 4, 12,
                         juce::Justification::centredLeft, 1);

        const auto badge = juce::Rectangle<int>(row.getRight() - badgeWidth - 8, row.getY() + 14,
                                                badgeWidth, 14);
        ui::drawTag(g, badge.toFloat(), tag, tagColour.withAlpha(0.55f),
                    tagColour.withAlpha(0.12f), tagColour);
    }

    void paint(juce::Graphics& g) const
    {
        const int dx = detailX();
        const int dw = detailWidth();

        g.setFont(ui::mono(6.5f, true));
        g.setColour(Colour::dim);
        g.drawText("REAPER SCRIPTS & ADD-ONS", pad, 12, 280, 12, juce::Justification::centredLeft);

        const bool scriptsTab = view == View::scripts;

        for (int index = 0; index < 2; ++index)
        {
            const bool active = (index == 0) == scriptsTab;
            const auto area = index == 0 ? scriptsViewBounds() : addonsViewBounds();
            g.setColour(active ? Colour::accent.withAlpha(0.16f) : Colour::panelRaised);
            g.fillRoundedRectangle(area.toFloat(), 4.0f);
            g.setColour(active ? Colour::accent.withAlpha(0.55f) : Colour::line);
            g.drawRoundedRectangle(area.toFloat(), 4.0f, 1.0f);
            g.setFont(ui::mono(6.8f, true));
            g.setColour(active ? Colour::accent : Colour::textSoft);
            g.drawText(index == 0 ? "SCRIPTS" : "REAPACK", area, juce::Justification::centred);
        }

        g.setFont(ui::mono(6.5f, true));
        g.setColour(Colour::dim);
        g.drawText(scriptsTab ? "SCRIPTS" : "REAPACK PACKAGES", pad, 40, listWidth(), 12,
                   juce::Justification::centredLeft);

        const int listHeight = owner.getHeight() - 52;
        g.saveState();
        g.reduceClipRegion(pad, 48, listWidth() + 2, listHeight);

        if (scriptsTab)
        {
            for (int index = 0; index < static_cast<int>(scripts.size()); ++index)
            {
                const auto row = scriptRowBounds(index);

                if (row.getBottom() < 48 || row.getY() > owner.getHeight())
                    continue;

                const auto& entry = scripts[static_cast<size_t>(index)];
                juce::String subtitle = entry.author;

                if (entry.version.isNotEmpty())
                    subtitle += juce::String(subtitle.isEmpty() ? "" : "  \xc2\xb7  ")
                                + "v" + entry.version;

                if (subtitle.isEmpty())
                    subtitle = entry.fileName;

                const auto colour = entry.origin == "REAPER"  ? Colour::amber
                                    : entry.origin == "ADD-ON" ? Colour::selection
                                                               : Colour::accent;
                drawRow(g, row, index == selectedScript, entry.displayName, subtitle,
                        entry.origin, colour);
            }

            if (scripts.empty())
            {
                g.setFont(ui::sans(12.0f, true));
                g.setColour(Colour::muted);
                g.drawText("No ReaScripts found.", pad, 74, listWidth(), 18,
                           juce::Justification::centredLeft);
                g.setFont(ui::sans(11.0f));
                g.setColour(Colour::dim);
                g.drawFittedText("Press INSTALL... to add a .lua ReaScript. Tandem also scans "
                                 "REAPER's Scripts folder when it exists.",
                                 pad, 98, listWidth(), 54, juce::Justification::topLeft, 3);
            }
        }
        else
        {
            const auto& packages = library.getPackages();

            for (int index = 0; index < static_cast<int>(packages.size()); ++index)
            {
                const auto row = packageRowBounds(index);

                if (row.getBottom() < 48 || row.getY() > owner.getHeight())
                    continue;

                const auto& package = packages[static_cast<size_t>(index)];
                juce::String subtitle = package.installed ? "Installed" : "Available";

                if (package.author.isNotEmpty())
                    subtitle += "  \xc2\xb7  " + package.author;

                if (package.version.isNotEmpty())
                    subtitle += "  \xc2\xb7  " + package.version;

                drawRow(g, row, index == selectedPackage, package.name, subtitle,
                        packageTag(package), packageColour(package));
            }

            if (packages.empty())
            {
                g.setFont(ui::sans(12.0f, true));
                g.setColour(Colour::muted);
                g.drawText("No ReaPack repositories.", pad, 74, listWidth(), 18,
                           juce::Justification::centredLeft);
                g.setFont(ui::sans(11.0f));
                g.setColour(Colour::dim);
                g.drawFittedText("Press ADD REPOSITORY... and enter a ReaPack index URL or a "
                                 "local index.xml path.",
                                 pad, 98, listWidth(), 54, juce::Justification::topLeft, 3);
            }
        }

        g.restoreState();

        const auto buttons = [&](const std::array<const char*, 4>& labels)
        {
            for (int index = 0; index < 4; ++index)
            {
                const auto area = buttonBounds(index);
                const bool primary = index == 0;
                g.setColour(primary ? Colour::accent.withAlpha(0.16f) : Colour::panelRaised);
                g.fillRoundedRectangle(area.toFloat(), 4.0f);
                g.setColour(primary ? Colour::accent.withAlpha(0.55f) : Colour::line);
                g.drawRoundedRectangle(area.toFloat(), 4.0f, 1.0f);
                g.setFont(ui::mono(7.0f, true));
                g.setColour(primary ? Colour::accent : Colour::textSoft);
                g.drawText(labels[static_cast<size_t>(index)], area, juce::Justification::centred);
            }
        };

        if (scriptsTab)
        {
            g.setFont(ui::mono(6.5f, true));
            g.setColour(Colour::dim);
            g.drawText("SCRIPT", dx, 40, dw, 12, juce::Justification::centredLeft);
            buttons({ "RUN SCRIPT", "INSTALL...", "REFRESH", "OPEN FOLDER" });

            if (selectedScript < 0 || selectedScript >= static_cast<int>(scripts.size()))
                return;

            const auto& entry = scripts[static_cast<size_t>(selectedScript)];
            g.setFont(ui::sans(18.0f, true));
            g.setColour(Colour::text);
            g.drawFittedText(entry.displayName, dx, 56, dw, 24, juce::Justification::centredLeft,
                             1);

            juce::String meta = entry.origin;

            if (entry.author.isNotEmpty())
                meta += "  /  " + entry.author;

            if (entry.version.isNotEmpty())
                meta += "  /  v" + entry.version;

            g.setFont(ui::mono(6.8f));
            g.setColour(Colour::muted);
            g.drawFittedText(meta, dx, 82, dw, 12, juce::Justification::centredLeft, 1);
            g.setFont(ui::mono(6.0f));
            g.setColour(Colour::dim);
            g.drawFittedText(entry.file.getFullPathName(), dx, 96, dw, 12,
                             juce::Justification::centredLeft, 1);

            const auto output = engine.getOutput();
            const bool hasOutput = output.isNotEmpty();
            const juce::String about = entry.about.isNotEmpty()
                                           ? entry.about
                                           : "No description in this script. Header tags such as "
                                             "@description and @about add details.";
            const auto consoleArea = juce::Rectangle<int>(
                dx, 152, dw, juce::jmax(36, owner.getHeight() - 152 - 52));
            g.setFont(ui::sans(11.0f));
            g.setColour(Colour::textSoft);
            g.drawFittedText(about, dx, 112, dw, 36, juce::Justification::topLeft, 2);

            if (hasOutput)
                drawConsole(g, consoleArea, output,
                            lastError.isNotEmpty() ? Colour::danger : Colour::textSoft);
            else
                drawConsole(g, consoleArea,
                            "Run a script to see console output. Only Lua ReaScripts run in "
                            "Tandem; JSFX effects, themes, EEL2/Python scripts and compiled "
                            "REAPER extensions are not supported.",
                            Colour::dim);
        }
        else
        {
            g.setFont(ui::mono(6.5f, true));
            g.setColour(Colour::dim);
            g.drawText("PACKAGE", dx, 40, dw, 12, juce::Justification::centredLeft);
            buttons({ "INSTALL", "ADD REPOSITORY...", "REFRESH", "OPEN FOLDER" });

            const auto& packages = library.getPackages();

            if (selectedPackage < 0 || selectedPackage >= static_cast<int>(packages.size()))
                return;

            const auto& package = packages[static_cast<size_t>(selectedPackage)];
            g.setFont(ui::sans(18.0f, true));
            g.setColour(Colour::text);
            g.drawFittedText(package.name, dx, 56, dw, 24, juce::Justification::centredLeft, 1);

            juce::String meta;

            if (package.author.isNotEmpty())
                meta += package.author;

            if (package.version.isNotEmpty())
                meta += juce::String(meta.isEmpty() ? "" : "  /  ") + "v" + package.version;

            if (package.repository.isNotEmpty())
                meta += (meta.isEmpty() ? "" : "  /  ") + package.repository;

            if (package.category.isNotEmpty())
                meta += (meta.isEmpty() ? "" : "  /  ") + package.category;

            g.setFont(ui::mono(6.8f));
            g.setColour(Colour::muted);
            g.drawFittedText(meta, dx, 82, dw, 12, juce::Justification::centredLeft, 1);
            g.setFont(ui::mono(6.0f));
            g.setColour(Colour::dim);
            g.drawFittedText(package.installed ? package.installedFile.getFullPathName()
                                               : "Not installed",
                             dx, 96, dw, 12, juce::Justification::centredLeft, 1);

            juce::String body = package.description;

            if (package.changelog.isNotEmpty())
                body += (body.isEmpty() ? "" : "\n\n") + package.changelog;

            if (body.isEmpty())
                body = "No description in this package.";

            const auto consoleArea = juce::Rectangle<int>(
                dx, 152, dw, juce::jmax(36, owner.getHeight() - 152 - 52));
            g.setFont(ui::sans(11.0f));
            g.setColour(Colour::textSoft);
            g.drawFittedText(body, dx, 112, dw, consoleArea.getY() - 112 - 4,
                             juce::Justification::topLeft, 2);

            if (!package.isSupported())
                drawConsole(g, consoleArea,
                            "This " + package.type + " package cannot run in Tandem. Only Lua "
                            "ReaScript packages are supported. JSFX effects, themes, EEL2/Python "
                            "scripts and compiled REAPER extensions (such as SWS) cannot run.",
                            Colour::amber);
            else if (lastError.isNotEmpty())
                drawConsole(g, consoleArea, lastError, Colour::danger);
            else if (notice.isNotEmpty())
                drawConsole(g, consoleArea, notice, Colour::accent);
            else
                drawConsole(g, consoleArea,
                            package.installed
                                ? "Installed. Open SCRIPTS to run it."
                                : "Press INSTALL to download this Lua ReaScript. Only Lua "
                                  "ReaScript packages run in Tandem.",
                            Colour::dim);
        }
    }
};

ScriptsPanel::ScriptsPanel(Project& project, ReaScriptEngine& engine)
    : impl(std::make_unique<Impl>(*this, project, engine))
{
}

ScriptsPanel::~ScriptsPanel() = default;

void ScriptsPanel::paint(juce::Graphics& g)
{
    impl->paint(g);
}

void ScriptsPanel::mouseDown(const juce::MouseEvent& event)
{
    impl->mouseDown(event);
}

void ScriptsPanel::mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    impl->mouseWheel(wheel);
}

void ScriptsPanel::mouseMove(const juce::MouseEvent&)
{
}

void ScriptsPanel::showAddonsForSnapshot()
{
    impl->view = Impl::View::addons;
    impl->rescan();
    repaint();
}
} // namespace tandem
