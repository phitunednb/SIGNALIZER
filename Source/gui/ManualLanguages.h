// SPDX-License-Identifier: GPL-3.0-or-later
//
// SIGNALIZER - Copyright (C) 2026 PHITUNE
//
#pragma once

#include <juce_core/juce_core.h>

namespace signalizer::ManualLanguages
{

/**
    The languages of the user manual.

    The list is fixed and matches the manual PDFs that ship with the product.
    Entry 0 is Afrikaans, the default is English.
*/
int getNumLanguages();

/** Labels for the dropdown, for example "Deutsch" or "Chinesisch (中文)". */
juce::StringArray getNames();

/** Two letter code of the language at the given index, for example "de". */
juce::String getCode (int index);

/** Index of the default language, which is English. */
int getDefaultIndex();

/** Index of a code, or -1. */
int findIndexForCode (const juce::String& code);

/** File name of the manual PDF of a language, for example "SIGNALIZER-User-Manual-de.pdf". */
juce::String getFileNameForCode (const juce::String& code);

} // namespace signalizer::ManualLanguages
