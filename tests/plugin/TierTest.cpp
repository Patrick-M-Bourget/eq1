// Tiers, the Band Cap, the Trial, License Keys and the Band Cap prompt (#58, #59, #60, #61; ADR 0004), at the Plugin
// Shell: the processor with plugkit's Entitlement over temporary files and a test clock, and its editor. Key pairs are
// made at run time: no private key is committed. plugkit's own tests (LicensingTest, UpgradeTest) cover the key
// format, the Trial's days and the prompt's buttons.

#include "BandClipboard.h"
#include "BandEditing.h"
#include "EditorHarness.h"
#include "LicenseConfig.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>

using plugkit::ui::Entitlement;
using plugkit::ui::Tier;

namespace
{
const plugkit::ui::LicenseKeyPair& testPair()
{
    static const auto pair = plugkit::ui::makeLicenseKeyPair (512);
    return pair;
}

juce::String keyFor (const juce::String& email, int major = eq1::licensing::majorVersion)
{
    return plugkit::ui::signLicenseKey ({ .product = "eq1", .email = email, .majorVersion = major, .issued = "2026-12-14", .keyId = "t" },
                                        testPair().privateKey);
}

// One machine's Trial file and one user's key, in a folder of their own, removed at the end.
struct Machine
{
    juce::File folder = juce::File::createTempFile ("eq1-tier");
    juce::Time time { 2026, 11, 14, 12, 0 };
    ~Machine() { folder.deleteRecursively(); }

    Entitlement::Config config()
    {
        auto c = eq1::PluginProcessor::licensingConfig();
        c.publicKey = testPair().publicKey;
        c.trialFile = folder.getChildFile ("Trial.json");
        c.licenseFile = folder.getChildFile ("License.key");
        c.clock = [this] { return time; };
        c.pollMilliseconds = 0;
        return c;
    }
};

// A plugin as a host has it, on this machine, with the editor's editing rules on top.
struct Host
{
    juce::ScopedJuceInitialiser_GUI juce;
    Machine& machine;
    eq1::PluginProcessor processor { {}, {}, machine.config() };
    eq1::BandEditing editing { processor, processor.editHistory() };
    int prompts = 0;

    explicit Host (Machine& m) : machine (m) { editing.onBandCapReached = [this] { ++prompts; }; }

    Entitlement& entitlement() { return *processor.entitlement(); }

    void set (int slot, const char* control, float plain)
    {
        auto* parameter = processor.parameterState().getParameter ("band" + juce::String (slot) + "_" + control);
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (plain));
    }
    float value (int slot, const char* control)
    {
        return processor.parameterState().getRawParameterValue ("band" + juce::String (slot) + "_" + control)->load();
    }
    int bandsInUse()
    {
        int n = 0;
        for (int slot = 1; slot <= eq1::numBandSlots; ++slot)
            n += value (slot, "in_use") > 0.5f ? 1 : 0;
        return n;
    }
    // Bands in use at the given slots, each a Bell at Gain 0 well away from 1 kHz, save loud ones.
    void useSlots (std::initializer_list<int> slots)
    {
        for (int slot : slots)
        {
            set (slot, "frequency", 60.0f);
            set (slot, "gain", 0.0f);
            set (slot, "in_use", 1.0f);
        }
    }
    void loud (int slot)
    {
        set (slot, "frequency", 1000.0f);
        set (slot, "gain", 18.0f);
        set (slot, "q", 1.0f);
        set (slot, "in_use", 1.0f);
    }

    // The level of a 1 kHz tone after half a second through the plugin, in dB relative to the tone.
    double gainAt1kHz()
    {
        constexpr double sampleRate = 48000.0;
        constexpr int blockSize = 256;
        processor.prepareToPlay (sampleRate, blockSize);
        juce::AudioBuffer<float> buffer (processor.getTotalNumInputChannels(), blockSize);
        juce::MidiBuffer midi;
        double sumIn = 0.0, sumOut = 0.0;
        for (int n = 0, block = 0; block < 100; ++block)
        {
            buffer.clear();
            for (int i = 0; i < blockSize; ++i, ++n)
                for (int ch = 0; ch < 2; ++ch)
                    buffer.setSample (ch, i, static_cast<float> (0.1 * std::sin (2.0 * std::numbers::pi * 1000.0 * n / sampleRate)));
            const bool measure = block >= 80;
            if (measure)
                for (int i = 0; i < blockSize; ++i)
                    sumIn += buffer.getSample (0, i) * buffer.getSample (0, i);
            processor.processBlock (buffer, midi);
            if (measure)
                for (int i = 0; i < blockSize; ++i)
                    sumOut += buffer.getSample (0, i) * buffer.getSample (0, i);
        }
        return 10.0 * std::log10 (sumOut / sumIn);
    }

    juce::MemoryBlock state()
    {
        juce::MemoryBlock block;
        processor.getStateInformation (block);
        return block;
    }
};
} // namespace

// #58: Tiers and the Band Cap

TEST_CASE ("Under the Free Tier, a 7th Band can't be added, and the prompt shows once", "[tier]")
{
    Machine machine;
    Host host (machine);
    REQUIRE (host.entitlement().tier() == Tier::free);
    for (int i = 0; i < 6; ++i)
        REQUIRE (host.editing.add (100.0 * (i + 1), 0.0));
    CHECK (host.prompts == 0);
    CHECK (host.editing.isAtBandCap());
    CHECK (host.editing.freeSlots() == 0);

    SECTION ("double-click")
    {
        CHECK_FALSE (host.editing.add (5000.0, 0.0));
    }
    SECTION ("Spectrum Grab")
    {
        CHECK_FALSE (host.editing.grab (5000.0));
    }
    SECTION ("Paste")
    {
        CHECK (host.editing.paste ({ host.editing.band (1), host.editing.band (2) }).empty());
    }
    SECTION ("Split")
    {
        CHECK (host.editing.split ({ 1, 2 }).empty());
    }
    CHECK (host.bandsInUse() == 6);
    CHECK (host.prompts == 1);
}

TEST_CASE ("Under the Free Tier, Paste and Split stop at the Band Cap and show the prompt", "[tier]")
{
    Machine machine;
    Host host (machine);
    host.useSlots ({ 1, 2, 3, 4, 5 });
    SECTION ("Paste")
    {
        CHECK (host.editing.paste ({ host.editing.band (1), host.editing.band (2), host.editing.band (3) }).size() == 1);
    }
    SECTION ("Split")
    {
        CHECK (host.editing.split ({ 1, 2 }).size() == 1);
    }
    CHECK (host.bandsInUse() == 6);
    CHECK (host.prompts == 1);
}

TEST_CASE ("Under the Pro Tier, all 24 Band Slots can be used", "[tier]")
{
    Machine machine;
    Host host (machine);
    REQUIRE (host.entitlement().activate (keyFor ("buyer@example.com")).isValid());
    for (int i = 0; i < eq1::numBandSlots; ++i)
        REQUIRE (host.editing.add (30.0 * (i + 1), 0.0));
    CHECK_FALSE (host.editing.add (5000.0, 0.0));
    CHECK_FALSE (host.editing.isAtBandCap());
    CHECK (host.prompts == 0);
}

TEST_CASE ("Without licensing, as in other tests, nothing is capped", "[tier]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    CHECK (processor.entitlement() == nullptr);
    CHECK (processor.bandLimit() == eq1::numBandSlots);
}

TEST_CASE ("Over the Band Cap, the first 6 Bands in slot order play and the rest are bypassed until one goes", "[tier]")
{
    Machine machine;
    Host host (machine);
    // Eight Bands; the 7th in slot order is a loud Bell at 1 kHz.
    host.useSlots ({ 1, 2, 4, 5, 6, 8, 12 });
    host.loud (9);
    CHECK (host.gainAt1kHz() < 0.5);
    // Its settings are untouched.
    CHECK (host.value (9, "bypass") < 0.5f);
    CHECK (host.value (9, "gain") == 18.0f);

    host.editing.deleteBand (2);
    CHECK (host.gainAt1kHz() > 15.0);
}

TEST_CASE ("Starting the Trial lifts the Band Cap in the sound", "[tier]")
{
    Machine machine;
    Host host (machine);
    host.useSlots ({ 1, 2, 3, 4, 5, 6 });
    host.loud (7);
    CHECK (host.gainAt1kHz() < 0.5);
    REQUIRE (host.entitlement().startTrial());
    CHECK (host.gainAt1kHz() > 15.0);
}

TEST_CASE ("Saving under the Free Tier returns the loaded state unchanged, with no Tier in it", "[tier]")
{
    Machine machine;
    juce::MemoryBlock pro;
    {
        juce::ScopedJuceInitialiser_GUI juce;
        eq1::PluginProcessor unlicensed;
        eq1::BandEditing editing (unlicensed, unlicensed.editHistory());
        for (int i = 0; i < 10; ++i)
            REQUIRE (editing.add (50.0 * (i + 1), i % 3 - 1.0));
        unlicensed.getStateInformation (pro);
    }
    Host host (machine);
    host.processor.setStateInformation (pro.getData(), static_cast<int> (pro.getSize()));
    CHECK (host.bandsInUse() == 10);
    CHECK (host.gainAt1kHz() < 100.0); // a block played under the cap changes nothing saved
    CHECK (host.state() == pro);

    const auto xml = host.state().toString();
    CHECK_FALSE (xml.containsIgnoreCase ("tier"));
    CHECK_FALSE (xml.containsIgnoreCase ("trial"));
    CHECK_FALSE (xml.containsIgnoreCase ("licen"));
}

// #59: Trial

TEST_CASE ("Starting the Trial in one instance unlocks 24 Bands in another", "[trial]")
{
    Machine machine;
    Host first (machine), second (machine);
    CHECK (second.processor.bandLimit() == eq1::bandCap);
    REQUIRE (first.entitlement().startTrial());
    CHECK (second.processor.bandLimit() == eq1::numBandSlots);
    CHECK (second.entitlement().trialDaysLeft() == 14);
}

TEST_CASE ("A Trial started in another format is seen on the next poll", "[trial]")
{
    Machine machine;
    Host host (machine);
    REQUIRE (plugkit::ui::TrialRecord (machine.config().trialFile).start (machine.time));
    host.entitlement().refresh();
    CHECK (host.processor.bandLimit() == eq1::numBandSlots);
}

TEST_CASE ("After the Trial, a session opens under the Band Cap with nothing lost", "[trial]")
{
    Machine machine;
    Host host (machine);
    REQUIRE (host.entitlement().startTrial());
    for (int i = 0; i < 8; ++i)
        REQUIRE (host.editing.add (50.0 * (i + 1), 0.0));
    const auto saved = host.state();

    machine.time = machine.time + juce::RelativeTime::days (14);
    Host later (machine);
    later.processor.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
    CHECK (later.entitlement().tier() == Tier::free);
    CHECK (later.processor.bandLimit() == eq1::bandCap);
    CHECK (later.bandsInUse() == 8);
    CHECK (later.state() == saved);
    CHECK_FALSE (later.entitlement().startTrial());
    CHECK_FALSE (later.entitlement().canStartTrial());
}

// #60: License Keys

TEST_CASE ("A License Key unlocks the Pro Tier in every instance, offline", "[license]")
{
    Machine machine;
    Host first (machine), second (machine);
    REQUIRE (first.entitlement().activate (keyFor ("buyer@example.com")).isValid());
    CHECK (second.entitlement().tier() == Tier::pro);
    CHECK (second.entitlement().licensedTo() == "buyer@example.com");
    CHECK (second.processor.bandLimit() == eq1::numBandSlots);
}

TEST_CASE ("Bad License Keys are refused with a plain message", "[license]")
{
    Machine machine;
    Host host (machine);
    const auto other = plugkit::ui::makeLicenseKeyPair (512);
    const auto refused = [&] (const juce::String& text)
    {
        const auto check = host.entitlement().activate (text);
        CHECK_FALSE (check.isValid());
        CHECK (host.entitlement().tier() == Tier::free);
        return check.problem;
    };
    CHECK (refused ("eq1-1234-5678").contains ("isn't a License Key"));
    CHECK (refused (keyFor ("buyer@example.com", 2)) == "This License Key is for version 2, not version 1.");
    CHECK (refused (plugkit::ui::signLicenseKey ({ .product = "eq1", .email = "x@example.com", .majorVersion = 1 }, other.privateKey))
               .contains ("isn't valid"));
    auto tampered = keyFor ("buyer@example.com");
    tampered = tampered.replaceSection (3, 1, tampered[3] == 'A' ? "B" : "A");
    CHECK (refused (tampered).isNotEmpty());
}

TEST_CASE ("Removing the License Key returns to the Trial if it runs, else the Free Tier", "[license]")
{
    Machine machine;
    Host host (machine);
    REQUIRE (host.entitlement().activate (keyFor ("buyer@example.com")).isValid());
    host.entitlement().removeLicense();
    CHECK (host.processor.bandLimit() == eq1::bandCap);
    REQUIRE (host.entitlement().startTrial());
    REQUIRE (host.entitlement().activate (keyFor ("buyer@example.com")).isValid());
    host.entitlement().removeLicense();
    CHECK (host.entitlement().tier() == Tier::trial);
}

TEST_CASE ("The shipped build refuses every key until it has its public key", "[license]")
{
    // LicenseConfig.h's placeholder: nothing unlocks by accident before Pat makes the key pair.
    if (eq1::licensing::publicKey.isNotEmpty())
        SKIP ("eq1 has its public key");
    const auto check = plugkit::ui::verifyLicenseKey (keyFor ("buyer@example.com"), "eq1", 1, eq1::licensing::publicKey);
    CHECK (check.problem == "This build can't check License Keys yet.");
}

// #61: the Band Cap prompt, in the editor

namespace
{
juce::File& editorMachineFolder()
{
    static juce::File folder = juce::File::createTempFile ("eq1-tier-editor");
    return folder;
}

Entitlement::Config editorLicensing()
{
    auto c = eq1::PluginProcessor::licensingConfig();
    c.publicKey = testPair().publicKey;
    c.trialFile = editorMachineFolder().getChildFile ("Trial.json");
    c.licenseFile = editorMachineFolder().getChildFile ("License.key");
    c.pollMilliseconds = 0;
    return c;
}

// eq1's editor on a fresh machine on the Free Tier, in a window of its own as a host shows it (as harness::OpenEditor,
// which default-constructs its processor).
Entitlement::Config freshMachine()
{
    editorMachineFolder().deleteRecursively();
    return editorLicensing();
}

struct FreeTierEditor
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor { {}, {}, freshMachine() };
    std::unique_ptr<juce::AudioProcessorEditor> editor { processor.createEditor() };
    eq1::EqDisplay& display = *harness::findChild<eq1::EqDisplay> (*editor);
    eq1::PluginEditor& eqEditor = dynamic_cast<eq1::PluginEditor&> (*editor);

    FreeTierEditor()
    {
        editor->addToDesktop (0);
        editor->setVisible (true);
    }
    ~FreeTierEditor()
    {
        juce::PopupMenu::dismissAllActiveMenus();
        editor.reset();
        editorMachineFolder().deleteRecursively();
    }

    void set (const juce::String& id, float plain)
    {
        auto* parameter = processor.parameterState().getParameter (id);
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (plain));
    }
    float value (const juce::String& id) { return processor.parameterState().getRawParameterValue (id)->load(); }

    void addBand (int slot, float frequency)
    {
        set ("band" + juce::String (slot) + "_frequency", frequency);
        set ("band" + juce::String (slot) + "_in_use", 1.0f);
    }
    void doubleClick (double frequency)
    {
        const juce::Point<float> at { static_cast<float> (std::log (frequency / 10.0) / std::log (3000.0) * display.getWidth()),
                                      static_cast<float> (display.getHeight()) * 0.5f };
        const juce::ModifierKeys left (juce::ModifierKeys::leftButtonModifier);
        display.mouseDoubleClick (harness::mouseEvent (display, at, left, at));
    }
};
} // namespace

TEST_CASE ("A double-click at the Band Cap shows the prompt, offering the Trial", "[tier][editor]")
{
    FreeTierEditor host;
    for (int slot = 1; slot <= 6; ++slot)
        host.addBand (slot, 100.0f * static_cast<float> (slot));
    auto& prompt = *host.eqEditor.upgradePrompt();
    CHECK_FALSE (prompt.isVisible());
    host.doubleClick (8000.0);
    CHECK (prompt.isVisible());
    CHECK (prompt.timesShown() == 1);
    CHECK (prompt.primaryButton().getButtonText() == "Start 14-day Trial");
    CHECK (host.value ("band7_in_use") < 0.5f);

    prompt.primaryButton().onClick();
    CHECK (host.processor.bandLimit() == eq1::numBandSlots);
    CHECK_FALSE (prompt.isVisible());
    host.doubleClick (8000.0);
    CHECK (host.value ("band7_in_use") > 0.5f);
}

TEST_CASE ("After the Trial is used, the prompt offers Buy", "[tier][editor]")
{
    FreeTierEditor host;
    REQUIRE (plugkit::ui::TrialRecord (editorLicensing().trialFile).start (juce::Time (2020, 0, 1, 0, 0)));
    host.processor.entitlement()->refresh();
    for (int slot = 1; slot <= 6; ++slot)
        host.addBand (slot, 100.0f * static_cast<float> (slot));
    host.doubleClick (8000.0);
    auto& prompt = *host.eqEditor.upgradePrompt();
    REQUIRE (prompt.isVisible());
    CHECK (prompt.primaryButton().getButtonText() == "Buy");
}

TEST_CASE ("The banner counts the Bands over the Band Cap, and Unlock shows the prompt", "[tier][editor]")
{
    FreeTierEditor host;
    for (int slot = 1; slot <= 8; ++slot)
        host.addBand (slot, 100.0f * static_cast<float> (slot));
    auto& banner = *host.eqEditor.capBanner();
    CHECK (harness::settleUntil ([&] { return banner.isVisible(); }));
    CHECK (banner.message() == "2 Bands bypassed: the Free Tier plays 6.");
    banner.unlockButton().onClick();
    CHECK (host.eqEditor.upgradePrompt()->isVisible());

    host.set ("band8_in_use", 0.0f);
    host.set ("band7_in_use", 0.0f);
    CHECK (harness::settleUntil ([&] { return ! banner.isVisible(); }));
}

TEST_CASE ("The header shows the Tier", "[tier][editor]")
{
    FreeTierEditor host;
    auto& badge = *host.eqEditor.tierBadge();
    CHECK (badge.isVisible());
    CHECK (badge.text() == "Free Tier");
    REQUIRE (host.processor.entitlement()->startTrial());
    CHECK (badge.text() == "Trial: 14 days left");
    REQUIRE (host.processor.entitlement()->activate (keyFor ("buyer@example.com")).isValid());
    CHECK (badge.text() == "Licensed to buyer@example.com");
}

TEST_CASE ("Screens: the Free Tier over the Band Cap", "[.screens]")
{
    FreeTierEditor host;
    const float frequencies[] = { 40.0f, 120.0f, 300.0f, 700.0f, 1500.0f, 3000.0f, 6000.0f, 12000.0f };
    const float gains[] = { -3.0f, 2.0f, -4.0f, 3.0f, -2.0f, 4.0f, 6.0f, -5.0f };
    for (int slot = 1; slot <= 8; ++slot)
    {
        host.set ("band" + juce::String (slot) + "_gain", gains[slot - 1]);
        host.addBand (slot, frequencies[slot - 1]);
    }
    harness::settleUntil ([&] { return host.eqEditor.capBanner()->isVisible(); });
    harness::settle (200);
    harness::writeSnapshot (*host.editor, "tier-over-cap");
    host.doubleClick (9000.0);
    harness::settle (100);
    harness::writeSnapshot (*host.editor, "tier-prompt");
    host.eqEditor.licenseDialog()->show();
    host.eqEditor.licenseDialog()->activate ("not a key");
    harness::settle (100);
    harness::writeSnapshot (*host.editor, "tier-license-dialog");
    REQUIRE (host.processor.entitlement()->startTrial());
    host.eqEditor.licenseDialog()->hide();
    harness::settle (200);
    harness::writeSnapshot (*host.editor, "tier-trial");
}
