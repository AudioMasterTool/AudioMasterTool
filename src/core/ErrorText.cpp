#include "core/ErrorText.h"

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
#endif

#include <cstring>
#include <limits>
#include <vector>

namespace amt
{
    juce::String externalText (const char* data, size_t size)
    {
        if (data == nullptr || size == 0)
            return {};
        const auto length = static_cast<int> (std::min<size_t> (size, static_cast<size_t> (std::numeric_limits<int>::max())));
        if (juce::CharPointer_UTF8::isValidString (data, length))
            return juce::String::fromUTF8 (data, length);

       #if JUCE_WINDOWS
        const int wide = MultiByteToWideChar (CP_ACP, 0, data, length, nullptr, 0);
        if (wide > 0)
        {
            std::vector<wchar_t> buffer (static_cast<size_t> (wide));
            if (MultiByteToWideChar (CP_ACP, 0, data, length, buffer.data(), wide) == wide)
                return juce::String (buffer.data(), static_cast<size_t> (wide));
        }
       #endif

        // Latin-1: cada byte es un carácter
        juce::String text;
        text.preallocateBytes (static_cast<size_t> (length) * 2);
        for (int i = 0; i < length; ++i)
            text += juce::String::charToString (static_cast<juce::juce_wchar> (static_cast<unsigned char> (data[i])));
        return text;
    }

    juce::String errorText (const char* message)
    {
        if (message == nullptr)
            return {};
        return externalText (message, std::strlen (message)).trimEnd();
    }
}
