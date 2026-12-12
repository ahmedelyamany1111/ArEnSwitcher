// mapping.h - bidirectional US English <-> Arabic (101) keyboard layout conversion.
//
// The tables mirror the Windows "Arabic (101)" layout (KBDA1.DLL) as reported
// by kbdlayout.info for Windows 11 (10.0.29531). Only the mapping matters here;
// no Win32 calls are made, so this code is trivially unit-testable.
#pragma once

#include <string>

namespace aren {

enum class Direction {
    EnglishToArabic,
    ArabicToEnglish,
};

// Converts every English/ASCII key character to the character produced by the
// same physical key (and shift state) on the Arabic (101) layout.
std::wstring ToArabic(const std::wstring& text);

// Converts Arabic characters back to the English key that produces them.
// Two-character ligatures (لا لأ لإ لآ) are matched before the bare ل.
std::wstring ToEnglish(const std::wstring& text);

// Decides the conversion direction from the majority of letters in the text.
Direction DetectDirection(const std::wstring& text);

// Detects the direction, converts, and reports the chosen direction.
std::wstring Convert(const std::wstring& text, Direction* direction = nullptr);

}  // namespace aren
