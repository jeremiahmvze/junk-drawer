// Junk Drawer: window, product list, CLI. All file/network work is in Core.cpp.
#include "Core.h"
#include "JDLicense.h"
#include "JDLook.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <iostream>

using namespace juce;

namespace cb = jdlook::cereal;
namespace tg = jdlook::telemetry;

// The look the app paints with now (appearance.json, "junk-drawer"). JunkDrawerApp sets it before it swaps the
// LookAndFeel, so lookAndFeelChanged() and paint() read the new one.
static bool cereal = true;

// "ground" = the window behind everything, "card" = a product row.
struct Palette { Colour ground, groundText, groundDim, cardText, cardDim, accent, ok, bad, line; };
static Palette pal()
{
    if (cereal) return { cb::col::navy, cb::col::milk, cb::col::milk.withAlpha (0.78f), cb::col::ink, cb::col::dim,
                         cb::col::tomato, cb::col::lime, cb::col::pink, cb::col::milk.withAlpha (0.25f) };
    return { tg::col::ground, tg::col::text, tg::col::dim, tg::col::text, tg::col::dim,
             tg::col::caution, tg::col::ok, tg::col::alert, tg::col::frame };
}
static Font titleFont (float px) { return cereal ? cb::title (px) : tg::title (px); }
static Font bodyFont (float px)  { return cereal ? cb::body (px)  : tg::body (px); }
static Font labelFont (float px) { return cereal ? cb::label (px) : tg::label (px); }
static Font numFont (float px)   { return cereal ? cb::num (px)   : tg::mono (px); }

static const cb::Flavour& flavourOf (const String& id)
{
    using namespace cb::flavour;
    return id == "locksmith" ? locksmith : id == "vocalseek" ? vocalseek : id == "send-to-uvr" ? sendToUvr
         : id == "kilohearts-wrappers" ? wrappers : id == "mvze-plugin-helper" ? helper : junkDrawer;
}
static String tagOf (const String& id)
{
    return id == "locksmith" ? "Keyfinder" : id == "vocalseek" ? "Vocal phrase finder" : id == "send-to-uvr" ? "Clip to stems"
         : id == "kilohearts-wrappers" ? "Snapins in Live" : id == "mvze-plugin-helper" ? "Control surface" : "Installer";
}
// Primary (tomato / cyan) button.
static void setHot (Button& b, bool hot) { b.getProperties().set (cb::hot, hot); b.repaint(); }

static const String liveSetupTitle ("Finish in Live");
static const String liveSetupBody (CharPointer_UTF8 ("MVZE Plugin Helper is installed. One more step in Ableton Live (needed once per Live install):\n\n"
    "1. Restart Live.\n2. Open Settings > Link, Tempo & MIDI.\n"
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

// Products this platform can install that are missing or older than the manifest.
static StringArray pendingInstalls (const jd::Manifest& m)
{
    const auto installed = jd::loadInstalled();
    StringArray ids;
    for (auto& p : m.products)
    {
        auto it = installed.find (p.id);
        if (p.version.isNotEmpty() && p.asset.url.isNotEmpty()
            && (it == installed.end() || jd::compareVersions (it->second.version, p.version) < 0))
            ids.add (p.id);
    }
    return ids;
}

// Installs or updates everything pending, in manifest order. Stops at the first failure.
// onStart(name, index, count) runs on the calling thread before each product.
static Result installAll (const jd::Manifest& m, const jd::Settings& s,
                          const std::function<void (const String&, int, int)>& onStart = {})
{
    const auto ids = pendingInstalls (m);
    for (int i = 0; i < ids.size(); ++i)
    {
        if (! pendingInstalls (m).contains (ids[i]))   // already installed as an earlier product's dependency
            continue;
        if (onStart)
            for (auto& p : m.products)
                if (p.id == ids[i])
                    onStart (p.name, i, ids.size());
        if (auto r = installWithDeps (m, ids[i], s, {}); r.failed())
            return r;
    }
    return Result::ok();
}

// Removes everything Junk Drawer installed. The key stays.
static Result removeAll()
{
    for (auto& [id, entry] : jd::loadInstalled())
        if (auto r = jd::removeProduct (id); r.failed())
            return r;
    return Result::ok();
}

//==============================================================================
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
        addChildComponent (liveSetup);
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
        setHot (action, ! upToDate && action.isEnabled());
        remove.setVisible (isInstalled());
        remove.setEnabled (! busy);
        liveSetup.setVisible (hasLiveSetup());
        resized();
        repaint();
    }

    void paint (Graphics& g) override
    {
        const auto p = pal();
        const bool over = isMouseOverOrDragging (true);
        auto card = getLocalBounds().toFloat();
        auto badge = Rectangle<float> (16.0f, (float) getHeight() / 2 - 20, 40, 40);
        const auto initial = product.name.substring (0, 1);

        if (cereal)   // milk card on a hard shadow, the badge a little box in the product's flavour
        {
            card = card.reduced (1.5f).withTrimmedRight (4).withTrimmedBottom (4);
            cb::paintPanel (g, card, 14.0f, 4.0f, over ? Colours::white : cb::col::milk, 2.5f);
            badge = badge.translated (0, -2);
            cb::paintBox (g, badge, flavourOf (product.id), 9.0f, false);
            g.setColour (cb::col::ink);
            g.drawRoundedRectangle (badge, 9.0f, 2.5f);
            cb::paintPuff (g, initial, badge, 24.0f, Colours::white, Justification::centred);
        }
        else
        {
            tg::paintGlass (g, card.reduced (0.5f), over ? tg::Glass::live : tg::Glass::tile, 12.0f);
            g.setColour (tg::col::data.withAlpha (0.14f));
            g.fillRoundedRectangle (badge, 9.0f);
            g.setColour (tg::col::data.withAlpha (0.5f));
            g.drawRoundedRectangle (badge.reduced (0.5f), 9.0f, 1.0f);
            g.setColour (tg::col::data);
            g.setFont (titleFont (20.0f));
            g.drawText (initial, badge, Justification::centred);
        }

        // name, then the product's tag ("Locksmith : Keyfinder" carries it already)
        auto text = getLocalBounds().withTrimmedLeft (72).withTrimmedRight (hasLiveSetup() ? 314 : 210).reduced (0, 10).withTrimmedBottom (cereal ? 10 : 2);
        const auto name = product.name.upToFirstOccurrenceOf (" : ", false, false);
        auto nameRow = text.removeFromTop (22).toFloat();
        const auto nameFont = titleFont (cereal ? 19.0f : 16.0f);
        g.setColour (p.cardText);
        g.setFont (nameFont);
        g.drawText (name, nameRow, Justification::centredLeft, true);
        const float tagX = nameRow.getX() + GlyphArrangement::getStringWidth (nameFont, name) + 10.0f;
        if (tagX < nameRow.getRight() - 60.0f)
        {
            if (cereal)
                cb::paintTag (g, { tagX, nameRow.getCentreY() - 9.0f }, tagOf (product.id), 10.5f);
            else
            {
                g.setColour (tg::col::data);
                g.setFont (labelFont (10.0f));
                g.drawText (tagOf (product.id).toUpperCase(), nameRow.withLeft (tagX), Justification::centredLeft, true);
            }
        }

        String v;
        if (isInstalled())               v << "Installed " << installedVersion;
        if (outdated())                  v << "  \xc2\xb7  Latest " << product.version;
        if (! isInstalled() && available()) v << "Version " << product.version;
        g.setColour (outdated() ? p.accent : p.cardDim);
        g.setFont (numFont (12.0f));
        g.drawText (String (CharPointer_UTF8 (v.toRawUTF8())), text.removeFromBottom (16), Justification::centredLeft);

        g.setColour (p.cardDim);
        g.setFont (bodyFont (12.5f));
        g.drawFittedText (product.blurb, text.reduced (0, 2), Justification::centredLeft, 2, 1.0f);

        if (progress >= 0.0)
        {
            auto bar = card.reduced (14.0f, 0).removeFromBottom (cereal ? 13.0f : 5.0f).withTrimmedBottom (cereal ? 6.0f : 2.0f);
            if (cereal) cb::paintBar (g, bar, (float) progress, cb::col::berry, true);
            else        tg::paintBar (g, bar, (float) progress);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16, 0);
        auto buttons = r.removeFromRight (190).withSizeKeepingCentre (190, 30);
        action.setBounds (buttons.removeFromRight (110));
        buttons.removeFromRight (8);
        remove.setBounds (buttons);
        liveSetup.setBounds (remove.getBounds().translated (-104, 0).withWidth (96));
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
        // Junk Drawer itself first. Not themed: the helper has no window, the wrappers keep the Kilohearts look.
        jd::Product self;
        self.id = "junk-drawer";
        self.name = "Junk Drawer";
        Array<jd::Product> tools { self };
        for (auto& p : products)
            if (p.id != "junk-drawer" && p.id != "mvze-plugin-helper" && p.id != "kilohearts-wrappers") tools.add (p);
        for (auto& p : tools)
        {
            auto* r = rows.add (new Row (p));
            addAndMakeVisible (r->box);
        }
        setSize (500, 120 + rows.size() * rowH);
    }

    void paint (Graphics& g) override
    {
        const auto p = pal();
        if (cereal) cb::paintBox (g, getLocalBounds().toFloat(), cb::flavour::junkDrawer, 0.0f, false);
        else        tg::paintWindow (g, getLocalBounds().toFloat());
        auto r = getLocalBounds().reduced (24, 20);
        g.setColour (p.groundText);
        g.setFont (titleFont (16.0f));
        g.drawText ("All tools", r.removeFromTop (30), Justification::centredLeft);
        r.removeFromTop (14);
        g.setColour (p.groundDim);
        g.setFont (labelFont (11.5f));
        g.drawText ("EACH TOOL", r.removeFromTop (24), Justification::bottomLeft);
        for (auto* row : rows)
        {
            auto line = r.removeFromTop (rowH);
            g.setColour (row->adopted ? p.groundText : p.groundDim);
            g.setFont (bodyFont (14.0f));
            g.drawText (row->product.name.upToFirstOccurrenceOf (" : ", false, false) + (row->adopted ? "" : "  (later)"),
                        line.removeFromLeft (labelW).withTrimmedRight (8), Justification::centredLeft, true);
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
    static constexpr int rowH = 36, labelW = 200;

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

//==============================================================================
struct MainComponent final : Component, public MenuBarModel
{
    friend struct AuthPanel;
    friend struct LibraryPanel;
    enum Tab { authTab, libraryTab, looksTab };

    explicit MainComponent (String manifestSource) : source (std::move (manifestSource))
    {
        settings.load();

        addAndMakeVisible (viewport);
        viewport.setViewedComponent (&list, false);
        viewport.setScrollBarsShown (true, false);

        addChildComponent (selfUpdate);
        selfUpdate.onClick = [this] { runSelfUpdate(); };
        setHot (selfUpdate, true);
        addChildComponent (installAllButton);
        installAllButton.onClick = [this] { runInstallAll(); };
        installAllButton.setTooltip ("Install or update everything available for this computer");
        setHot (installAllButton, true);
        setHot (keyButton, true);

        addAndMakeVisible (settingsButton);
        settingsButton.onClick = [this]
        {
            auto m = pluginsMenu();
            m.addSeparator();
            m.addItem (idHelp, "Finish Setup in Live");
            m.showMenuAsync (PopupMenu::Options().withTargetComponent (settingsButton),
                             [this] (int id) { if (id > 0) menuItemSelected (id, 0); });
        };
       #if JUCE_MAC
        PopupMenu apple;
        apple.addItem (idSettings, "Settings...");
        MenuBarModel::setMacMainMenu (this, &apple);
       #endif

        addChildComponent (keyButton);
        keyButton.onClick = [this] { showSettings (authTab); };
        updateKey();

        setSize (720, 640);
        fetch();
    }

    ~MainComponent() override
    {
       #if JUCE_MAC
        MenuBarModel::setMacMainMenu (nullptr);
       #endif
        pool.removeAllJobs (false, 60000);
    }

    // ---- menus: the Mac menu bar and the Settings button show the same items
    enum MenuId { idCheck = 1, idInstallAll, idRemoveAll, idAuth, idLibrary, idLooks, idHelp, idSettings };

    PopupMenu pluginsMenu()
    {
        PopupMenu m;
        m.addItem (idCheck, "Check for Updates", ! busy);
        m.addItem (idInstallAll, "Install All", ! busy && ! pendingInstalls (manifest).isEmpty());
        m.addItem (idRemoveAll, "Remove All Plugins...", ! busy && ! jd::loadInstalled().empty());
        m.addSeparator();
        m.addItem (idAuth, "Authorization...");
        m.addItem (idLibrary, "Ableton User Library...");
        m.addItem (idLooks, "Appearance...");
        return m;
    }

    StringArray getMenuBarNames() override { return { "Plugins", "Help" }; }

    PopupMenu getMenuForIndex (int index, const String&) override
    {
        if (index == 0)
            return pluginsMenu();
        PopupMenu m;
        m.addItem (idHelp, "Finish Setup in Live");
        return m;
    }

    void menuItemSelected (int id, int) override
    {
        switch (id)
        {
            case idCheck:      if (! busy) fetch(); break;
            case idInstallAll: if (! busy) runInstallAll(); break;
            case idRemoveAll:  if (! busy) confirmRemoveAll(); break;
            case idAuth:
            case idSettings:   showSettings (authTab); break;
            case idLibrary:    showSettings (libraryTab); break;
            case idLooks:      showSettings (looksTab); break;
            case idHelp:       showLiveSetup(); break;
            default: break;
        }
    }

    void showSettings (int tab);   // defined after the panels

    // A key was entered or removed in Settings.
    void keyChanged() { keyIsError = false; updateKey(); }

    // The look changed (or the window was made): the field's colours and font come from the look, the backdrop is redrawn.
    void lookAndFeelChanged() override
    {
        backdrop = {};
        repaint();
    }

    void paint (Graphics& g) override
    {
        const auto p = pal();
        paintBackdrop (g);

        g.setColour (keyIsError ? p.bad : unlocked ? p.ok : p.groundDim);
        g.setFont (bodyFont (13.0f));
        g.drawFittedText (keyMessage, keyMessageArea, Justification::centredLeft, 2);

        auto footer = getLocalBounds().removeFromBottom (footerHeight).reduced (24, 0);
        auto lib = footer.removeFromTop (44);
        g.setColour (p.groundDim);
        g.setFont (labelFont (11.5f));
        g.drawText ("ABLETON USER LIBRARY", lib.removeFromTop (26).withTrimmedTop (10), Justification::bottomLeft);
        g.setColour (p.groundText);
        g.setFont (bodyFont (13.5f));
        g.drawText (settings.userLibrary.getFullPathName(), lib, Justification::centredLeft, true);

        auto statusLine = footer.removeFromTop (26);
        g.setColour (statusIsError ? p.bad : p.groundDim);
        g.setFont (bodyFont (13.0f));
        g.drawText (status, statusLine.withTrimmedRight (60), Justification::centredLeft, true);
        g.setColour (p.groundDim.withMultipliedAlpha (0.7f));
        g.setFont (numFont (12.0f));
        g.drawText ("v" + JUCEApplication::getInstance()->getApplicationVersion(), statusLine, Justification::centredRight);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (24, 0);
        auto right = r.getRight();
        settingsButton.setBounds (right - 100, 26, 100, 34);
        right -= 110;
        selfUpdate.setBounds (right - 170, 26, 170, 34);   // takes Install all's place while shown
        installAllButton.setBounds (right - 120, 26, 120, 34);
        r.removeFromTop (headerHeight);

        auto keyRow = r.removeFromTop (keyHeight).withTrimmedBottom (14);
        keyMessageArea = keyRow;
        if (! unlocked)
        {
            keyButton.setBounds (keyRow.removeFromLeft (140));
            keyMessageArea = keyRow.withTrimmedLeft (16);
        }

        r.removeFromBottom (footerHeight);

        viewport.setBounds (r.withTrimmedBottom (12));
        layoutRows();
    }

private:
    static constexpr int headerHeight = 96, footerHeight = 82, rowHeight = 94, gap = 10, keyHeight = 50;

    // The ground, the name and the footer rule only change with the size or the look: drawn once into an image at
    // the display's pixel scale (rows repaint on hover, and the ground under them with them).
    Image backdrop;
    void paintBackdrop (Graphics& g)
    {
        const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
        const int w = roundToInt ((float) getWidth() * scale), h = roundToInt ((float) getHeight() * scale);
        if (backdrop.getWidth() != w || backdrop.getHeight() != h)
        {
            backdrop = Image (Image::RGB, jmax (1, w), jmax (1, h), false);
            Graphics bg (backdrop);
            bg.addTransform (AffineTransform::scale (scale));
            const auto all = getLocalBounds().toFloat();
            const auto p = pal();
            auto header = getLocalBounds().reduced (24, 0).removeFromTop (headerHeight).withTrimmedTop (18).toFloat();
            if (cereal)
            {
                cb::paintBox (bg, all, cb::flavour::junkDrawer);
                cb::paintLid (bg, header.removeFromTop (44).withTrimmedRight (230), "Junk Drawer", "Installer", 34.0f);
            }
            else
            {
                tg::paintWindow (bg, all);
                auto top = header.removeFromTop (44);
                tg::paintWordmark (bg, { top.getX(), top.getY() + 6.0f }, 24.0f);
                bg.setColour (tg::col::data);
                bg.setFont (tg::label (11.0f));
                bg.drawText ("INSTALLER", top.withTrimmedLeft (250), Justification::centredLeft);
            }
            bg.setColour (p.groundDim);
            bg.setFont (bodyFont (13.5f));
            bg.drawText ("Install, update and remove plugins for Ableton Live.", header, Justification::centredLeft);
            bg.setColour (p.line);
            bg.fillRect (getLocalBounds().removeFromBottom (footerHeight).removeFromTop (cereal ? 2 : 1).reduced (cereal ? 14 : 0, 0));
        }
        g.drawImageTransformed (backdrop, AffineTransform::scale (1.0f / scale));
    }

    String source;
    jd::Settings settings;
    jd::Manifest manifest;
    bool busy = false, statusIsError = false;
    String status;

    bool unlocked = false, keyIsError = false;
    String keyMessage;
    Rectangle<int> keyMessageArea;
    TextButton keyButton { "Enter key..." };
    Component::SafePointer<DialogWindow> settingsWindow;

    Component list;
    Viewport viewport;
    OwnedArray<ProductRow> rows;
    TextButton selfUpdate, installAllButton { "Install all" }, settingsButton { "Settings" };
    std::unique_ptr<FileChooser> chooser;
    TooltipWindow tooltips { this };
    ThreadPool pool { ThreadPoolOptions{}.withNumberOfThreads (1) };   // one job at a time; last member so it's torn down first

    // The key line: state only. Entering or removing a key is in Settings > Authorization.
    void updateKey()
    {
        unlocked = jdlicense::isUnlocked();
        keyButton.setVisible (! unlocked);
        if (! keyIsError)
            keyMessage = unlocked ? "Key entered: Locksmith, VocalSeek and Send to UVR are unlocked."
                                  : "Enter your key to unlock Locksmith, VocalSeek and Send to UVR.";
        resized();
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
        selfUpdate.setButtonText ("Update app to " + self.version);
        selfUpdate.setEnabled (! busy);
        installAllButton.setVisible (! selfUpdate.isVisible() && pendingInstalls (manifest).size() > 1);
        installAllButton.setEnabled (! busy);
        settingsButton.setEnabled (! busy);
        menuItemsChanged();
        resized();

        if (! busy && ! statusIsError)
            setStatus (updates > 0      ? String (updates) + (updates == 1 ? " update available." : " updates available.")
                       : installed.empty() ? String ("Nothing installed yet.")
                                           : String ("Everything installed is up to date."));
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
                         keyIsError = true;
                         keyMessage = "This key was revoked.";
                         updateKey();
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

    void runInstallAll()
    {
        statusIsError = false;
        const auto withHelper = pendingInstalls (manifest).contains ("mvze-plugin-helper");
        SafePointer<MainComponent> self (this);
        run ("Installing everything", nullptr,
             [m = manifest, s = settings, self] (const jd::Progress&)
             {
                 return installAll (m, s, [self] (const String& name, int i, int n)
                 {
                     MessageManager::callAsync ([self, name, i, n]
                     {
                         if (self != nullptr)
                             self->setStatus ("Installing " + name + " (" + String (i + 1) + " of " + String (n) + ")...");
                     });
                 });
             },
             [this, withHelper] (Result r)
             {
                 if (r.failed())
                     return;
                 setStatus ("Installed everything.");
                 if (withHelper)
                     showLiveSetup();
             });
    }

    void confirmRemoveAll()
    {
        const auto n = (int) jd::loadInstalled().size();
        AlertWindow::showOkCancelBox (MessageBoxIconType::WarningIcon, "Remove all plugins?",
            "This deletes everything Junk Drawer installed (" + String (n) + (n == 1 ? " product" : " products")
                + "). Your key stays.", "Remove All", "Cancel", this,
            ModalCallbackFunction::create ([this] (int ok)
            {
                if (ok == 0)
                    return;
                statusIsError = false;
                run ("Removing everything", nullptr, [] (const jd::Progress&) { return removeAll(); },
                     [this] (Result r) { if (r.wasOk()) setStatus ("Removed all plugins."); });
            }));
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

    void chooseLibrary (std::function<void()> then = {})
    {
        chooser = std::make_unique<FileChooser> ("Choose your Ableton User Library", settings.userLibrary);
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories,
            [this, then] (const FileChooser& fc)
            {
                if (fc.getResult() == File())
                    return;
                settings.userLibrary = fc.getResult();
                settings.save();
                setStatus ("New installs go to " + settings.userLibrary.getFullPathName() + ".");
                if (then)
                    then();
            });
    }
};

//==============================================================================
// Settings window panels. They hold a SafePointer: the window can outlive a closing main window.
static Rectangle<int> paintPanel (Graphics& g, const Component& c, const String& title, const String& blurb)
{
    const auto p = pal();
    if (cereal) cb::paintBox (g, c.getLocalBounds().toFloat(), cb::flavour::junkDrawer, 0.0f, false);
    else        tg::paintWindow (g, c.getLocalBounds().toFloat());
    auto r = c.getLocalBounds().reduced (24, 20);
    g.setColour (p.groundText);
    g.setFont (titleFont (16.0f));
    g.drawText (title, r.removeFromTop (30), Justification::centredLeft);
    g.setColour (p.groundDim);
    g.setFont (bodyFont (13.0f));
    g.drawFittedText (blurb, r.removeFromTop (40), Justification::topLeft, 2);
    return r;
}

static void paintLabel (Graphics& g, Rectangle<int> r, const String& text)
{
    g.setColour (pal().groundDim);
    g.setFont (labelFont (11.5f));
    g.drawText (text, r, Justification::bottomLeft);
}

struct AuthPanel final : Component, private Timer
{
    explicit AuthPanel (MainComponent& m) : main (&m)
    {
        addAndMakeVisible (field);
        addAndMakeVisible (activate);
        addChildComponent (remove);
        field.setIndents (10, 7);
        field.onReturnKey = [this] { tryKey(); };
        activate.onClick = [this] { tryKey(); };
        remove.onClick = [this] { confirmRemove(); };
        setHot (activate, true);
        lookAndFeelChanged();
        refresh();
    }

    // Type straight away: focus the key field whenever this tab comes up.
    void visibilityChanged() override
    {
        MessageManager::callAsync ([safe = Component::SafePointer<AuthPanel> (this)]
        {
            if (safe != nullptr && safe->isShowing() && safe->field.isEnabled())
                safe->field.grabKeyboardFocus();
        });
    }
    void parentHierarchyChanged() override { visibilityChanged(); }

    void lookAndFeelChanged() override
    {
        field.setFont (numFont (14.0f));
        field.setTextToShowWhenEmpty ("XXXXX-XXXXX-XXXXX-XXXXX-XXXXX", pal().cardDim);
        field.applyColourToAllText (field.findColour (TextEditor::textColourId));
    }

    void paint (Graphics& g) override
    {
        auto r = paintPanel (g, *this, "Authorization", "Your key unlocks Locksmith, VocalSeek and Send to UVR on this computer.");
        paintLabel (g, r.removeFromTop (20), "CURRENT KEY");
        g.setColour (pal().groundText);
        g.setFont (hasKey ? numFont (15.0f) : bodyFont (14.0f));
        g.drawText (current, r.removeFromTop (30), Justification::centredLeft);
        r.removeFromTop (14);
        paintLabel (g, r.removeFromTop (20), hasKey ? "REPLACE WITH A NEW KEY" : "ENTER YOUR KEY");
        r.removeFromTop (52);
        g.setColour (isError ? pal().bad : pal().groundDim);
        g.setFont (bodyFont (13.0f));
        g.drawFittedText (message, r.removeFromTop (40), Justification::topLeft, 2);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (24, 20);
        r.removeFromTop (30 + 40 + 20 + 30 + 14 + 20 + 6);
        auto row = r.removeFromTop (40);
        field.setBounds (row.removeFromLeft (310));
        activate.setBounds (row.withTrimmedLeft (10).removeFromLeft (140));
        remove.setBounds (getLocalBounds().reduced (24, 20).removeFromBottom (34).removeFromLeft (140));
    }

private:
    Component::SafePointer<MainComponent> main;
    TextEditor field;
    TextButton activate, remove { "Remove key..." };
    bool hasKey = false, isError = false;
    String current, message;

    static String minutes (int64 ms)
    {
        const auto secs = (ms + 999) / 1000;
        return String (secs / 60) + ":" + String (secs % 60).paddedLeft ('0', 2);
    }

    void refresh()
    {
        const auto key = jdlicense::licenseFile().loadFileAsString().trim();
        hasKey = jdlicense::isValidKey (key);
        current = hasKey ? key.substring (0, 6) + "*****-*****-*****-" + key.getLastCharacters (5) : String ("No key entered.");
        activate.setButtonText (hasKey ? "Replace key" : "Activate");
        remove.setVisible (hasKey);

        const auto wait = main != nullptr ? main->settings.keyLock.waitMs (Time::currentTimeMillis()) : (int64) 0;
        field.setEnabled (wait == 0);
        activate.setEnabled (wait == 0);
        if (wait > 0)
        {
            message = "Too many wrong keys. Try again in " + minutes (wait) + ".";
            isError = true;
            startTimer (1000);
        }
        else
            stopTimer();
        repaint();
    }

    void timerCallback() override
    {
        if (main != nullptr && main->settings.keyLock.waitMs (Time::currentTimeMillis()) == 0)
        {
            message = "Enter your key again.";
            isError = false;
        }
        refresh();
    }

    void tryKey()
    {
        if (main == nullptr)
            return;
        auto& settings = main->settings;
        const auto now = Time::currentTimeMillis();
        if (settings.keyLock.waitMs (now) > 0)
            return refresh();

        const auto key = field.getText().trim().toUpperCase();
        if (key.isEmpty())
            return;
        field.clear();

        const auto serial = jdlicense::parse (key);
        if (serial >= 0 && main->manifest.revoked.contains (serial))
        {
            message = "This key was revoked.";
            isError = true;
            return refresh();
        }

        const bool ok = serial >= 0;
        settings.keyLock.record (ok, now);
        settings.save();
        isError = ! ok;

        if (ok)
        {
            const auto f = jdlicense::licenseFile();
            if (f.getParentDirectory().createDirectory() && f.replaceWithText (key + "\n"))
                message = "Key activated. Locksmith, VocalSeek and Send to UVR are unlocked.";
            else
            {
                message = "Couldn't save the key to " + f.getFullPathName() + ".";
                isError = true;
            }
            main->keyChanged();
        }
        else if (settings.keyLock.waitMs (now) == 0)
        {
            const auto left = jd::KeyLock::maxTries - settings.keyLock.fails;
            message = "That key didn't work. " + String (left) + (left == 1 ? " try left." : " tries left.");
        }
        refresh();
    }

    void confirmRemove()
    {
        AlertWindow::showOkCancelBox (MessageBoxIconType::WarningIcon, "Remove your key?",
            "Locksmith, VocalSeek and Send to UVR lock on this computer until a key is entered again.",
            "Remove Key", "Cancel", this,
            ModalCallbackFunction::create ([safe = Component::SafePointer<AuthPanel> (this)] (int ok)
            {
                if (ok == 0 || safe == nullptr)
                    return;
                jdlicense::licenseFile().deleteFile();
                safe->message = "Key removed.";
                safe->isError = false;
                if (safe->main != nullptr)
                    safe->main->keyChanged();
                safe->refresh();
            }));
    }
};

struct LibraryPanel final : Component
{
    explicit LibraryPanel (MainComponent& m) : main (&m)
    {
        addAndMakeVisible (change);
        addAndMakeVisible (help);
        change.onClick = [this]
        {
            if (main != nullptr)
                main->chooseLibrary ([safe = Component::SafePointer<LibraryPanel> (this)] { if (safe != nullptr) safe->repaint(); });
        };
        help.onClick = [] { showLiveSetup(); };
    }

    void paint (Graphics& g) override
    {
        auto r = paintPanel (g, *this, "Ableton User Library",
                             "Remote Scripts and Max for Live devices install here. Plugins (.vst3) always go to the system VST3 folder.");
        paintLabel (g, r.removeFromTop (20), "LOCATION");
        g.setColour (pal().groundText);
        g.setFont (bodyFont (14.0f));
        if (main != nullptr)
            g.drawFittedText (main->settings.userLibrary.getFullPathName(), r.removeFromTop (40), Justification::centredLeft, 2);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (24, 20);
        r.removeFromTop (30 + 40 + 20 + 40 + 10);
        auto row = r.removeFromTop (34);
        change.setBounds (row.removeFromLeft (120));
        row.removeFromLeft (10);
        help.setBounds (row.removeFromLeft (190));
    }

private:
    Component::SafePointer<MainComponent> main;
    TextButton change { "Change..." }, help { "Finish setup in Live" };
};

void MainComponent::showSettings (int tab)
{
    if (settingsWindow != nullptr)
    {
        if (auto* tabs = dynamic_cast<TabbedComponent*> (settingsWindow->getContentComponent()))
            tabs->setCurrentTabIndex (tab);
        settingsWindow->toFront (true);
        return;
    }

    auto* tabs = new TabbedComponent (TabbedButtonBar::TabsAtTop);
    const auto p = pal();
    tabs->setTabBarDepth (34);
    tabs->setOutline (0);
    tabs->getTabbedButtonBar().setColour (TabbedButtonBar::tabTextColourId, p.groundDim);
    tabs->getTabbedButtonBar().setColour (TabbedButtonBar::frontTextColourId, p.groundText);
    tabs->addTab ("Authorization", p.ground, new AuthPanel (*this), true);
    tabs->addTab ("Library", p.ground, new LibraryPanel (*this), true);
    tabs->addTab ("Appearance", p.ground, new AppearancePanel (manifest.products), true);
    tabs->setCurrentTabIndex (tab);
    tabs->setSize (560, 380);

    DialogWindow::LaunchOptions o;
    o.content.setOwned (tabs);
    o.dialogTitle = "Settings";
    o.dialogBackgroundColour = p.ground;
    o.componentToCentreAround = this;
    o.useNativeTitleBar = true;
    o.resizable = false;
    settingsWindow = o.launchAsync();
}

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

        // Headless: --install <id|all> / --remove <id|all>. Exit code 0 = ok.
        if (args.contains ("--install") || args.contains ("--remove"))
        {
            setApplicationReturnValue (runCli (source, option ("--install"), option ("--remove")) ? 0 : 1);
            quit();
            return;
        }

        applyLook (jdappearance::resolve ("junk-drawer"));
        window = std::make_unique<Window> (getApplicationName(), new MainComponent (source));
        watcher = std::make_unique<jdappearance::Watcher> ("junk-drawer", [this] (const String& id) { applyLook (id); });
    }

    void shutdown() override
    {
        watcher = nullptr;
        window = nullptr;
        Desktop::getInstance().setDefaultLookAndFeel (nullptr);
        look = nullptr;
    }

    // The new LookAndFeel goes in before the old one is dropped; Desktop tells every window, which repaint.
    void applyLook (const String& id)
    {
        if (look != nullptr && id == lookId) return;
        lookId = id;
        cereal = id != "telemetry";
        auto next = jdlook::makeLookAndFeel (id);
        Desktop::getInstance().setDefaultLookAndFeel (next.get());
        look = std::move (next);
        if (window != nullptr) window->setBackgroundColour (pal().ground);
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
            return report (removeId == "all" ? removeAll() : jd::removeProduct (removeId), "remove " + removeId);

        jd::Manifest m;
        if (! report (jd::loadManifest (source, m), "manifest"))
            return false;

        jd::Settings s;
        s.load();
        return report (installId == "all" ? installAll (m, s) : installWithDeps (m, installId, s, {}), "install " + installId);
    }

    struct Window final : DocumentWindow
    {
        Window (const String& name, Component* content) : DocumentWindow (name, pal().ground, allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (content, true);
            setResizable (true, false);
            setResizeLimits (640, 520, 1200, 1400);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }

        void closeButtonPressed() override { JUCEApplication::getInstance()->systemRequestedQuit(); }
    };

    String lookId;
    std::unique_ptr<LookAndFeel_V4> look;
    std::unique_ptr<Window> window;
    std::unique_ptr<jdappearance::Watcher> watcher;
};

START_JUCE_APPLICATION (JunkDrawerApp)
