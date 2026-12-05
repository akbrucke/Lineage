#pragma once
#include <JuceHeader.h>
#include <atomic>
#include <functional>

namespace lineage
{

class PresetManager : private juce::AudioProcessorValueTreeState::Listener
{
public:
    static inline const juce::Identifier presetNameProperty { "activePresetName" };
    static inline const juce::Identifier presetDirtyProperty { "activePresetDirty" };

    struct FactoryPreset
    {
        juce::String name;
        juce::String category;
        std::vector<std::pair<juce::String, float>> values;
    };

    static juce::File resolveDefaultPresetDirectory (const juce::String& companyName = "Hanging Puppet Audio",
                                                     const juce::String& pluginName  = "Lineage")
    {
       #if JUCE_WINDOWS
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
            .getChildFile ("VST3 Presets")
            .getChildFile (companyName)
            .getChildFile (pluginName);
       #elif JUCE_MAC
        return juce::File::getSpecialLocation (juce::File::userHomeDirectory)
            .getChildFile ("Library")
            .getChildFile ("Audio")
            .getChildFile ("Presets")
            .getChildFile (companyName)
            .getChildFile (pluginName);
       #else
        return juce::File::getSpecialLocation (juce::File::userHomeDirectory)
            .getChildFile (".clap")
            .getChildFile ("presets")
            .getChildFile (companyName)
            .getChildFile (pluginName);
       #endif
    }

    explicit PresetManager (juce::AudioProcessorValueTreeState& stateToManage,
                            const juce::String& companyName = "Hanging Puppet Audio",
                            const juce::String& pluginName  = "Lineage")
        : apvts (stateToManage),
          presetDirectory (resolveDefaultPresetDirectory (companyName, pluginName))
    {
        if (! presetDirectory.exists())
            presetDirectory.createDirectory();

        buildFactoryPresets();
        installFactoryPresetsIfMissing();

        // Listen to all registered parameters so manual tweaks mark the preset modified cleanly
        for (auto* param : apvts.processor.getParameters())
        {
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
                apvts.addParameterListener (ranged->getParameterID(), this);
        }

        if (! apvts.state.hasProperty (presetNameProperty))
            apvts.state.setProperty (presetNameProperty, "Transparent Master", nullptr);

        if (! apvts.state.hasProperty (presetDirtyProperty))
            apvts.state.setProperty (presetDirtyProperty, false, nullptr);
    }

    ~PresetManager() override
    {
        for (auto* param : apvts.processor.getParameters())
        {
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
                apvts.removeParameterListener (ranged->getParameterID(), this);
        }
    }

    juce::File getPresetDirectory() const noexcept { return presetDirectory; }

    juce::String getCurrentPresetName() const
    {
        return apvts.state.getProperty (presetNameProperty, "Init").toString();
    }

    bool isCurrentPresetDirty() const
    {
        return static_cast<bool> (apvts.state.getProperty (presetDirtyProperty, false));
    }

    juce::String getDisplayTitle() const
    {
        auto name = getCurrentPresetName();
        return isCurrentPresetDirty() ? (name + " *") : name;
    }

    juce::StringArray getAllPresetNames() const
    {
        juce::StringArray names;

        for (const auto& fp : factoryPresets)
            names.addIfNotAlreadyThere (fp.name);

        if (presetDirectory.exists())
        {
            juce::Array<juce::File> files;
            presetDirectory.findChildFiles (files, juce::File::findFiles, true, "*.xml");
            files.sort();
            for (const auto& f : files)
                names.addIfNotAlreadyThere (f.getFileNameWithoutExtension());
        }

        return names;
    }

    bool loadPresetByName (const juce::String& name)
    {
        // 1. Check user XML files first (allows user overrides if desired)
        const auto file = presetDirectory.getChildFile (sanitizeFileName (name) + ".xml");
        if (file.existsAsFile())
            return loadPresetFromFile (file);

        // 2. Fall back to built-in factory presets
        for (const auto& fp : factoryPresets)
        {
            if (fp.name == name)
            {
                applyFactoryPreset (fp);
                return true;
            }
        }

        return false;
    }

    bool loadPresetFromFile (const juce::File& file)
    {
        if (! file.existsAsFile())
            return false;

        std::unique_ptr<juce::XmlElement> xml (juce::XmlDocument::parse (file));
        if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
            return false;

        auto newTree = juce::ValueTree::fromXml (*xml);
        if (! newTree.isValid())
            return false;

        const juce::String resolvedName = file.getFileNameWithoutExtension();

        {
            const ScopedLoadGuard guard (isApplyingPreset);
            newTree.setProperty (presetNameProperty, resolvedName, nullptr);
            newTree.setProperty (presetDirtyProperty, false, nullptr);
            apvts.replaceState (newTree);
        }

        notifyListeners();
        return true;
    }

    bool saveUserPreset (const juce::String& name)
    {
        const auto cleanName = name.trim();
        if (cleanName.isEmpty())
            return false;

        if (! presetDirectory.exists())
            presetDirectory.createDirectory();

        const auto targetFile = presetDirectory.getChildFile (sanitizeFileName (cleanName) + ".xml");

        {
            const ScopedLoadGuard guard (isApplyingPreset);
            apvts.state.setProperty (presetNameProperty, cleanName, nullptr);
            apvts.state.setProperty (presetDirtyProperty, false, nullptr);
        }

        auto stateCopy = apvts.copyState();
        std::unique_ptr<juce::XmlElement> xml (stateCopy.createXml());
        if (xml == nullptr)
            return false;

        const bool ok = xml->writeTo (targetFile);
        notifyListeners();
        return ok;
    }

    bool deleteUserPreset (const juce::String& name)
    {
        // Protect built-in factory presets from deletion
        for (const auto& fp : factoryPresets)
            if (fp.name == name)
                return false;

        const auto file = presetDirectory.getChildFile (sanitizeFileName (name) + ".xml");
        if (file.existsAsFile() && file.deleteFile())
        {
            loadPresetByName ("Transparent Master");
            return true;
        }
        return false;
    }

    void loadNextPreset()
    {
        const auto list = getAllPresetNames();
        if (list.isEmpty())
            return;

        const int idx = list.indexOf (getCurrentPresetName());
        const int nextIdx = (idx < 0) ? 0 : (idx + 1) % list.size();
        loadPresetByName (list[nextIdx]);
    }

    void loadPreviousPreset()
    {
        const auto list = getAllPresetNames();
        if (list.isEmpty())
            return;

        const int idx = list.indexOf (getCurrentPresetName());
        const int prevIdx = (idx <= 0) ? (list.size() - 1) : (idx - 1);
        loadPresetByName (list[prevIdx]);
    }

    // Called safely inside PluginProcessor::setStateInformation()
    void restoreStateFromXml (const juce::XmlElement& xml)
    {
        if (! xml.hasTagName (apvts.state.getType()))
            return;

        auto restored = juce::ValueTree::fromXml (xml);
        if (! restored.isValid())
            return;

        if (! restored.hasProperty (presetNameProperty))
            restored.setProperty (presetNameProperty, "Transparent Master", nullptr);

        if (! restored.hasProperty (presetDirtyProperty))
            restored.setProperty (presetDirtyProperty, false, nullptr);

        {
            const ScopedLoadGuard guard (isApplyingPreset);
            apvts.replaceState (restored);
        }

        notifyListeners();
    }

    std::function<void()> onPresetChanged;

private:
    struct ScopedLoadGuard
    {
        explicit ScopedLoadGuard (std::atomic<bool>& flagRef) : flag (flagRef)
        {
            flag.store (true, std::memory_order_seq_cst);
        }
        ~ScopedLoadGuard()
        {
            flag.store (false, std::memory_order_seq_cst);
        }
        std::atomic<bool>& flag;
    };

    void parameterChanged (const juce::String& /*parameterID*/, float /*newValue*/) override
    {
        if (isApplyingPreset.load (std::memory_order_seq_cst))
            return;

        if (! isCurrentPresetDirty())
        {
            apvts.state.setProperty (presetDirtyProperty, true, nullptr);
            notifyListeners();
        }
    }

    void notifyListeners()
    {
        if (onPresetChanged)
        {
            if (juce::MessageManager::getInstance()->isThisTheMessageThread())
                onPresetChanged();
            else
                juce::MessageManager::callAsync ([safeFn = onPresetChanged]() { if (safeFn) safeFn(); });
        }
    }

    static juce::String sanitizeFileName (const juce::String& raw)
    {
        return juce::File::createLegalFileName (raw.trim());
    }

    void applyFactoryPreset (const FactoryPreset& fp)
    {
        const ScopedLoadGuard guard (isApplyingPreset);

        for (const auto& [paramId, val] : fp.values)
        {
            if (auto* param = apvts.getParameter (paramId))
                param->setValueNotifyingHost (param->convertTo0to1 (val));
        }

        apvts.state.setProperty (presetNameProperty, fp.name, nullptr);
        apvts.state.setProperty (presetDirtyProperty, false, nullptr);

        notifyListeners();
    }

    void buildFactoryPresets()
    {
        factoryPresets = {
            {
                "Transparent Master", "Mastering",
                {
                    { "inputGain", 0.0f }, { "ceiling", -0.2f },
                    { "transientSplit", 65.0f }, { "transientRelease", 5.0f }, { "programRelease", 100.0f },
                    { "transientSolo", 0.0f }, { "codecMode", 0.0f }
                }
            },
            {
                "Streaming -1.0 dBTP", "Delivery",
                {
                    { "inputGain", 0.0f }, { "ceiling", -1.0f },
                    { "transientSplit", 70.0f }, { "transientRelease", 4.5f }, { "programRelease", 90.0f },
                    { "transientSolo", 0.0f }, { "codecMode", 0.0f }
                }
            },
            {
                "Extreme Metal Punch", "Loudness",
                {
                    { "inputGain", 4.5f }, { "ceiling", -0.1f },
                    { "transientSplit", 72.0f }, { "transientRelease", 4.0f }, { "programRelease", 85.0f },
                    { "transientSolo", 0.0f }, { "codecMode", 0.0f }
                }
            },
            {
                "Dynamic Post-Metal / Acoustic", "Dynamic",
                {
                    { "inputGain", 2.0f }, { "ceiling", -0.3f },
                    { "transientSplit", 60.0f }, { "transientRelease", 6.5f }, { "programRelease", 130.0f },
                    { "transientSolo", 0.0f }, { "codecMode", 0.0f }
                }
            }
        };
    }

    void installFactoryPresetsIfMissing()
    {
        for (const auto& fp : factoryPresets)
        {
            const auto file = presetDirectory.getChildFile (sanitizeFileName (fp.name) + ".xml");
            if (! file.existsAsFile())
            {
                auto tempState = apvts.copyState();
                for (const auto& [paramId, val] : fp.values)
                {
                    if (auto pTree = tempState.getChildWithProperty ("id", paramId); pTree.isValid())
                        pTree.setProperty ("value", val, nullptr);
                }
                tempState.setProperty (presetNameProperty, fp.name, nullptr);
                tempState.setProperty (presetDirtyProperty, false, nullptr);

                if (std::unique_ptr<juce::XmlElement> xml (tempState.createXml()); xml != nullptr)
                    xml->writeTo (file);
            }
        }
    }

    juce::AudioProcessorValueTreeState& apvts;
    juce::File presetDirectory;
    std::vector<FactoryPreset> factoryPresets;
    std::atomic<bool> isApplyingPreset { false };
};

} // namespace lineage