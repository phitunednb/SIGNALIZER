// SPDX-License-Identifier: GPL-3.0-or-later
//
// SIGNALIZER - Copyright (C) 2026 PHITUNE
//
#include "ManualLanguages.h"

namespace signalizer::ManualLanguages
{

namespace
{
struct Entry
{
    const char* code;
    const char* label;
};

// Alphabetical by label, as in the manual language menu.
const Entry entries[] {
    { "af", "Afrikaans" },
    { "ar", "Arabisch (العربية)" },
    { "bg", "Bulgarisch (Български)" },
    { "zh", "Chinesisch (中文)" },
    { "de", "Deutsch" },
    { "en", "English" },
    { "es", "Español" },
    { "fi", "Finnisch (Suomi)" },
    { "fr", "Français" },
    { "el", "Griechisch (Ελληνικά)" },
    { "he", "Hebräisch (עברית)" },
    { "hi", "Hindi (हिन्दी)" },
    { "id", "Indonesisch (Bahasa Indonesia)" },
    { "it", "Italiano" },
    { "ja", "Japanisch (日本語)" },
    { "ko", "Koreanisch (한국어)" },
    { "hr", "Kroatisch (Hrvatski)" },
    { "nl", "Niederländisch (Nederlands)" },
    { "no", "Norwegisch (Norsk)" },
    { "pl", "Polnisch (Polski)" },
    { "pt", "Português" },
    { "ro", "Rumänisch (Română)" },
    { "ru", "Russisch (Русский)" },
    { "sv", "Schwedisch (Svenska)" },
    { "sk", "Slovakisch (Slovenčina)" },
    { "sl", "Slovenisch (Slovenščina)" },
    { "cs", "Tschechisch (Čeština)" },
    { "tr", "Türkisch (Türkçe)" },
    { "uk", "Ukrainisch (Українська)" },
    { "hu", "Ungarisch (Magyar)" }
};

constexpr int numEntries = (int) (sizeof (entries) / sizeof (entries[0]));
} // namespace

int getNumLanguages()
{
    return numEntries;
}

juce::StringArray getNames()
{
    juce::StringArray names;

    for (const auto& entry : entries)
        names.add (juce::String::fromUTF8 (entry.label));

    return names;
}

juce::String getCode (int index)
{
    return juce::isPositiveAndBelow (index, numEntries) ? juce::String (entries[index].code)
                                                        : juce::String ("en");
}

int getDefaultIndex()
{
    return findIndexForCode ("en");
}

int findIndexForCode (const juce::String& code)
{
    for (int i = 0; i < numEntries; ++i)
        if (code == entries[i].code)
            return i;

    return -1;
}

juce::String getFileNameForCode (const juce::String& code)
{
    return "SIGNALIZER-User-Manual-" + code + ".pdf";
}

} // namespace signalizer::ManualLanguages
