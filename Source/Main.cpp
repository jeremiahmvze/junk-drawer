// Junk Drawer: window, product list, CLI. All file/network work is in Core.cpp.
#include "Core.h"
#include "JDLicense.h"
#include "JDAppearance.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <iostream>

using namespace juce;

namespace palette
{
const Colour bg { 0xff17181b }, card { 0xff222428 }, cardHover { 0xff2a2c31 }, line { 0xff33363c },
             text { 0xffeceef1 }, dim { 0xff8d929b }, accent { 0xfff5a524 }, ok { 0xff5ccf7a }, bad { 0xffff6b6b };
}

static const String liveSetupTitle ("Finish in Live");
static const String liveSetupBody (CharPointer_UTF8 ("MVZE Plugin Helper is installed. One more step in Ableton Live (needed once per Live install):\n\n"
    "1. Restart Live.\n2. Open Settings \xe2\x86\x92 Link, Tempo & MIDI.\n"
    "3. Under Control Surface, pick MVZE Plugin Helper, with Input and Output set to None."));

static void showLiveSetup()
{
    AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, liveSetupTitle, liveSetupBody);
}

// Installs id plus anything it requires. Dependencies already up to date are skipped.
static Result installWithDeps (const jd::Manifest& m, const String& id, const jd::Settings& s, const jd::Progress& progress)
{
    const auto installed = jd::loadInstalled();

    for (auto& pid : jd::installOrder (m, id))
    {
        for (auto& p : m.products)
        {
            if (p.id != pid)
                continue;

            auto it = installed.find (pid);
            if (pid != id && it != installed.end() && jd::compareVersions (it->second.version, p.version) >= 0)
                continue;

            if (p.asset.url.isEmpty())
                return Result::fail (p.name + " isn't available for this platform yet.");

            if (auto r = jd::installProduct (p, s, pid == id ? progress : jd::Progress {}); r.failed())
                return Result::fail (p.name + ": " + r.getErrorMessage());
        }
    }
    return Result::ok();
}

//==============================================================================
struct Look final : LookAndFeel_V4
{
    Look()
    {
        setColour (ResizableWindow::backgroundColourId, palette::bg);
        setColour (TextButton::buttonColourId, palette::accent);
        setColour (TextButton::textColourOffId, Colours::black);
        setColour (TextButton::textColourOnId, Colours::black);
        setColour (ScrollBar::thumbColourId, palette::line);
        setColour (TooltipWindow::backgroundColourId, palette::card);
        setColour (TooltipWindow::textColourId, palette::text);
        setColour (TooltipWindow::outlineColourId, palette::line);
    }

    void drawButtonBackground (Graphics& g, Button& b, const Colour& base, bool over, bool down) override
    {
        auto c = base;
        if (! b.isEnabled())   c = c.withMultipliedAlpha (0.35f);
        else if (down)         c = c.darker (0.15f);
        else if (over)         c = c.brighter (0.12f);

        g.setColour (c);
        g.fillRoundedRectangle (b.getLocalBounds().toFloat().reduced (0.5f), 6.0f);
    }

    Font getTextButtonFont (TextButton&, int) override { return FontOptions (13.5f, Font::bold); }
};

// Secondary buttons: outline only.
static void styleQuiet (TextButton& b)
{
    b.setColour (TextButton::buttonColourId, palette::line);
    b.setColour (TextButton::textColourOffId, palette::text);
}

//==============================================================================
struct ProductRow final : Component
{
    jd::Product product;
    String installedVersion;     // empty = not installed
    double progress = -1.0;      // >= 0 while working on this row
    TextButton action, remove { "Remove" }, liveSetup { "Live setup" };

    ProductRow()
    {
        addAndMakeVisible (action);
        addChildComponent (remove);
        styleQuiet (remove);
        addChildComponent (liveSetup);
        styleQuiet (liveSetup);
        liveSetup.onClick = [] { showLiveSetup(); };
        setRepaintsOnMouseActivity (true);
    }

    bool hasLiveSetup() const { return product.id == "mvze-plugin-helper" && isInstalled(); }
    bool isInstalled() const { return installedVersion.isNotEmpty(); }
    bool available() const   { return product.version.isNotEmpty() && product.asset.url.isNotEmpty(); }
    bool outdated() const    { return isInstalled() && available() && jd::compareVersions (installedVersion, product.version) < 0; }

    void update (bool busy)
    {
        const auto upToDate = isInstalled() && ! outdated();
        action.setButtonText (! available() && ! isInstalled() ? (product.version.isEmpty() ? "Coming soon" : "Not for this OS yet")
                              : outdated() ? "Update"
                              : upToDate   ? "Installed"
                                           : "Install");
        action.setEnabled (! busy && available() && ! upToDate);
        action.setColour (TextButton::buttonColourId, upToDate ? palette::ok.withAlpha (0.25f) : palette::accent);
        action.setColour (TextButton::textColourOffId, upToDate ? palette::ok : Colours::black);
        remove.setVisible (isInstalled());
        remove.setEnabled (! busy);
        liveSetup.setVisible (hasLiveSetup());
        resized();
        repaint();
    }

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (isMouseOverOrDragging (true) ? palette::cardHover : palette::card);
        g.fillRoundedRectangle (r, 10.0f);

        // badge: first letter on a colour derived from the id
        auto badge = Rectangle<float> (16.0f, (float) getHeight() / 2 - 20, 40, 40);
        g.setColour (Colour::fromHSV ((float) (product.id.hashCode() & 0xff) / 255.0f, 0.55f, 0.85f, 1.0f));
        g.fillRoundedRectangle (badge, 9.0f);
        g.setColour (Colours::black.withAlpha (0.8f));
        g.setFont (FontOptions (20.0f, Font::bold));
        g.drawText (product.name.substring (0, 1), badge, Justification::centred);

        auto text = getLocalBounds().withTrimmedLeft (72).withTrimmedRight (hasLiveSetup() ? 298 : 210).reduced (0, 12);
        g.setColour (palette::text);
        g.setFont (FontOptions (16.0f, Font::bold));
        g.drawText (product.name, text.removeFromTop (20), Justification::centredLeft);

        g.setColour (palette::dim);
        g.setFont (FontOptions (12.5f));
        String v;
        if (isInstalled())               v << "Installed " << installedVersion;
        if (outdated())                  v << "  \xc2\xb7  Latest " << product.version;
        if (! isInstalled() && available()) v << "Version " << product.version;
        g.setColour (outdated() ? palette::accent : palette::dim);
        g.drawText (String (CharPointer_UTF8 (v.toRawUTF8())), text.removeFromBottom (16), Justification::centredLeft);

        g.setColour (palette::dim);
        g.drawFittedText (product.blurb, text.reduced (0, 2), Justification::centredLeft, 2, 1.0f);

        if (progress >= 0.0)
        {
            auto bar = getLocalBounds().toFloat().reduced (12.0f, 0).removeFromBottom (5).withTrimmedBottom (2);
            g.setColour (palette::line);
            g.fillRoundedRectangle (bar, 1.5f);
            g.setColour (palette::accent);
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * (float) jlimit (0.0, 1.0, progress)), 1.5f);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16, 0);
        auto buttons = r.removeFromRight (190).withSizeKeepingCentre (190, 30);
        action.setBounds (buttons.removeFromRight (110));
        buttons.removeFromRight (8);
        remove.setBounds (buttons);
        liveSetup.setBounds (remove.getBounds().translated (-88, 0).withWidth (80));
    }
};

//==============================================================================
// Appearances: one look for every tool (the sweep), and per tool "follow" or its own look. Saved straight to
// appearance.json, which open plugin windows watch, so they switch while you pick.
struct AppearancePanel final : Component
{
    explicit AppearancePanel (const Array<jd::Product>& products)
    {
        addAndMakeVisible (global);
        fillLooks (global, 1);
        global.setSelectedId (lookIndex (jdappearance::global()) + 1, dontSendNotification);
        global.onChange = [this]
        {
            jdappearance::setGlobal (jdappearance::all[global.getSelectedId() - 1].id);
            for (auto* r : rows) r->refresh();
        };
        for (auto& p : products)
        {
            if (p.id == "junk-drawer") continue;
            auto* r = rows.add (new Row (p));
            addAndMakeVisible (r->box);
        }
        setSize (460, 120 + rows.size() * rowH);
    }

    void paint (Graphics& g) override
    {
        g.fillAll (palette::bg);
        auto r = getLocalBounds().reduced (24, 20);
        g.setColour (palette::text);
        g.setFont (FontOptions (13.0f, Font::bold));
        g.drawText ("All tools", r.removeFromTop (30), Justification::centredLeft);
        r.removeFromTop (14);
        g.setColour (palette::dim);
        g.setFont (FontOptions (11.5f, Font::bold));
        g.drawText ("EACH TOOL", r.removeFromTop (24), Justification::bottomLeft);
        for (auto* row : rows)
        {
            auto line = r.removeFromTop (rowH);
            g.setColour (row->adopted ? palette::text : palette::dim);
            g.setFont (FontOptions (13.0f));
            g.drawText (row->product.name + (row->adopted ? "" : "  (later)"), line.removeFromLeft (labelW).withTrimmedRight (8), Justification::centredLeft, true);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (24, 20);
        global.setBounds (r.removeFromTop (30).withTrimmedLeft (labelW));
        r.removeFromTop (38);
        for (auto* row : rows)
            row->box.setBounds (r.removeFromTop (rowH).withTrimmedLeft (labelW).reduced (0, 4));
    }

private:
    static constexpr int rowH = 36, labelW = 170;

    static int lookIndex (const String& id)
    {
        for (int i = 0; i < (int) std::size (jdappearance::all); ++i)
            if (id == jdappearance::all[i].id) return i;
        return 0;
    }
    static void fillLooks (ComboBox& b, int firstId)
    {
        for (int i = 0; i < (int) std::size (jdappearance::all); ++i)
            b.addItem (jdappearance::all[i].name, firstId + i);
    }

    // Item 1 = follow all tools, 2.. = each look.
    struct Row
    {
        jd::Product product;
        bool adopted;
        ComboBox box;

        explicit Row (const jd::Product& p) : product (p), adopted (jdappearance::isAdopted (p.id))
        {
            box.setEnabled (adopted);
            if (! adopted) box.setTooltip (product.name + " doesn't switch looks yet. Your choice will apply when it does.");
            box.onChange = [this]
            {
                const auto id = box.getSelectedId();
                jdappearance::setProduct (product.id, id <= 1 ? String (jdappearance::follow) : String (jdappearance::all[id - 2].id));
            };
            refresh();
        }

        void refresh()
        {
            box.clear (dontSendNotification);
            box.addItem ("Follow all tools (" + jdappearance::nameOf (jdappearance::global()) + ")", 1);
            fillLooks (box, 2);
            const auto choice = jdappearance::productChoice (product.id);
            box.setSelectedId (choice == jdappearance::follow ? 1 : lookIndex (choice) + 2, dontSendNotification);
        }
    };

    ComboBox global;
    OwnedArray<Row> rows;
};

static void showAppearances (Component* parent, const Array<jd::Product>& products)
{
    DialogWindow::LaunchOptions o;
    o.content.setOwned (new AppearancePanel (products));
    o.dialogTitle = "Appearance";
    o.dialogBackgroundColour = palette::bg;
    o.componentToCentreAround = parent;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.launchAsync();
}

//==============================================================================
struct MainComponent final : Component, private Timer
{
    explicit MainComponent (String manifestSource) : source (std::move (manifestSource))
    {
        settings.load();

        addAndMakeVisible (viewport);
        viewport.setViewedComponent (&list, false);
        viewport.setScrollBarsShown (true, false);

        addChildComponent (selfUpdate);
        selfUpdate.onClick = [this] { runSelfUpdate(); };

        for (auto* b : { &changeLibrary, &refresh, &help, &looks })
        {
            addAndMakeVisible (*b);
            styleQuiet (*b);
        }
        changeLibrary.onClick = [this] { chooseLibrary(); };
        refresh.onClick = [this] { fetch(); };
        help.onClick = [] { showLiveSetup(); };
        looks.onClick = [this] { showAppearances (this, manifest.products); };
        looks.setTooltip ("Pick the look of every tool, or of each one");
        refresh.setTooltip ("Check for updates");

        addChildComponent (keyField);
        addChildComponent (keyButton);
        keyField.setTextToShowWhenEmpty ("XXXXX-XXXXX-XXXXX-XXXXX-XXXXX", palette::dim);
        keyField.setColour (TextEditor::backgroundColourId, palette::card);
        keyField.setColour (TextEditor::outlineColourId, palette::line);
        keyField.setColour (TextEditor::focusedOutlineColourId, palette::accent);
        keyField.setColour (TextEditor::textColourId, palette::text);
        keyField.setIndents (10, 7);
        keyField.onReturnKey = [this] { tryKey(); };
        keyButton.onClick = [this] { tryKey(); };
        keyMessage = "Your key unlocks Locksmith, VocalSeek and Send to UVR.";
        updateKey();

        setSize (680, 600);
        fetch();
    }

    ~MainComponent() override { pool.removeAllJobs (false, 60000); }

    void paint (Graphics& g) override
    {
        g.fillAll (palette::bg);
        auto r = getLocalBounds().reduced (24, 0);

        auto header = r.removeFromTop (84).withTrimmedTop (22);
        g.setColour (palette::text);
        g.setFont (FontOptions (24.0f, Font::bold));
        g.drawText ("Jeremiah's Junk Drawer", header.removeFromTop (30), Justification::centredLeft);
        g.setColour (palette::dim);
        g.setFont (FontOptions (13.0f));
        g.drawText ("Install, update and remove plugins for Ableton Live.", header, Justification::topLeft);

        g.setColour (keyIsError ? palette::bad : unlocked ? palette::ok : palette::dim);
        g.setFont (FontOptions (12.5f));
        g.drawFittedText (keyMessage, keyMessageArea, Justification::centredLeft, 2);

        auto footer = getLocalBounds().removeFromBottom (footerHeight).reduced (24, 0);
        g.setColour (palette::line);
        g.fillRect (getLocalBounds().removeFromBottom (footerHeight).removeFromTop (1));

        auto lib = footer.removeFromTop (44).withTrimmedRight (300);
        g.setColour (palette::dim);
        g.setFont (FontOptions (11.5f, Font::bold));
        g.drawText ("ABLETON USER LIBRARY", lib.removeFromTop (26).withTrimmedTop (10), Justification::bottomLeft);
        g.setColour (palette::text);
        g.setFont (FontOptions (13.0f));
        g.drawText (settings.userLibrary.getFullPathName(), lib, Justification::centredLeft, true);

        auto statusLine = footer.removeFromTop (26);
        g.setColour (statusIsError ? palette::bad : palette::dim);
        g.setFont (FontOptions (12.5f));
        g.drawText (status, statusLine.withTrimmedRight (60), Justification::centredLeft, true);
        g.setColour (palette::dim.withAlpha (0.6f));
        g.drawText ("v" + JUCEApplication::getInstance()->getApplicationVersion(), statusLine, Justification::centredRight);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (24, 0);
        selfUpdate.setBounds (r.getRight() - 190, 30, 190, 30);
        r.removeFromTop (84);

        auto keyRow = r.removeFromTop (keyHeight).withTrimmedBottom (14);
        keyMessageArea = keyRow;
        if (! unlocked)
        {
            keyField.setBounds (keyRow.removeFromLeft (290));
            keyButton.setBounds (keyRow.removeFromLeft (100).translated (8, 0));
            keyMessageArea = keyRow.withTrimmedLeft (20);
        }

        auto footer = r.removeFromBottom (footerHeight);
        auto libButtons = footer.removeFromTop (44).removeFromRight (290).withTrimmedTop (14);
        refresh.setBounds (libButtons.removeFromRight (34));
        libButtons.removeFromRight (8);
        looks.setBounds (libButtons.removeFromLeft (92));
        libButtons.removeFromLeft (8);
        help.setBounds (libButtons.removeFromLeft (52));
        libButtons.removeFromLeft (8);
        changeLibrary.setBounds (libButtons);

        viewport.setBounds (r.withTrimmedBottom (12));
        layoutRows();
    }

private:
    static constexpr int footerHeight = 82, rowHeight = 84, gap = 10, keyHeight = 48;

    String source;
    jd::Settings settings;
    jd::Manifest manifest;
    bool busy = false, statusIsError = false;
    String status;

    bool unlocked = false, keyIsError = false;
    String keyMessage;
    Rectangle<int> keyMessageArea;
    TextEditor keyField;
    TextButton keyButton { "Enter key" };

    Component list;
    Viewport viewport;
    OwnedArray<ProductRow> rows;
    TextButton selfUpdate, changeLibrary { "Change..." }, help { "Help" }, looks { "Appearance" }, refresh { CharPointer_UTF8 ("\xe2\x86\xbb") };
    std::unique_ptr<FileChooser> chooser;
    TooltipWindow tooltips { this };
    ThreadPool pool { ThreadPoolOptions{}.withNumberOfThreads (1) };   // one job at a time; last member so it's torn down first

    static String minutes (int64 ms)
    {
        const auto secs = (ms + 999) / 1000;
        return String (secs / 60) + ":" + String (secs % 60).paddedLeft ('0', 2);
    }

    // Shows the key field, the lockout wait or "unlocked" from the license file and settings.keyLock.
    void updateKey()
    {
        unlocked = jdlicense::isUnlocked();
        const auto wait = settings.keyLock.waitMs (Time::currentTimeMillis());
        keyField.setVisible (! unlocked);
        keyButton.setVisible (! unlocked);
        keyField.setEnabled (wait == 0);
        keyButton.setEnabled (wait == 0);

        if (unlocked)
            keyMessage = CharPointer_UTF8 ("\xe2\x9c\x93 Key entered: Locksmith, VocalSeek and Send to UVR are unlocked.");
        else if (wait > 0)
            keyMessage = "Too many wrong keys. Try again in " + minutes (wait) + ".";
        keyIsError = ! unlocked && wait > 0;

        if (wait > 0) startTimer (1000);
        else          stopTimer();
        resized();
        repaint();
    }

    void timerCallback() override
    {
        if (settings.keyLock.waitMs (Time::currentTimeMillis()) == 0)
            keyMessage = "Enter your key again.";
        updateKey();
    }

    void tryKey()
    {
        const auto now = Time::currentTimeMillis();
        if (settings.keyLock.waitMs (now) > 0)
            return updateKey();

        const auto key = keyField.getText().trim().toUpperCase();
        if (key.isEmpty())
            return;

        const auto serial = jdlicense::parse (key);
        if (serial >= 0 && manifest.revoked.contains (serial))
        {
            keyMessage = "This key was revoked.";
            keyField.clear();
            updateKey();
            keyIsError = true;
            return repaint();
        }

        const bool ok = serial >= 0;
        settings.keyLock.record (ok, now);
        settings.save();

        if (ok)
        {
            const auto f = jdlicense::licenseFile();
            if (! f.getParentDirectory().createDirectory() || ! f.replaceWithText (key + "\n"))
                keyMessage = "Couldn't save the key to " + f.getFullPathName() + ".";
        }
        else if (settings.keyLock.waitMs (now) == 0)
        {
            const auto left = jd::KeyLock::maxTries - settings.keyLock.fails;
            keyMessage = "That key didn't work. " + String (left) + (left == 1 ? " try left." : " tries left.");
        }

        keyField.clear();
        updateKey();
        keyIsError = ! unlocked;
        repaint();
    }

    void setStatus (const String& s, bool error = false)
    {
        status = s;
        statusIsError = error;
        repaint();
    }

    void layoutRows()
    {
        const auto w = viewport.getMaximumVisibleWidth();
        int y = 0;
        for (auto* row : rows)
        {
            row->setBounds (0, y, w, rowHeight);
            y += rowHeight + gap;
        }
        list.setSize (w, jmax (0, y - gap));
    }

    // Rebuild rows from manifest + installed.json and refresh every button.
    void sync()
    {
        const auto installed = jd::loadInstalled();
        int updates = 0;

        for (int i = 0; i < manifest.products.size(); ++i)
        {
            if (i >= rows.size())
            {
                auto* row = rows.add (new ProductRow());
                list.addAndMakeVisible (row);
                row->action.onClick = [this, row] { install (row); };
                row->remove.onClick = [this, row] { removeRow (row); };
            }

            auto* row = rows[i];
            row->product = manifest.products.getReference (i);
            auto it = installed.find (row->product.id);
            row->installedVersion = it != installed.end() ? it->second.version : String();
            row->update (busy);
            updates += row->outdated() ? 1 : 0;
        }
        while (rows.size() > manifest.products.size())
            rows.removeLast();

        const auto& self = manifest.installer;
        selfUpdate.setVisible (self.asset.url.isNotEmpty()
                               && jd::compareVersions (self.version, JUCEApplication::getInstance()->getApplicationVersion()) > 0);
        selfUpdate.setButtonText ("Update Junk Drawer to " + self.version);
        selfUpdate.setEnabled (! busy);
        changeLibrary.setEnabled (! busy);
        refresh.setEnabled (! busy);
        layoutRows();

        if (! busy && ! statusIsError)
            setStatus (updates == 0 ? String ("Everything is up to date.")
                                    : String (updates) + (updates == 1 ? " update available." : " updates available."));
    }

    // Runs job on the worker thread; progress drives `row`'s bar. done() runs on the message thread.
    void run (const String& label, ProductRow* row, std::function<Result (const jd::Progress&)> job,
              std::function<void (Result)> done = {})
    {
        busy = true;
        setStatus (label + "...");
        if (row != nullptr)
            row->progress = 0.0;
        sync();

        SafePointer<MainComponent> self (this);
        SafePointer<ProductRow> safeRow (row);
        pool.addJob ([self, safeRow, job, done]
        {
            auto lastPercent = std::make_shared<int> (-1);
            const auto result = job ([=] (double p)
            {
                const auto percent = roundToInt (p * 100.0);
                if (std::exchange (*lastPercent, percent) == percent)
                    return;
                MessageManager::callAsync ([safeRow, p] { if (safeRow != nullptr) { safeRow->progress = p; safeRow->repaint(); } });
            });

            MessageManager::callAsync ([self, safeRow, result, done]
            {
                if (self == nullptr)
                    return;
                if (safeRow != nullptr)
                    safeRow->progress = -1.0;
                self->busy = false;
                self->statusIsError = result.failed();
                if (result.failed())
                    self->setStatus (result.getErrorMessage(), true);
                self->sync();
                if (done)
                    done (result);
            });
        });
    }

    void fetch()
    {
        auto loaded = std::make_shared<jd::Manifest>();
        statusIsError = false;
        run ("Checking for updates", nullptr,
             [loaded, src = source] (const jd::Progress&) { return jd::loadManifest (src, *loaded); },
             [this, loaded] (Result r)
             {
                 if (r.failed())
                     setStatus ("Couldn't reach the update server: " + r.getErrorMessage(), true);
                 else
                 {
                     manifest = *loaded;
                     if (jd::dropRevokedKey (manifest))
                     {
                         keyMessage = "This key was revoked.";
                         updateKey();
                         keyIsError = true;
                     }
                     sync();
                 }
             });
    }

    void install (ProductRow* row)
    {
        statusIsError = false;
        const auto id = row->product.id, name = row->product.name;
        const auto verb = row->outdated() ? "Updated " : "Installed ";
        run ((row->outdated() ? "Updating " : "Installing ") + name, row,
             [m = manifest, s = settings, id] (const jd::Progress& p) { return installWithDeps (m, id, s, p); },
             [this, id, name, verb] (Result r)
             {
                 if (r.failed())
                     return;
                 setStatus (verb + name + ".");
                 if (jd::installOrder (manifest, id).contains ("mvze-plugin-helper"))
                     showLiveSetup();
             });
    }

    void removeRow (ProductRow* row)
    {
        const auto id = row->product.id, name = row->product.name;
        AlertWindow::showOkCancelBox (MessageBoxIconType::QuestionIcon, "Remove " + name + "?",
            "This deletes the files Junk Drawer installed for " + name + ".", "Remove", "Cancel", this,
            ModalCallbackFunction::create ([this, id, name] (int ok)
            {
                if (ok == 0)
                    return;
                statusIsError = false;
                run ("Removing " + name, nullptr, [id] (const jd::Progress&) { return jd::removeProduct (id); },
                     [this, name] (Result r) { if (r.wasOk()) setStatus ("Removed " + name + "."); });
            }));
    }

    void runSelfUpdate()
    {
        statusIsError = false;
        run ("Downloading Junk Drawer " + manifest.installer.version, nullptr,
             [p = manifest.installer] (const jd::Progress& progress) { return jd::selfUpdate (p, progress); },
             [] (Result r) { if (r.wasOk()) JUCEApplication::getInstance()->systemRequestedQuit(); });
    }

    void chooseLibrary()
    {
        chooser = std::make_unique<FileChooser> ("Choose your Ableton User Library", settings.userLibrary);
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories,
            [this] (const FileChooser& fc)
            {
                if (fc.getResult() == File())
                    return;
                settings.userLibrary = fc.getResult();
                settings.save();
                setStatus ("New installs go to " + settings.userLibrary.getFullPathName() + ".");
            });
    }
};

//==============================================================================
struct JunkDrawerApp final : JUCEApplication
{
    const String getApplicationName() override       { return JUCE_APPLICATION_NAME_STRING; }
    const String getApplicationVersion() override    { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override       { return true; }   // self-update relaunches while the old copy is still quitting

    void initialise (const String&) override
    {
        const auto args = getCommandLineParameterArray();
        auto option = [&] (const char* key)
        {
            const auto i = args.indexOf (key);
            return i >= 0 && i + 1 < args.size() ? args[i + 1] : String();
        };

        auto source = option ("--manifest");
        if (source.isEmpty())
            source = jd::defaultManifestUrl;

        // Headless: --install <id> / --remove <id>. Exit code 0 = ok.
        if (args.contains ("--install") || args.contains ("--remove"))
        {
            setApplicationReturnValue (runCli (source, option ("--install"), option ("--remove")) ? 0 : 1);
            quit();
            return;
        }

        Desktop::getInstance().setDefaultLookAndFeel (&look);
        window = std::make_unique<Window> (getApplicationName(), new MainComponent (source));
    }

    void shutdown() override
    {
        window = nullptr;
        Desktop::getInstance().setDefaultLookAndFeel (nullptr);
    }

    void systemRequestedQuit() override { quit(); }
    void anotherInstanceStarted (const String&) override { if (window != nullptr) window->toFront (true); }

    static bool runCli (const String& source, const String& installId, const String& removeId)
    {
        auto report = [] (const Result& r, const String& what)
        {
            (r.wasOk() ? std::cout : std::cerr) << what << ": " << (r.wasOk() ? String ("ok") : r.getErrorMessage()) << std::endl;
            return r.wasOk();
        };

        if (removeId.isNotEmpty())
            return report (jd::removeProduct (removeId), "remove " + removeId);

        jd::Manifest m;
        if (! report (jd::loadManifest (source, m), "manifest"))
            return false;

        jd::Settings s;
        s.load();
        return report (installWithDeps (m, installId, s, {}), "install " + installId);
    }

    struct Window final : DocumentWindow
    {
        Window (const String& name, Component* content) : DocumentWindow (name, palette::bg, allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (content, true);
            setResizable (true, false);
            setResizeLimits (560, 420, 1200, 1400);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }

        void closeButtonPressed() override { JUCEApplication::getInstance()->systemRequestedQuit(); }
    };

    Look look;
    std::unique_ptr<Window> window;
};

START_JUCE_APPLICATION (JunkDrawerApp)
