// Jeremiah's Junk Drawer looks. Each appearance (see JDAppearance.h) has its own namespace here:
//   jdlook::cereal     "Cereal Box" (default): shiny cardboard boxes in each product's flavour colour, milk panels,
//                      thick ink outlines, hard offset shadows. Lilita One + Nunito.
//   jdlook::telemetry  "Telemetry Glass": dark flight-deck glass, cyan data, corner brackets, soft glows.
//                      Chakra Petch + JetBrains Mono.
// This file is identical in every product: change it in one, copy it to all, together with JDAppearance.h and the
// JDLookFonts/ folder. To add a look: a new namespace below, a case in makeLookAndFeel(), an entry in JDAppearance.h.
//
// Setup in each product's CMakeLists.txt (all fonts of every look, about 800 KB):
//   juce_add_binary_data (JDLookFonts HEADER_NAME JDLookFonts.h NAMESPACE JDLookFonts
//       SOURCES Source/JDLookFonts/LilitaOne-Regular.ttf Source/JDLookFonts/Nunito-Variable.ttf
//               Source/JDLookFonts/ChakraPetch-Regular.ttf Source/JDLookFonts/ChakraPetch-SemiBold.ttf
//               Source/JDLookFonts/ChakraPetch-Bold.ttf Source/JDLookFonts/JetBrainsMono-SemiBold.ttf)
//   target_link_libraries (<target> PRIVATE JDLookFonts)
// Use: hold a std::unique_ptr<juce::LookAndFeel_V4> from jdlook::makeLookAndFeel (jdappearance::resolve ("<id>")) in the
// editor, before every child; setLookAndFeel (it.get()) in the constructor and setLookAndFeel (nullptr) in the destructor.
// A jdappearance::Watcher tells the editor when the choice changes: make the new one, setLookAndFeel it, then drop the
// old one, throw away cached backdrops and repaint. Paint code picks its helpers from the look's namespace.
// Fonts are SIL OFL 1.1 (licences in JDLookFonts/), each typeface is only loaded the first time its look is used.
// Ships no names or paths.
// JUCE only remaps plain FontOptions (16.0f) fonts through the *default* look and feel, so custom paint code should
// call the look's own title/label/body/num/mono itself; the controls already do.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "JDLookFonts.h"
#include "JDAppearance.h"

namespace jdlook
{
//==============================================================================
// Cereal Box: every product is a cereal box. The window is shiny cardboard in the product's flavour colour, panels are
// matte milk-white paper with thick ink outlines and hard offset shadows, the product name sits at the top in outlined
// lettering with its tag under it. Paint the window with paintBox (g, bounds, flavour::x), the name with paintLid(),
// panels with paintPanel(). Primary button: button.getProperties().set (hot, true).
// Cost: the cardboard and the panels' hard shadows are cheap but not free; a window that repaints on mouse moves should
// cache them in an Image once per size (see Locksmith's paintBackdrop).
// Lilita One (names, buttons, labels) and Nunito (body, numbers; one variable file, weights cloned from it).
// Neither font has ♯ ♭ ✓ ● → ↑ ↓ ★: write "#", and draw the symbols with paintIcon().
namespace cereal
{
using juce::Colour;

// Palette. Ink on every flavour and on milk passes WCAG AA; tomato and berry carry white text or are fills only.
namespace col
{
    inline const Colour ink    { 0xff1d1b33 };   // outlines, text: 15.8:1 on milk, 11.6:1 on yellow
    inline const Colour milk   { 0xfffff8e7 };   // panels
    inline const Colour text   { 0xff3a3552 };   // body text on milk
    inline const Colour dim    { 0xff5b5470 };   // secondary text, 6.7:1 on milk
    inline const Colour tomato { 0xffd6311f };   // hot buttons, playing, "out" (white text 4.9:1)
    inline const Colour berry  { 0xff2b59c3 };   // values, selected segment (white text 6.3:1)
    inline const Colour green  { 0xff17804a };   // ok as text on milk (4.7:1)
    inline const Colour yellow { 0xffffd23f };
    inline const Colour pink   { 0xffff8fb8 };
    inline const Colour sky    { 0xff8fd3ff };
    inline const Colour lime   { 0xffb8e986 };   // "ok" sticker fill
    inline const Colour orange { 0xffffb36b };
    inline const Colour navy   { 0xff1b1f4b };
    inline const Colour paper  { 0xffd9d2bf };   // empty/off fills on milk
}

// Each product's box colour (base + its halftone dot), as on the design canvas's shelf.
struct Flavour { Colour base, dot; bool dark = false; };
namespace flavour
{
    inline const Flavour locksmith  { col::yellow, Colour (0xffffbf1f) };
    inline const Flavour vocalseek  { col::pink,   Colour (0xfff777a6) };
    inline const Flavour sendToUvr  { col::sky,    Colour (0xff6cc2f5) };
    inline const Flavour wrappers   { col::lime,   Colour (0xff9ed468) };
    inline const Flavour helper     { col::orange, Colour (0xfff99a4a) };
    inline const Flavour junkDrawer { col::navy,   Colour (0xff2f3570), true };
}

inline const juce::Identifier hot { "jdHot" };     // TextButton property: primary (tomato) button

//==============================================================================
// Fonts
struct Fonts
{
    juce::Typeface::Ptr display, regular, bold, heavy;   // Lilita One; Nunito 600, 800, 900

    static const Fonts& get()
    {
        static const Fonts f;
        return f;
    }

private:
    Fonts()
    {
        display = juce::Typeface::createSystemTypefaceFor (JDLookFonts::LilitaOneRegular_ttf, (size_t) JDLookFonts::LilitaOneRegular_ttfSize);
        auto nunito = juce::Typeface::createSystemTypefaceFor (JDLookFonts::NunitoVariable_ttf, (size_t) JDLookFonts::NunitoVariable_ttfSize);
        // FontOptions::withVariableSetting is ignored when a typeface is given, so clone one per weight.
        auto weight = [&] (float w) { juce::FontVariableSetting s { "wght", w }; return nunito->cloneWithVariableSettings ({ &s, 1 }); };
        regular = weight (600.0f);
        bold    = weight (800.0f);
        heavy   = weight (900.0f);
    }
};

// Sizes are CSS-like px (em size), matching the design canvas.
inline juce::Font font (juce::Typeface::Ptr t, float px, float tracking = 0.0f)
{
    return juce::Font (juce::FontOptions (t).withPointHeight (px).withKerningFactor (tracking));
}
inline juce::Font title (float px = 20.0f) { return font (Fonts::get().display, px, 0.01f); }
inline juce::Font label (float px = 12.0f) { return font (Fonts::get().display, px, 0.06f); }   // use with UPPERCASE text
inline juce::Font body  (float px = 14.0f) { return font (Fonts::get().regular, px); }
inline juce::Font num   (float px = 13.0f) { return font (Fonts::get().bold,    px); }

//==============================================================================
// Textures (made once, tiled)

// Light paper grain: dark and light speckles, about 6% strong.
inline const juce::Image& grainTile()
{
    static const juce::Image img = []
    {
        juce::Image im (juce::Image::ARGB, 128, 128, true);
        juce::Random r (7);
        for (int y = 0; y < 128; ++y)
            for (int x = 0; x < 128; ++x)
            {
                const float n = r.nextFloat();
                if (n > 0.62f)      im.setPixelAt (x, y, col::ink.withAlpha ((n - 0.62f) * 0.22f));
                else if (n < 0.18f) im.setPixelAt (x, y, juce::Colours::white.withAlpha ((0.18f - n) * 0.45f));
            }
        return im;
    }();
    return img;
}

// Cardboard fibre: faint horizontal streaks.
inline const juce::Image& fibreTile()
{
    static const juce::Image img = []
    {
        juce::Image im (juce::Image::ARGB, 256, 256, true);
        juce::Graphics g (im);
        juce::Random r (11);
        for (int i = 0; i < 160; ++i)
        {
            const float x = r.nextFloat() * 256.0f, y = r.nextFloat() * 256.0f, len = 20.0f + r.nextFloat() * 110.0f;
            g.setColour (i % 3 == 0 ? juce::Colours::white.withAlpha (0.10f) : Colour (0xff5a3d1a).withAlpha (0.05f + r.nextFloat() * 0.04f));
            g.fillRect (x, y, len, 1.0f);
            if (x + len > 256.0f) g.fillRect (x - 256.0f, y, len, 1.0f);   // wrap so the tile has no seam
        }
        return im;
    }();
    return img;
}

inline void fillTiled (juce::Graphics& g, const juce::Path& shape, const juce::Image& tile)
{
    g.setTiledImageFill (tile, 0, 0, 1.0f);
    g.fillPath (shape);
}

//==============================================================================
// Symbols the fonts lack: drawn as shapes in `r` (square-ish).
enum class Icon { tick, dot, arrowRight, arrowUp, arrowDown, star };

inline void paintIcon (juce::Graphics& g, Icon icon, juce::Rectangle<float> r, Colour c)
{
    r = r.withSizeKeepingCentre (juce::jmin (r.getWidth(), r.getHeight()), juce::jmin (r.getWidth(), r.getHeight()));
    const float s = r.getWidth(), x = r.getX(), y = r.getY();
    const juce::PathStrokeType stroke (juce::jmax (1.5f, s * 0.16f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    juce::Path p;
    g.setColour (c);
    switch (icon)
    {
        case Icon::tick:
            p.startNewSubPath (x + s * 0.18f, y + s * 0.52f); p.lineTo (x + s * 0.42f, y + s * 0.76f); p.lineTo (x + s * 0.84f, y + s * 0.26f);
            g.strokePath (p, stroke);
            return;
        case Icon::dot:
            g.fillEllipse (r.reduced (s * 0.22f));
            return;
        case Icon::star:
            p.addStar (r.getCentre(), 5, s * 0.22f, s * 0.5f, 0.0f);
            g.fillPath (p);
            return;
        case Icon::arrowRight: case Icon::arrowUp: case Icon::arrowDown:
            p.startNewSubPath (x + s * 0.15f, y + s * 0.5f); p.lineTo (x + s * 0.85f, y + s * 0.5f);
            p.startNewSubPath (x + s * 0.55f, y + s * 0.22f); p.lineTo (x + s * 0.85f, y + s * 0.5f); p.lineTo (x + s * 0.55f, y + s * 0.78f);
            if (icon != Icon::arrowRight)
                p.applyTransform (juce::AffineTransform::rotation (icon == Icon::arrowUp ? -juce::MathConstants<float>::halfPi
                                                                                         : juce::MathConstants<float>::halfPi,
                                                                   r.getCentreX(), r.getCentreY()));
            g.strokePath (p, stroke);
            return;
    }
}

//==============================================================================
// Painting helpers

// Shiny cardboard: flavour colour, halftone dots, fibre, grain, two soft diagonal shines and a top light.
// With frame = true (a whole window) it gets an ink border and the flap crease near the top.
inline void paintBox (juce::Graphics& g, juce::Rectangle<float> r, const Flavour& f, float radius = 0.0f, bool frame = true)
{
    juce::Path shape;
    shape.addRoundedRectangle (r, radius);
    g.setColour (f.base);
    g.fillPath (shape);

    juce::Image dotTile (juce::Image::ARGB, 14, 14, true);
    {
        juce::Graphics dg (dotTile);
        dg.setColour (f.dot);
        dg.fillEllipse (5.0f, 5.0f, 4.0f, 4.0f);
    }
    fillTiled (g, shape, dotTile);
    fillTiled (g, shape, fibreTile());
    fillTiled (g, shape, grainTile());

    // shine: two diagonal bands, then light from the top and a little shade at the bottom
    juce::ColourGradient shine (juce::Colours::white.withAlpha (0.0f), r.getTopLeft(),
                                juce::Colours::white.withAlpha (0.0f), r.getBottomRight(), false);
    shine.addColour (0.20, juce::Colours::white.withAlpha (0.0f));
    shine.addColour (0.31, juce::Colours::white.withAlpha (f.dark ? 0.12f : 0.30f));
    shine.addColour (0.40, juce::Colours::white.withAlpha (f.dark ? 0.03f : 0.07f));
    shine.addColour (0.48, juce::Colours::white.withAlpha (0.0f));
    shine.addColour (0.72, juce::Colours::white.withAlpha (0.0f));
    shine.addColour (0.78, juce::Colours::white.withAlpha (f.dark ? 0.06f : 0.14f));
    shine.addColour (0.85, juce::Colours::white.withAlpha (0.0f));
    g.setGradientFill (shine);
    g.fillPath (shape);
    juce::ColourGradient light (juce::Colours::white.withAlpha (0.16f), 0, r.getY(), col::ink.withAlpha (0.08f), 0, r.getBottom(), false);
    light.addColour (0.35, juce::Colours::white.withAlpha (0.0f));
    light.addColour (0.70, col::ink.withAlpha (0.0f));
    g.setGradientFill (light);
    g.fillPath (shape);

    if (frame)
    {
        g.setColour (col::ink.withAlpha (0.22f));                               // the top flap's crease
        g.fillRect (r.getX() + 4.0f, r.getY() + 12.0f, r.getWidth() - 8.0f, 2.0f);
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.fillRect (r.getX() + 4.0f, r.getY() + 14.0f, r.getWidth() - 8.0f, 1.0f);
        g.setColour (col::ink);
        g.strokePath (shape, juce::PathStrokeType (8.0f));                     // half of it is clipped by the window edge
    }
}

// A matte milk panel: hard ink shadow, paper grain, thick ink line.
inline void paintPanel (juce::Graphics& g, juce::Rectangle<float> r, float radius = 16.0f, float shadow = 6.0f,
                        Colour fill = col::milk, float line = 3.0f)
{
    juce::Path shape;
    shape.addRoundedRectangle (r, radius);
    if (shadow > 0.0f)
    {
        g.setColour (col::ink);
        g.fillPath (shape, juce::AffineTransform::translation (shadow, shadow));
    }
    g.setColour (fill);
    g.fillPath (shape);
    fillTiled (g, shape, grainTile());
    g.setColour (col::ink);
    g.strokePath (shape, juce::PathStrokeType (line));
}

// Outlined lettering: white (or `fill`) with an ink outline and a hard ink drop. For names and the big key.
inline void paintPuff (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> r, float px, Colour fill = juce::Colours::white,
                       juce::Justification j = juce::Justification::centredLeft, float outline = 0.0f, float drop = 0.0f)
{
    const float fit = r.getWidth() * 0.9f, natural = juce::GlyphArrangement::getStringWidth (title (px), text);
    if (natural > fit && natural > 0.0f) px *= fit / natural;   // long text shrinks instead of squashing
    if (outline <= 0.0f) outline = juce::jmax (2.0f, px * 0.06f);
    if (drop <= 0.0f)    drop    = juce::jmax (2.0f, px * 0.08f);
    juce::GlyphArrangement ga;
    ga.addFittedText (title (px), text, r.getX() + outline, r.getY(), r.getWidth() - outline * 2.0f - drop, r.getHeight() - drop, j, 1, 1.0f);
    juce::Path letters, edge;
    ga.createPath (letters);
    juce::PathStrokeType (outline * 2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (edge, letters);
    g.setColour (col::ink);
    g.fillPath (edge, juce::AffineTransform::translation (drop, drop));
    g.fillPath (letters, juce::AffineTransform::translation (drop, drop));
    g.fillPath (edge);
    g.setColour (fill);
    g.fillPath (letters);
}

// The product's tag ("KEYFINDER"): an ink pill with yellow caps. Returns its bounds.
inline juce::Rectangle<float> paintTag (juce::Graphics& g, juce::Point<float> topLeft, const juce::String& text, float px = 13.0f)
{
    const auto f = label (px);
    const auto t = text.toUpperCase();
    auto r = juce::Rectangle<float> (topLeft.x, topLeft.y, juce::GlyphArrangement::getStringWidth (f, t) + px * 1.8f, px * 1.75f);
    g.setColour (juce::Colours::white.withAlpha (0.5f));
    g.fillRoundedRectangle (r.translated (2.0f, 2.0f), r.getHeight() * 0.5f);
    g.setColour (col::ink);
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    g.setColour (col::yellow);
    g.setFont (f);
    g.drawText (t, r.translated (0, 0.5f), juce::Justification::centred);
    return r;
}

// The top of every window: product name in outlined lettering, its tag beside it (inline) or under it.
// Returns the area the name + tag used.
inline juce::Rectangle<float> paintLid (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& name, const juce::String& tag,
                                        float px = 34.0f, bool tagBelow = false)
{
    const float w = juce::GlyphArrangement::getStringWidth (title (px), name) + px * 0.25f;
    auto nameR = r.withWidth (juce::jmin (r.getWidth(), w)).withHeight (px * 1.15f);
    paintPuff (g, name, nameR, px);
    const auto at = tagBelow ? juce::Point<float> (r.getX() + 2.0f, nameR.getBottom() + 4.0f)
                             : juce::Point<float> (nameR.getRight() + 10.0f, nameR.getCentreY() - px * 0.32f);
    auto tagR = paintTag (g, at, tag, juce::jlimit (11.0f, 14.0f, px * 0.38f));
    return nameR.getUnion (tagR);
}

// A status sticker: tilted outlined pill with caps text ("IN KEY", "UPDATE"), optionally an icon before the text.
// angle in degrees. Use stickerWidth() for r's width.
inline float stickerWidth (const juce::String& text, float px = 12.0f, bool withIcon = false)
{
    return juce::GlyphArrangement::getStringWidth (label (px), text.toUpperCase()) + px * (withIcon ? 3.4f : 2.0f);
}

inline juce::Rectangle<float> paintSticker (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& text, Colour fill,
                                            Colour textColour = col::ink, float angle = -3.0f, float px = 12.0f,
                                            const Icon* icon = nullptr, Colour iconColour = col::ink)
{
    juce::Graphics::ScopedSaveState s (g);
    g.addTransform (juce::AffineTransform::rotation (juce::degreesToRadians (angle), r.getCentreX(), r.getCentreY()));
    const float rad = r.getHeight() * 0.5f;
    g.setColour (fill);
    g.fillRoundedRectangle (r, rad);
    g.setColour (col::ink);
    g.drawRoundedRectangle (r, rad, 2.5f);
    auto inner = r.reduced (px * 0.8f, 0);
    if (icon != nullptr)
        paintIcon (g, *icon, inner.removeFromLeft (px * 1.3f).withSizeKeepingCentre (px * 1.2f, px * 1.2f), iconColour);
    g.setColour (textColour);
    g.setFont (label (px));
    g.drawText (text.toUpperCase(), inner.translated (0, 0.5f), juce::Justification::centred);
    return r;
}

// A starburst ("NEW!"): 24 points, ink rim, `fill` inside, up to 3 lines of text.
inline void paintBurst (juce::Graphics& g, juce::Point<float> centre, float radius, Colour fill, const juce::String& text,
                        Colour textColour = col::ink, float angleDeg = 12.0f)
{
    juce::Path p;
    p.addStar (centre, 24, radius * 0.8f, radius, juce::degreesToRadians (angleDeg));
    g.setColour (col::ink);
    g.fillPath (p);
    p.clear();
    p.addStar (centre, 24, radius * 0.8f - 4.0f, radius - 4.5f, juce::degreesToRadians (angleDeg));
    g.setColour (fill);
    g.fillPath (p);
    juce::Graphics::ScopedSaveState s (g);
    g.addTransform (juce::AffineTransform::rotation (juce::degreesToRadians (angleDeg), centre.x, centre.y));
    g.setColour (textColour);
    g.setFont (title (radius * 0.3f));
    g.drawFittedText (text, juce::Rectangle<float> (radius * 1.3f, radius * 1.2f).withCentre (centre).toNearestInt(),
                      juce::Justification::centred, 3, 1.0f);
}

// "01  THIS CLIP": a tomato index pill and ink caps label, as on every panel. Returns the right edge used.
inline float paintPanelLabel (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& index, const juce::String& text)
{
    const auto f = label (13.0f);
    float x = r.getX();
    if (index.isNotEmpty())
    {
        const auto fi = label (11.0f);
        auto pill = juce::Rectangle<float> (x, r.getCentreY() - 9.0f, juce::GlyphArrangement::getStringWidth (fi, index) + 16.0f, 18.0f);
        g.setColour (col::tomato);
        g.fillRoundedRectangle (pill, 9.0f);
        g.setColour (col::ink);
        g.drawRoundedRectangle (pill, 9.0f, 2.0f);
        g.setColour (juce::Colours::white);
        g.setFont (fi);
        g.drawText (index, pill.translated (0, 0.5f), juce::Justification::centred);
        x = pill.getRight() + 8.0f;
    }
    g.setColour (col::ink);
    g.setFont (f);
    const auto t = text.toUpperCase();
    g.drawText (t, r.withLeft (x), juce::Justification::centredLeft);
    return x + juce::GlyphArrangement::getStringWidth (f, t);
}

// A bar: white track with an ink line, filled from the left with an ink edge (fit scores, progress).
inline void paintBar (juce::Graphics& g, juce::Rectangle<float> r, float proportion, Colour fill = col::berry, bool stripes = false)
{
    const float rad = r.getHeight() * 0.5f, line = r.getHeight() >= 10.0f ? 2.0f : 1.5f;
    juce::Path track;
    track.addRoundedRectangle (r, rad);
    g.setColour (juce::Colours::white);
    g.fillPath (track);
    auto f = r.withWidth (r.getWidth() * juce::jlimit (0.0f, 1.0f, proportion));
    if (f.getWidth() > 0.0f)
    {
        juce::Path p;
        p.addRoundedRectangle (f, rad);
        g.setColour (fill);
        g.fillPath (p);
        if (stripes)   // moving work: diagonal stripes
        {
            juce::Graphics::ScopedSaveState s (g);
            g.reduceClipRegion (p);
            g.setColour (juce::Colours::white.withAlpha (0.16f));
            for (float x = f.getX() - r.getHeight(); x < f.getRight(); x += 20.0f)
            {
                juce::Path band;
                band.addQuadrilateral (x, f.getBottom(), x + 10.0f, f.getBottom(), x + 10.0f + f.getHeight(), f.getY(), x + f.getHeight(), f.getY());
                g.fillPath (band);
            }
        }
        if (proportion < 1.0f)
        {
            g.setColour (col::ink);
            g.fillRect (f.getRight() - line * 0.5f, r.getY(), line, r.getHeight());
        }
    }
    g.setColour (col::ink);
    g.strokePath (track, juce::PathStrokeType (line));
}

// A cereal O: a ring in `c` with an ink edge (knob caps, chord bits, tick boxes).
inline void paintO (juce::Graphics& g, juce::Point<float> centre, float radius, Colour c, float hole = 0.32f)
{
    juce::Path ring;
    ring.addEllipse (juce::Rectangle<float> (radius * 2, radius * 2).withCentre (centre));
    ring.setUsingNonZeroWinding (false);
    ring.addEllipse (juce::Rectangle<float> (radius * 2 * hole, radius * 2 * hole).withCentre (centre));
    g.setColour (c);
    g.fillPath (ring);
    g.setColour (col::ink);
    g.strokePath (ring, juce::PathStrokeType (juce::jmax (2.0f, radius * 0.16f)));
}

// The wordmark: JUNK / DRAWER in outlined lettering, DRAWER in tomato.
inline void paintWordmark (juce::Graphics& g, juce::Point<float> at, float px)
{
    const float w = juce::GlyphArrangement::getStringWidth (title (px), "JUNK ") + px * 0.2f;
    paintPuff (g, "JUNK", { at.x, at.y, w, px * 1.2f }, px);
    paintPuff (g, "DRAWER", { at.x + w, at.y, px * 4.6f, px * 1.2f }, px, col::tomato);
}

//==============================================================================
class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel()
    {
        using namespace juce;
        const auto& f = Fonts::get();
        setDefaultSansSerifTypeface (f.regular);

        auto scheme = getLightColourScheme();
        scheme.setUIColour (ColourScheme::windowBackground, col::yellow);
        scheme.setUIColour (ColourScheme::widgetBackground, col::milk);
        scheme.setUIColour (ColourScheme::menuBackground,   col::milk);
        scheme.setUIColour (ColourScheme::outline,          col::ink);
        scheme.setUIColour (ColourScheme::defaultText,      col::ink);
        scheme.setUIColour (ColourScheme::defaultFill,      col::berry);
        scheme.setUIColour (ColourScheme::highlightedText,  Colours::white);
        scheme.setUIColour (ColourScheme::highlightedFill,  col::berry);
        scheme.setUIColour (ColourScheme::menuText,         col::ink);
        setColourScheme (scheme);

        setColour (ResizableWindow::backgroundColourId, col::yellow);
        setColour (DocumentWindow::backgroundColourId, col::yellow);
        setColour (Label::textColourId, col::ink);
        setColour (TextButton::textColourOffId, col::ink);
        setColour (TextButton::textColourOnId, Colours::white);
        setColour (ToggleButton::textColourId, col::ink);
        setColour (ComboBox::textColourId, col::ink);
        setColour (ComboBox::arrowColourId, col::ink);
        setColour (PopupMenu::backgroundColourId, col::milk);
        setColour (PopupMenu::textColourId, col::ink);
        setColour (PopupMenu::highlightedBackgroundColourId, col::yellow);
        setColour (PopupMenu::highlightedTextColourId, col::ink);
        setColour (TextEditor::backgroundColourId, col::milk);
        setColour (TextEditor::textColourId, col::ink);
        setColour (TextEditor::outlineColourId, col::ink);
        setColour (TextEditor::focusedOutlineColourId, col::berry);
        setColour (TextEditor::highlightColourId, col::yellow);
        setColour (CaretComponent::caretColourId, col::ink);
        setColour (Slider::textBoxTextColourId, col::ink);
        setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
        setColour (ListBox::backgroundColourId, Colours::transparentBlack);
        setColour (ListBox::textColourId, col::ink);
        setColour (ScrollBar::thumbColourId, col::ink);
        setColour (TooltipWindow::backgroundColourId, col::milk);
        setColour (TooltipWindow::textColourId, col::ink);
        setColour (Slider::rotarySliderFillColourId, col::tomato);
        setColour (ProgressBar::foregroundColourId, col::berry);
        setColour (ProgressBar::backgroundColourId, Colours::white);
        setColour (TableHeaderComponent::backgroundColourId, Colours::transparentBlack);
        setColour (TableHeaderComponent::textColourId, col::dim);
        setColour (TableHeaderComponent::outlineColourId, col::ink.withAlpha (0.25f));
        setColour (TableHeaderComponent::highlightColourId, col::yellow.withAlpha (0.5f));
    }

    juce::Typeface::Ptr getTypefaceForFont (const juce::Font& f) override
    {
        const auto& fonts = Fonts::get();
        if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
            return f.isBold() ? fonts.bold : fonts.regular;
        return LookAndFeel_V4::getTypefaceForFont (f);
    }

    // Buttons: outlined pills that sit on a hard ink shadow and press down onto it.
    // jdlook::hot = tomato; toggled-on (radio/segmented) = berry; off radio segments are text only.
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        const float depth = 3.0f;
        auto r = b.getLocalBounds().toFloat().reduced (1.5f).withTrimmedBottom (depth);
        const float rad = r.getHeight() * 0.5f;
        const bool isHot = (bool) b.getProperties()[hot], on = b.getToggleState();
        const float a = b.isEnabled() ? 1.0f : 0.45f;

        if (b.getRadioGroupId() != 0 && ! on)   // unselected segment: text only, a faint fill on hover
        {
            if (over) { g.setColour (col::ink.withAlpha (0.07f)); g.fillRoundedRectangle (r, rad); }
            return;
        }
        const Colour fill = on ? col::berry : isHot ? col::tomato : col::milk;
        if (! down)
        {
            g.setColour (col::ink.withMultipliedAlpha (a));
            g.fillRoundedRectangle (r.translated (0, depth), rad);
        }
        else r = r.translated (0, depth);
        g.setColour ((over && ! down ? fill.brighter (0.06f) : fill).withMultipliedAlpha (a));
        g.fillRoundedRectangle (r, rad);
        g.setColour (juce::Colours::white.withAlpha ((isHot || on ? 0.35f : 0.6f) * a));   // printed shine along the top
        g.fillRoundedRectangle (r.reduced (rad * 0.6f, 0).withHeight (2.0f).translated (0, 3.0f), 1.0f);
        g.setColour (col::ink.withMultipliedAlpha (a));
        g.drawRoundedRectangle (r, rad, 2.5f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return label (juce::jlimit (11.0f, 16.0f, (float) h * 0.42f)); }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool down) override
    {
        const bool light = (bool) b.getProperties()[hot] || b.getToggleState();
        g.setFont (getTextButtonFont (b, b.getHeight()));
        g.setColour ((light ? juce::Colours::white : col::ink).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
        g.drawText (b.getButtonText().toUpperCase(), b.getLocalBounds().withTrimmedBottom (3).translated (0, down ? 3 : 0),
                    juce::Justification::centred);
    }

    // Knob: a cereal O. Milk disc, faint track, coloured value arc, yellow centre.
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
        const float outer = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;
        const auto c = r.getCentre();
        const float line = juce::jmax (2.0f, outer * 0.12f), arcR = outer * 0.66f, sw = outer * 0.3f;
        const float a = s.isEnabled() ? 1.0f : 0.45f;
        const auto valueColour = s.findColour (juce::Slider::rotarySliderFillColourId);   // tomato unless a knob sets its own

        auto disc = juce::Rectangle<float> (outer * 2 - line, outer * 2 - line).withCentre (c);
        g.setColour (col::milk.withMultipliedAlpha (a));
        g.fillEllipse (disc);
        g.setColour (col::ink.withMultipliedAlpha (a));
        g.drawEllipse (disc, line);

        juce::Path track, value;
        track.addCentredArc (c.x, c.y, arcR, arcR, 0, a0, a1, true);
        value.addCentredArc (c.x, c.y, arcR, arcR, 0, a0, a0 + (a1 - a0) * pos, true);
        const juce::PathStrokeType st (sw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        g.setColour (col::ink.withAlpha (0.13f * a));
        g.strokePath (track, st);
        g.setColour (valueColour.withMultipliedAlpha (a));
        g.strokePath (value, st);

        auto cap = juce::Rectangle<float> (outer * 0.62f, outer * 0.62f).withCentre (c);
        g.setColour (col::yellow.withMultipliedAlpha (a));
        g.fillEllipse (cap);
        g.setColour (col::ink.withMultipliedAlpha (a));
        g.drawEllipse (cap, line * 0.8f);
    }

    // Horizontal sliders draw as a bar with a milk pill thumb; others fall back.
    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sliderPos, float minPos, float maxPos,
                           juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        if (! s.isHorizontal())
            return LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, sliderPos, minPos, maxPos, style, s);
        auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        auto track = r.withSizeKeepingCentre (r.getWidth(), 10.0f);
        paintBar (g, track, (sliderPos - (float) x) / (float) w);
        auto thumb = juce::Rectangle<float> (12.0f, 20.0f).withCentre ({ sliderPos, track.getCentreY() });
        g.setColour (col::milk);
        g.fillRoundedRectangle (thumb, 6.0f);
        g.setColour (col::ink);
        g.drawRoundedRectangle (thumb, 6.0f, 2.5f);
    }

    void drawProgressBar (juce::Graphics& g, juce::ProgressBar&, int w, int h, double progress, const juce::String& text) override
    {
        auto r = juce::Rectangle<float> ((float) w, (float) h).reduced (1.0f);
        auto bar = r.removeFromTop (juce::jmin (16.0f, r.getHeight() * 0.6f));
        paintBar (g, bar, progress >= 0.0 ? (float) progress : 0.0f, col::berry, progress > 0.0 && progress < 1.0);
        if (text.isNotEmpty() && r.getHeight() >= 10.0f)
        {
            g.setColour (col::ink);
            g.setFont (num (12.0f));
            g.drawText (text, r, juce::Justification::centredLeft);
        }
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<float> ((float) w, (float) h).reduced (1.5f).withTrimmedBottom (3.0f);
        const float rad = r.getHeight() * 0.5f;
        g.setColour (col::ink);
        g.fillRoundedRectangle (r.translated (0, 3.0f), rad);
        g.setColour (col::milk);
        g.fillRoundedRectangle (r, rad);
        g.setColour (box.hasKeyboardFocus (true) ? col::berry : col::ink);
        g.drawRoundedRectangle (r, rad, 2.5f);
        juce::Path chevron;
        const float cx = r.getRight() - rad - 2.0f, cy = r.getCentreY();
        chevron.startNewSubPath (cx - 5, cy - 2.5f); chevron.lineTo (cx, cy + 2.5f); chevron.lineTo (cx + 5, cy - 2.5f);
        g.setColour (col::ink);
        g.strokePath (chevron, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    void positionComboBoxText (juce::ComboBox& box, juce::Label& l) override
    {
        l.setBounds (box.getLocalBounds().withTrimmedBottom (4).reduced (box.getHeight() / 2, 0).withTrimmedRight (12));
        l.setFont (getComboBoxFont (box));
    }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return title (15.0f); }
    juce::Font getPopupMenuFont() override { return body (15.0f); }
    juce::Font getLabelFont (juce::Label& l) override
    {
        return l.getFont().getTypefaceName() == juce::Font::getDefaultSansSerifFontName()
                 ? (l.getFont().isBold() ? num (l.getFont().getHeight() * 0.85f) : body (l.getFont().getHeight() * 0.85f)) : l.getFont();
    }

    void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
    {
        g.fillAll (col::milk);
        g.setColour (col::ink);
        g.drawRect (0, 0, w, h, 2);
    }

    void fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor& te) override
    {
        g.setColour (te.findColour (juce::TextEditor::backgroundColourId));
        g.fillRoundedRectangle (juce::Rectangle<float> ((float) w, (float) h).reduced (1.5f), 10.0f);
    }
    void drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& te) override
    {
        const bool focus = te.hasKeyboardFocus (true) && ! te.isReadOnly();
        g.setColour (focus ? col::berry : te.findColour (juce::TextEditor::outlineColourId));
        g.drawRoundedRectangle (juce::Rectangle<float> ((float) w, (float) h).reduced (1.5f), 10.0f, focus ? 3.0f : 2.5f);
    }

    // Tick box: a round O, tomato with a white tick when on.
    void drawTickBox (juce::Graphics& g, juce::Component&, float x, float y, float w, float h, bool ticked, bool enabled, bool, bool) override
    {
        auto r = juce::Rectangle<float> (x, y, w, h).reduced (1.5f);
        r = r.withSizeKeepingCentre (juce::jmin (r.getWidth(), r.getHeight()), juce::jmin (r.getWidth(), r.getHeight()));
        const float a = enabled ? 1.0f : 0.45f;
        g.setColour ((ticked ? col::tomato : col::milk).withMultipliedAlpha (a));
        g.fillEllipse (r);
        g.setColour (col::ink.withMultipliedAlpha (a));
        g.drawEllipse (r, 2.5f);
        if (ticked)
            paintIcon (g, Icon::tick, r.reduced (r.getWidth() * 0.18f), juce::Colours::white.withMultipliedAlpha (a));
    }
    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool down) override
    {
        const float box = juce::jmin (22.0f, (float) b.getHeight() - 4.0f);
        drawTickBox (g, b, 2.0f, ((float) b.getHeight() - box) * 0.5f, box, box, b.getToggleState(), b.isEnabled(), over, down);
        g.setColour (col::ink.withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
        g.setFont (title (15.0f));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft ((int) box + 10), juce::Justification::centredLeft, 1);
    }

    void drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
                        int thumbStart, int thumbSize, bool over, bool down) override
    {
        auto thumb = vertical ? juce::Rectangle<int> (x, thumbStart, w, thumbSize) : juce::Rectangle<int> (thumbStart, y, thumbSize, h);
        auto t = thumb.toFloat().reduced (vertical ? 3.0f : 1.0f, vertical ? 1.0f : 3.0f);
        g.setColour (col::ink.withAlpha (down ? 0.6f : over ? 0.45f : 0.3f));
        g.fillRoundedRectangle (t, juce::jmin (t.getWidth(), t.getHeight()) * 0.5f);
    }

    void drawTableHeaderColumn (juce::Graphics& g, juce::TableHeaderComponent&, const juce::String& name, int, int w, int h,
                                bool over, bool, int) override
    {
        if (over) { g.setColour (col::yellow.withAlpha (0.4f)); g.fillRect (0, 0, w, h); }
        g.setColour (col::dim);
        g.setFont (label (12.0f));
        g.drawText (name.toUpperCase(), juce::Rectangle<int> (w, h).reduced (8, 0), juce::Justification::centredLeft);
    }

    juce::Rectangle<int> getTooltipBounds (const juce::String& tip, juce::Point<int> pos, juce::Rectangle<int> parent) override
    {
        return LookAndFeel_V4::getTooltipBounds (tip, pos, parent).expanded (6, 3);
    }
    void drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h) override
    {
        auto r = juce::Rectangle<float> ((float) w, (float) h).reduced (1.5f);
        g.setColour (col::milk);
        g.fillRoundedRectangle (r, 10.0f);
        g.setColour (col::ink);
        g.drawRoundedRectangle (r, 10.0f, 2.5f);
        g.setFont (body (13.0f));
        g.drawFittedText (text, r.reduced (12, 4).toNearestInt(), juce::Justification::centredLeft, 3);
    }
};
} // namespace cereal

//==============================================================================
// Telemetry Glass: navy ground with soft colour blooms, frosted glass panels with cyan corner brackets, glowing cyan
// values. Paint the window with paintWindow() and panels with paintGlass(). Primary button: hot, as above.
// Glass without blur: JUCE can't blur what is behind a component, and our windows only have soft colour blooms behind
// the panels, so a panel is a tint, a lit top edge, a specular rim and a soft shadow. Shadows and blooms cost a few
// ms: cache background + panels in an Image (see Locksmith's paintBackdropT).
// Chakra Petch has no ♯ ♭ ✓ ●: draw text containing them with mono(), which has them all.
namespace telemetry
{
using juce::Colour;

// Palette (dark). Text pairs pass WCAG AA on ground and on the lit top of a glass panel.
namespace col
{
    inline const Colour ground   { 0xff070b12 };
    inline const Colour panel    { 0xff0d1522 };   // opaque stand-in for glass (menus, tooltips)
    inline const Colour frame    { 0xff1d2a3d };
    inline const Colour tick     { 0xff2b3d55 };
    inline const Colour text     { 0xffd8ecf5 };   // 16.2:1
    inline const Colour soft     { 0xffb4c6d4 };   // secondary body text
    inline const Colour dim      { 0xff9fb3c4 };   // labels, 9.1:1 (5.7:1 on lit glass)
    inline const Colour data     { 0xff46e0ff };   // cyan: values, selection
    inline const Colour caution  { 0xffffb020 };   // amber: needs attention
    inline const Colour alert    { 0xffff5a6a };
    inline const Colour ok       { 0xff7cf5b0 };
    inline const Colour ink      { 0xff070b12 };   // text on cyan, 12.5:1
    inline const Colour bloomBlue{ 0xff3b5bff };
}

inline const juce::Identifier hot { "jdHot" };     // TextButton property: primary (cyan glass) button

//==============================================================================
// Fonts
struct Fonts
{
    juce::Typeface::Ptr regular, semibold, bold, mono;

    static const Fonts& get()
    {
        static const Fonts f;
        return f;
    }

private:
    Fonts()
    {
        auto load = [] (const char* data, int size) { return juce::Typeface::createSystemTypefaceFor (data, (size_t) size); };
        regular  = load (JDLookFonts::ChakraPetchRegular_ttf,   JDLookFonts::ChakraPetchRegular_ttfSize);
        semibold = load (JDLookFonts::ChakraPetchSemiBold_ttf,  JDLookFonts::ChakraPetchSemiBold_ttfSize);
        bold     = load (JDLookFonts::ChakraPetchBold_ttf,      JDLookFonts::ChakraPetchBold_ttfSize);
        mono     = load (JDLookFonts::JetBrainsMonoSemiBold_ttf, JDLookFonts::JetBrainsMonoSemiBold_ttfSize);
    }
};

// Sizes are CSS-like px (em size), matching the design canvas.
inline juce::Font font (juce::Typeface::Ptr t, float px, float tracking = 0.0f)
{
    return juce::Font (juce::FontOptions (t).withPointHeight (px).withKerningFactor (tracking));
}
inline juce::Font body  (float px = 14.0f) { return font (Fonts::get().regular,  px); }
inline juce::Font title (float px = 20.0f) { return font (Fonts::get().bold,     px, 0.04f); }
inline juce::Font label (float px = 11.0f) { return font (Fonts::get().semibold, px, 0.14f); }   // use with UPPERCASE text
inline juce::Font mono  (float px = 13.0f) { return font (Fonts::get().mono,     px); }

//==============================================================================
// Painting helpers

// Window ground: navy with three soft blooms that the glass picks up.
inline void paintWindow (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.fillAll (col::ground);
    auto bloom = [&] (Colour c, float alpha, float fx, float fy, float radius)
    {
        auto centre = juce::Point<float> (r.getX() + r.getWidth() * fx, r.getY() + r.getHeight() * fy);
        juce::ColourGradient grad (c.withAlpha (alpha), centre, c.withAlpha (0.0f), centre.translated (radius, 0), true);
        g.setGradientFill (grad);
        g.fillRect (r);
    };
    auto size = juce::jmax (r.getWidth(), r.getHeight());
    bloom (col::data,      0.13f, 0.18f, 0.28f, size * 0.42f);
    bloom (col::bloomBlue, 0.14f, 0.82f, 0.70f, size * 0.40f);
    bloom (col::caution,   0.06f, 0.60f, 0.05f, size * 0.28f);
}

// Cyan corner brackets that follow the rounded corners. len = how far each bracket runs along the edge.
inline void paintBrackets (juce::Graphics& g, juce::Rectangle<float> r, float radius, Colour c = col::data, float len = 16.0f)
{
    r = r.reduced (1.0f);
    radius = juce::jmin (radius, len - 2.0f);
    const auto k = 0.4477f * radius;   // bezier handle for a quarter circle
    juce::Path p;
    auto corner = [&] (juce::Point<float> a, juce::Point<float> b, juce::Point<float> c1, juce::Point<float> c2, juce::Point<float> d, juce::Point<float> e)
    {
        p.startNewSubPath (a); p.lineTo (b); p.cubicTo (c1, c2, d); p.lineTo (e);
    };
    const auto x0 = r.getX(), y0 = r.getY(), x1 = r.getRight(), y1 = r.getBottom();
    corner ({ x0, y0 + len }, { x0, y0 + radius }, { x0, y0 + k }, { x0 + k, y0 }, { x0 + radius, y0 }, { x0 + len, y0 });
    corner ({ x1 - len, y0 }, { x1 - radius, y0 }, { x1 - k, y0 }, { x1, y0 + k }, { x1, y0 + radius }, { x1, y0 + len });
    corner ({ x1, y1 - len }, { x1, y1 - radius }, { x1, y1 - k }, { x1 - k, y1 }, { x1 - radius, y1 }, { x1 - len, y1 });
    corner ({ x0 + len, y1 }, { x0 + radius, y1 }, { x0 + k, y1 }, { x0, y1 - k }, { x0, y1 - radius }, { x0, y1 - len });
    g.setColour (c);
    g.strokePath (p, juce::PathStrokeType (2.0f));
}

enum class Glass { plain, live, tile };   // live = cyan-tinted (selected/playing); tile = small card, no brackets

// A frosted glass panel: shadow, tint, top light, sheen, rim, brackets.
inline void paintGlass (juce::Graphics& g, juce::Rectangle<float> r, Glass kind = Glass::plain, float radius = 14.0f)
{
    juce::Path shape;
    shape.addRoundedRectangle (r, radius);

    if (kind != Glass::tile)
        juce::DropShadow (juce::Colours::black.withAlpha (0.45f), 28, { 0, 10 }).drawForPath (g, shape);
    if (kind == Glass::live)
        juce::DropShadow (col::data.withAlpha (0.30f), 22, {}).drawForPath (g, shape);

    // tint
    g.setColour (kind == Glass::live ? col::data.withAlpha (0.14f).overlaidWith (col::panel.withAlpha (0.35f))
                                     : col::panel.withAlpha (kind == Glass::tile ? 0.25f : 0.5f));
    g.fillPath (shape);

    // top light, then a sheen from the upper left (gradient-filled paths: no clip, which is slow in software)
    const float top = kind == Glass::live ? 0.10f : 0.05f;
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colours::white.withAlpha (top), r.getY(),
                                                       juce::Colours::white.withAlpha (0.0f), r.getY() + r.getHeight() * 0.45f));
    g.fillPath (shape);
    auto sheen = juce::Point<float> (r.getX() + r.getWidth() * 0.18f, r.getY());
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.06f), sheen,
                                             juce::Colours::white.withAlpha (0.0f), sheen.translated (r.getWidth() * 0.55f, 0), true));
    g.fillPath (shape);

    // rim: faint all round, bright along the top edge (fades out before the corners)
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.strokePath (shape, juce::PathStrokeType (1.0f));
    juce::ColourGradient edge (juce::Colours::white.withAlpha (0.0f), r.getX() + radius, r.getY(),
                               juce::Colours::white.withAlpha (0.0f), r.getRight() - radius, r.getY(), false);
    edge.addColour (0.2, juce::Colours::white.withAlpha (kind == Glass::live ? 0.40f : 0.24f));
    edge.addColour (0.8, juce::Colours::white.withAlpha (kind == Glass::live ? 0.40f : 0.24f));
    g.setGradientFill (edge);
    g.fillRect (r.withHeight (1.0f).translated (0, 0.5f).reduced (radius, 0));

    if (kind != Glass::tile)
        paintBrackets (g, r, radius);
}

// Ruler ticks every `step` px (under progress bars, header rules).
inline void paintTicks (juce::Graphics& g, juce::Rectangle<float> r, float step = 8.0f, Colour c = col::tick)
{
    g.setColour (c);
    for (float x = r.getX(); x <= r.getRight(); x += step)
        g.fillRect (x, r.getY(), 1.0f, r.getHeight());
}

// "01  THIS CLIP": cyan index + dim caps label, as on every panel.
inline void paintPanelLabel (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& index, const juce::String& text)
{
    auto f = label (11.0f);
    float x = r.getX();
    if (index.isNotEmpty())
    {
        g.setColour (col::data);
        g.setFont (f);
        g.drawText (index, r.withX (x), juce::Justification::centredLeft);
        x += juce::GlyphArrangement::getStringWidth (f, index) + 6.0f;
    }
    g.setColour (col::dim);
    g.setFont (f);
    g.drawText (text.toUpperCase(), r.withLeft (x), juce::Justification::centredLeft);
}

// Text with a soft glow (key names, the playing chord). Only for big, rarely repainted text.
inline void paintGlowText (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> r, const juce::Font& f,
                           Colour c, juce::Justification j = juce::Justification::centredLeft, float glow = 0.35f)
{
    juce::GlyphArrangement ga;
    ga.addFittedText (f, text, r.getX(), r.getY(), r.getWidth(), r.getHeight(), j, 1, 1.0f);
    juce::Path p;
    ga.createPath (p);
    juce::DropShadow (col::data.withAlpha (glow), (int) juce::jmax (6.0f, f.getHeight() * 0.4f), {}).drawForPath (g, p);
    g.setColour (c);
    g.fillPath (p);
}

// A rounded bar with a cyan fill that glows (fit scores, progress).
inline void paintBar (juce::Graphics& g, juce::Rectangle<float> r, float proportion, Colour fill = col::data)
{
    const float rad = r.getHeight() * 0.5f;
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.fillRoundedRectangle (r, rad);
    auto f = r.withWidth (r.getWidth() * juce::jlimit (0.0f, 1.0f, proportion));
    if (f.getWidth() <= 0.0f)
        return;
    juce::Path p;
    p.addRoundedRectangle (f, rad);
    if (fill == col::data)
        juce::DropShadow (col::data.withAlpha (0.35f), 8, {}).drawForPath (g, p);
    g.setColour (fill);
    g.fillPath (p);
}

// Wordmark: JUNK/DRAWER, tracked caps with a cyan slash.
inline void paintWordmark (juce::Graphics& g, juce::Point<float> at, float px)
{
    auto f = font (Fonts::get().bold, px, 0.18f);
    g.setFont (f);
    float x = at.x;
    for (auto [part, colour] : { std::pair<const char*, Colour> { "JUNK", col::text }, { "/", col::data }, { "DRAWER", col::text } })
    {
        g.setColour (colour);
        const auto w = juce::GlyphArrangement::getStringWidth (f, part);
        g.drawSingleLineText (part, (int) x, (int) (at.y + px));
        x += w;
    }
}

//==============================================================================
class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel()
    {
        using namespace juce;
        const auto& f = Fonts::get();
        setDefaultSansSerifTypeface (f.regular);

        auto scheme = getDarkColourScheme();
        scheme.setUIColour (ColourScheme::windowBackground, col::ground);
        scheme.setUIColour (ColourScheme::widgetBackground, col::panel);
        scheme.setUIColour (ColourScheme::menuBackground,   col::panel);
        scheme.setUIColour (ColourScheme::outline,          col::frame);
        scheme.setUIColour (ColourScheme::defaultText,      col::text);
        scheme.setUIColour (ColourScheme::defaultFill,      col::data);
        scheme.setUIColour (ColourScheme::highlightedText,  col::ink);
        scheme.setUIColour (ColourScheme::highlightedFill,  col::data);
        scheme.setUIColour (ColourScheme::menuText,         col::text);
        setColourScheme (scheme);

        setColour (ResizableWindow::backgroundColourId, col::ground);
        setColour (DocumentWindow::backgroundColourId, col::ground);
        setColour (Label::textColourId, col::text);
        setColour (TextButton::textColourOffId, col::text);
        setColour (TextButton::textColourOnId, col::ink);
        setColour (ComboBox::textColourId, col::text);
        setColour (ComboBox::arrowColourId, col::data);
        setColour (PopupMenu::backgroundColourId, col::panel);
        setColour (PopupMenu::highlightedBackgroundColourId, col::data.withAlpha (0.18f));
        setColour (PopupMenu::highlightedTextColourId, col::text);
        setColour (TextEditor::backgroundColourId, Colours::white.withAlpha (0.05f));
        setColour (TextEditor::textColourId, col::text);
        setColour (TextEditor::outlineColourId, Colours::white.withAlpha (0.12f));
        setColour (TextEditor::focusedOutlineColourId, col::data);
        setColour (TextEditor::highlightColourId, col::data.withAlpha (0.3f));
        setColour (CaretComponent::caretColourId, col::data);
        setColour (Slider::textBoxTextColourId, col::text);
        setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
        setColour (ListBox::backgroundColourId, Colours::transparentBlack);
        setColour (ScrollBar::thumbColourId, Colours::white.withAlpha (0.2f));
        setColour (TooltipWindow::backgroundColourId, col::panel);
        setColour (TooltipWindow::textColourId, col::text);
        setColour (ProgressBar::foregroundColourId, col::data);
        setColour (ProgressBar::backgroundColourId, Colours::white.withAlpha (0.08f));
        setColour (TableHeaderComponent::backgroundColourId, Colours::transparentBlack);
        setColour (TableHeaderComponent::textColourId, col::dim);
        setColour (TableHeaderComponent::outlineColourId, Colours::white.withAlpha (0.07f));
    }

    juce::Typeface::Ptr getTypefaceForFont (const juce::Font& f) override
    {
        const auto& fonts = Fonts::get();
        if (f.getTypefaceName() == juce::Font::getDefaultMonospacedFontName())
            return fonts.mono;
        if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
            return f.isBold() ? fonts.bold : fonts.regular;
        return LookAndFeel_V4::getTypefaceForFont (f);
    }

    // Buttons: glass pills; jdlook::hot = cyan glass; toggled-on (radio/segmented) = cyan pill, off segments are text only.
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (1.5f);
        const float rad = r.getHeight() * 0.5f;
        const bool isHot = (bool) b.getProperties()[hot] || b.getToggleState();
        const float a = b.isEnabled() ? 1.0f : 0.4f;
        if (down) r = r.translated (0, 1.0f);

        juce::Path p;
        p.addRoundedRectangle (r, rad);
        if (b.getRadioGroupId() != 0 && ! isHot)   // unselected segment: text only, a faint well on hover
        {
            if (over) { g.setColour (juce::Colours::white.withAlpha (0.06f)); g.fillPath (p); }
            return;
        }
        if (isHot)
        {
            juce::DropShadow (col::data.withAlpha ((over ? 0.5f : 0.35f) * a), 16, {}).drawForPath (g, p);
            g.setColour (col::data.withMultipliedAlpha (a));
            g.fillPath (p);
            juce::ColourGradient gloss (juce::Colours::white.withAlpha (0.55f * a), 0, r.getY(),
                                        juce::Colours::white.withAlpha (0.18f * a), 0, r.getBottom(), false);
            gloss.addColour (0.5, juce::Colours::white.withAlpha (0.08f * a));
            gloss.addColour (0.51, juce::Colours::white.withAlpha (0.0f));
            g.setGradientFill (gloss);
            g.fillPath (p);
            g.setColour (juce::Colours::white.withAlpha (0.5f * a));
        }
        else
        {
            juce::ColourGradient glass (juce::Colours::white.withAlpha ((over ? 0.22f : 0.16f) * a), 0, r.getY(),
                                        juce::Colours::white.withAlpha (0.07f * a), 0, r.getBottom(), false);
            glass.addColour (0.5, juce::Colours::white.withAlpha (0.04f * a));
            g.setGradientFill (glass);
            g.fillPath (p);
            g.setColour (juce::Colours::white.withAlpha ((over ? 0.3f : 0.18f) * a));
        }
        g.strokePath (p, juce::PathStrokeType (1.0f));
        // lit top edge
        g.setColour (juce::Colours::white.withAlpha ((isHot ? 0.8f : 0.35f) * a));
        g.fillRect (r.reduced (rad, 0).withHeight (1.0f).translated (0, 1.0f));
    }

    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return label (juce::jlimit (10.0f, 14.0f, (float) h * 0.36f)); }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool down) override
    {
        const bool isHot = (bool) b.getProperties()[hot] || b.getToggleState();
        g.setFont (getTextButtonFont (b, b.getHeight()));
        g.setColour ((isHot ? col::ink : col::text).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
        g.drawText (b.getButtonText().toUpperCase(), b.getLocalBounds().translated (0, down ? 1 : 0), juce::Justification::centred);
    }

    // Knob: a gauge. Tick ring, thin track, glowing cyan value arc, glass cap.
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
        const float outer = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;
        const auto c = r.getCentre();
        const float arcR = outer * 0.74f, capR = outer * 0.52f;
        const float a = s.isEnabled() ? 1.0f : 0.4f;

        g.setColour (col::tick.withMultipliedAlpha (a));
        for (int i = 0; i <= 24; ++i)
        {
            const float ang = a0 + (a1 - a0) * (float) i / 24.0f;
            const auto p = c.getPointOnCircumference (outer - 1.5f, ang);
            g.fillEllipse (juce::Rectangle<float> (2.0f, 2.0f).withCentre (p));
        }

        juce::Path track, value;
        track.addCentredArc (c.x, c.y, arcR, arcR, 0, a0, a1, true);
        value.addCentredArc (c.x, c.y, arcR, arcR, 0, a0, a0 + (a1 - a0) * pos, true);
        const float sw = juce::jmax (2.0f, outer * 0.09f);
        g.setColour (juce::Colours::white.withAlpha (0.08f * a));
        g.strokePath (track, juce::PathStrokeType (sw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        juce::Path stroked;
        juce::PathStrokeType (sw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (stroked, value);
        juce::DropShadow (col::data.withAlpha (0.6f * a), 6, {}).drawForPath (g, stroked);
        g.setColour (col::data.withMultipliedAlpha (a));
        g.fillPath (stroked);

        auto cap = juce::Rectangle<float> (capR * 2, capR * 2).withCentre (c);
        juce::ColourGradient glass (juce::Colours::white.withAlpha (0.45f), cap.getX() + cap.getWidth() * 0.35f, cap.getY() + cap.getHeight() * 0.2f,
                                    col::panel.withAlpha (0.8f), cap.getRight(), cap.getBottom(), true);
        glass.addColour (0.4, juce::Colour (0xff9fdcff).withAlpha (0.12f));
        g.setGradientFill (glass);
        g.fillEllipse (cap);
        g.setColour (juce::Colours::white.withAlpha (0.3f));
        g.drawEllipse (cap, 1.0f);
        // pointer
        g.setColour (col::text.withMultipliedAlpha (a));
        const float ang = a0 + (a1 - a0) * pos;
        g.drawLine (juce::Line<float> (c.getPointOnCircumference (capR * 0.35f, ang), c.getPointOnCircumference (capR * 0.85f, ang)), 2.0f);
    }

    // Horizontal sliders draw as a glowing bar with a small pill thumb; others fall back.
    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sliderPos, float minPos, float maxPos,
                           juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        if (! s.isHorizontal())
            return LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, sliderPos, minPos, maxPos, style, s);
        auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        auto track = r.withSizeKeepingCentre (r.getWidth(), 6.0f);
        paintBar (g, track, (sliderPos - (float) x) / (float) w);
        auto thumb = juce::Rectangle<float> (4.0f, 14.0f).withCentre ({ sliderPos, track.getCentreY() });
        g.setColour (col::text);
        g.fillRoundedRectangle (thumb, 2.0f);
    }

    void drawProgressBar (juce::Graphics& g, juce::ProgressBar&, int w, int h, double progress, const juce::String& text) override
    {
        auto r = juce::Rectangle<float> ((float) w, (float) h);
        auto bar = r.removeFromTop (juce::jmin (6.0f, r.getHeight() * 0.5f));
        paintBar (g, bar, progress >= 0.0 ? (float) progress : 0.0f);
        paintTicks (g, r.removeFromTop (4.0f).translated (0, 2.0f));
        if (text.isNotEmpty() && r.getHeight() >= 10.0f)
        {
            g.setColour (col::data);
            g.setFont (mono (11.0f));
            g.drawText (text, r, juce::Justification::centredRight);
        }
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<float> ((float) w, (float) h).reduced (1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (box.hasKeyboardFocus (true) ? col::data : juce::Colours::white.withAlpha (0.14f));
        g.drawRoundedRectangle (r, 8.0f, 1.0f);
        juce::Path chevron;
        const float cx = r.getRight() - 14.0f, cy = r.getCentreY();
        chevron.startNewSubPath (cx - 4, cy - 2); chevron.lineTo (cx, cy + 2); chevron.lineTo (cx + 4, cy - 2);
        g.setColour (col::data);
        g.strokePath (chevron, juce::PathStrokeType (1.5f));
    }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return body (14.0f); }
    juce::Font getPopupMenuFont() override { return body (14.0f); }
    juce::Font getLabelFont (juce::Label& l) override
    {
        return l.getFont().getTypefaceName() == juce::Font::getDefaultSansSerifFontName() && ! l.getFont().isBold()
                 ? body (l.getFont().getHeight() * 0.85f) : l.getFont();
    }

    void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
    {
        g.fillAll (col::panel);
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.drawRect (0, 0, w, h);
    }

    void fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor& te) override
    {
        g.setColour (te.findColour (juce::TextEditor::backgroundColourId));
        g.fillRoundedRectangle (juce::Rectangle<float> ((float) w, (float) h).reduced (0.5f), 8.0f);
    }
    void drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& te) override
    {
        const bool focus = te.hasKeyboardFocus (true) && ! te.isReadOnly();
        g.setColour (focus ? col::data : te.findColour (juce::TextEditor::outlineColourId));
        g.drawRoundedRectangle (juce::Rectangle<float> ((float) w, (float) h).reduced (0.5f), 8.0f, focus ? 1.5f : 1.0f);
    }

    void drawTickBox (juce::Graphics& g, juce::Component& c, float x, float y, float w, float h, bool ticked, bool enabled, bool, bool) override
    {
        auto r = juce::Rectangle<float> (x, y, w, h).reduced (1.0f);
        g.setColour (ticked ? col::data : juce::Colours::white.withAlpha (0.08f));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (juce::Colours::white.withAlpha (ticked ? 0.5f : 0.2f));
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
        if (ticked)
        {
            juce::Path tick;
            tick.startNewSubPath (r.getX() + r.getWidth() * 0.25f, r.getCentreY());
            tick.lineTo (r.getX() + r.getWidth() * 0.43f, r.getBottom() - r.getHeight() * 0.28f);
            tick.lineTo (r.getRight() - r.getWidth() * 0.22f, r.getY() + r.getHeight() * 0.28f);
            g.setColour (col::ink.withMultipliedAlpha (enabled ? 1.0f : 0.5f));
            g.strokePath (tick, juce::PathStrokeType (2.0f));
        }
        juce::ignoreUnused (c);
    }

    void drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
                        int thumbStart, int thumbSize, bool over, bool down) override
    {
        auto thumb = vertical ? juce::Rectangle<int> (x, thumbStart, w, thumbSize) : juce::Rectangle<int> (thumbStart, y, thumbSize, h);
        auto t = thumb.toFloat().reduced (vertical ? 3.0f : 1.0f, vertical ? 1.0f : 3.0f);
        g.setColour (juce::Colours::white.withAlpha (down ? 0.35f : over ? 0.28f : 0.18f));
        g.fillRoundedRectangle (t, juce::jmin (t.getWidth(), t.getHeight()) * 0.5f);
    }

    juce::Rectangle<int> getTooltipBounds (const juce::String& tip, juce::Point<int> pos, juce::Rectangle<int> parent) override
    {
        return LookAndFeel_V4::getTooltipBounds (tip, pos, parent).expanded (4, 2);
    }
    void drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h) override
    {
        auto r = juce::Rectangle<float> ((float) w, (float) h);
        g.setColour (col::panel);
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (juce::Colours::white.withAlpha (0.14f));
        g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
        g.setColour (col::text);
        g.setFont (body (13.0f));
        g.drawFittedText (text, r.reduced (10, 4).toNearestInt(), juce::Justification::centredLeft, 3);
    }
};
} // namespace telemetry

//==============================================================================
// The look and feel for an appearance id; unknown ids get the default (the first in jdappearance::all).
inline std::unique_ptr<juce::LookAndFeel_V4> makeLookAndFeel (const juce::String& id)
{
    if (id == "telemetry") return std::make_unique<telemetry::LookAndFeel>();
    return std::make_unique<cereal::LookAndFeel>();
}
} // namespace jdlook
