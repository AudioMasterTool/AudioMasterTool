#pragma once

#include "library/ContentCatalog.h"
#include "ui/AmtLookAndFeel.h"

namespace amt::ui
{
    /** Color de la insignia de licencia. */
    inline juce::Colour licenseColour (library::LicenseUse use)
    {
        switch (use)
        {
            case library::LicenseUse::free:        return Colours::good;
            case library::LicenseUse::attribution: return Colours::amber;
            case library::LicenseUse::conditions:  return Colours::copper;
            case library::LicenseUse::unknown:     return Colours::textDim;
        }
        return Colours::textDim;
    }
}
