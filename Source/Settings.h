// Settings shared by every CLPN instance: Documents/CLPN/settings.xml
#pragma once
#include <juce_data_structures/juce_data_structures.h>

namespace clpn {

class GlobalSettings
{
public:
    static GlobalSettings& get() { static GlobalSettings s; return s; }

    int getInt (const juce::String& key, int def) { const juce::ScopedLock sl (lock); return props->getIntValue (key, def); }
    double getDouble (const juce::String& key, double def) { const juce::ScopedLock sl (lock); return props->getDoubleValue (key, def); }
    bool getBool (const juce::String& key, bool def) { const juce::ScopedLock sl (lock); return props->getBoolValue (key, def); }
    void set (const juce::String& key, const juce::var& v) { const juce::ScopedLock sl (lock); props->setValue (key, v); props->saveIfNeeded(); }

    static juce::File folder() { return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("CLPN"); }
    static juce::File presetFolder() { return folder().getChildFile ("Presets"); }

private:
    GlobalSettings()
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "CLPN";
        o.storageFormat = juce::PropertiesFile::storeAsXML;
        o.millisecondsBeforeSaving = 0;
        auto f = folder().getChildFile ("settings.xml");
        f.getParentDirectory().createDirectory();
        props = std::make_unique<juce::PropertiesFile> (f, o);
    }
    juce::CriticalSection lock;
    std::unique_ptr<juce::PropertiesFile> props;
};

} // namespace clpn
