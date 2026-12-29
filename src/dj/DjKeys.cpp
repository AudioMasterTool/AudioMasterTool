#include "dj/DjKeys.h"

#include <cmath>

namespace amt::dj
{
    juce::String camelot (int tonic, bool minor)
    {
        if (tonic < 0 || tonic > 11)
            return {};
        const int majorTonic = minor ? (tonic + 3) % 12 : tonic;
        const int number = (7 * majorTonic % 12 + 7) % 12 + 1;
        return juce::String (number) + (minor ? "A" : "B");
    }

    juce::String camelotFromText (const juce::String& text)
    {
        const auto t = text.trim();
        if (t.isEmpty())
            return {};
        if (juce::CharacterFunctions::isDigit (t[0]))
        {
            const int n = t.getIntValue();
            const auto letter = juce::CharacterFunctions::toLowerCase (t.getLastCharacter());
            if (n < 1 || n > 12)
                return {};
            if (letter == 'a' || letter == 'b')
                return juce::String (n) + (letter == 'a' ? "A" : "B");
            if (letter == 'm' || letter == 'd')             // Open Key: 1m = 6A, 1d = 6B... (siete pasos)
                return juce::String ((n + 6) % 12 + 1) + (letter == 'm' ? "A" : "B");
            return {};
        }
        int tonic = -1;
        int used = 1;
        static const std::pair<const char*, int> latin[] = { { "do", 0 }, { "re", 2 }, { "mi", 4 }, { "fa", 5 }, { "sol", 7 }, { "la", 9 }, { "si", 11 } };
        for (const auto& [name, value] : latin)
            if (t.startsWithIgnoreCase (name) && t.length() >= 2)
            {
                tonic = value;
                used = juce::String (name).length();
            }
        if (tonic < 0)
        {
            static const int letters[] = { 9, 11, 0, 2, 4, 5, 7 };          // A..G
            const auto c = juce::CharacterFunctions::toUpperCase (t[0]);
            if (c < 'A' || c > 'G')
                return {};
            tonic = letters[c - 'A'];
        }
        auto rest = t.substring (used).trim();
        if (rest.startsWithChar ('#') || rest.startsWithChar (0x266f))
        {
            ++tonic;
            rest = rest.substring (1).trim();
        }
        else if (rest.startsWithChar ('b') || rest.startsWithChar (0x266d))
        {
            --tonic;
            rest = rest.substring (1).trim();
        }
        const bool minor = rest.startsWith ("m") && ! rest.startsWithIgnoreCase ("maj") && ! rest.startsWithIgnoreCase ("may");
        return camelot ((tonic + 12) % 12, minor);
    }

    bool camelotCompatible (const juce::String& a, const juce::String& b)
    {
        if (a.length() < 2 || b.length() < 2)
            return false;
        const int na = a.dropLastCharacters (1).getIntValue(), nb = b.dropLastCharacters (1).getIntValue();
        if (na == nb)
            return true;
        const int diff = ((na - nb) % 12 + 12) % 12;
        return a.getLastCharacter() == b.getLastCharacter() && (diff == 1 || diff == 11);
    }

    juce::String shiftCamelot (const juce::String& code, int semitones)
    {
        if (code.length() < 2 || semitones == 0)
            return code;
        const int n = code.dropLastCharacters (1).getIntValue();
        if (n < 1 || n > 12)
            return code;
        const int shifted = (((n - 1 + 7 * semitones) % 12) + 12) % 12 + 1;
        return juce::String (shifted) + juce::String::charToString (code.getLastCharacter());
    }

    int camelotOrder (const juce::String& code)
    {
        return code.length() < 2 ? 0 : code.dropLastCharacters (1).getIntValue() * 2 + (code.getLastCharacter() == 'B' ? 1 : 0);
    }

    bool bpmCompatible (double a, double b)
    {
        if (a <= 0.0 || b <= 0.0)
            return false;
        for (double f : { 0.5, 1.0, 2.0 })
            if (std::abs (a * f / b - 1.0) < 0.06)
                return true;
        return false;
    }
}
