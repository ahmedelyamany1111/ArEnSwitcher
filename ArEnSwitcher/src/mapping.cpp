// mapping.cpp - character tables for the Windows Arabic (101) layout.
//
// English -> Arabic follows the physical key + shift state. For example the
// English letter 'b' is produced by pressing B, which types لا (lam + alef)
// on the Arabic layout, while 'B' (Shift+B) types لآ (lam + alef with madda).
//
// Arabic -> English is the inverse mapping. ASCII characters are deliberately
// left untouched in this direction: Arabic text can legitimately contain
// characters such as '/', '[' or ']', and transliterating those to the English
// keys that would produce them (L, F, D) would corrupt URLs and code.
#include "mapping.h"

#include <cstddef>

namespace aren {
namespace {

struct MapEntry {
    wchar_t from;
    const wchar_t* to;
};

// Physical key -> Arabic (101) output. Sorted is not required; lookups scan.
const MapEntry kEnglishToArabic[] = {
    // Top letter row
    {L'q', L"\u0636"},  // ض
    {L'w', L"\u0635"},  // ص
    {L'e', L"\u062B"},  // ث
    {L'r', L"\u0642"},  // ق
    {L't', L"\u0641"},  // ف
    {L'y', L"\u063A"},  // غ
    {L'u', L"\u0639"},  // ع
    {L'i', L"\u0647"},  // ه
    {L'o', L"\u062E"},  // خ
    {L'p', L"\u062D"},  // ح

    // Home row
    {L'a', L"\u0634"},  // ش
    {L's', L"\u0633"},  // س
    {L'd', L"\u064A"},  // ي
    {L'f', L"\u0628"},  // ب
    {L'g', L"\u0644"},  // ل
    {L'h', L"\u0627"},  // ا
    {L'j', L"\u062A"},  // ت
    {L'k', L"\u0646"},  // ن
    {L'l', L"\u0645"},  // م

    // Bottom row
    {L'z', L"\u0626"},  // ئ
    {L'x', L"\u0621"},  // ء
    {L'c', L"\u0624"},  // ؤ
    {L'v', L"\u0631"},  // ر
    {L'b', L"\u0644\u0627"},  // لا (ligature key)
    {L'n', L"\u0649"},  // ى
    {L'm', L"\u0629"},  // ة

    // Punctuation keys that carry Arabic letters
    {L';', L"\u0643"},  // ك
    {L'\'', L"\u0637"}, // ط
    {L',', L"\u0648"},  // و
    {L'.', L"\u0632"},  // ز
    {L'/', L"\u0638"},  // ظ
    {L'[', L"\u062C"},  // ج
    {L']', L"\u062F"},  // د
    {L'`', L"\u0630"},  // ذ

    // Shift states of the top letter row: diacritics and punctuation
    {L'Q', L"\u064E"},  // َ fatha
    {L'W', L"\u064B"},  // ً fathatan
    {L'E', L"\u064F"},  // ُ damma
    {L'R', L"\u064C"},  // ٌ dammatan
    {L'T', L"\u0644\u0625"},  // لإ (ligature key)
    {L'Y', L"\u0625"},  // إ
    {L'U', L"\u2018"},  // ‘
    {L'I', L"\u00F7"},  // ÷
    {L'O', L"\u00D7"},  // ×
    {L'P', L"\u061B"},  // ؛

    // Shift states of the home row
    {L'A', L"\u0650"},  // ِ kasra
    {L'S', L"\u064D"},  // ٍ kasratan
    {L'D', L"]"},
    {L'F', L"["},
    {L'G', L"\u0644\u0623"},  // لأ (ligature key)
    {L'H', L"\u0623"},  // أ
    {L'J', L"\u0640"},  // ـ tatweel
    {L'K', L"\u060C"},  // ،
    {L'L', L"/"},

    // Shift states of the bottom row
    {L'Z', L"~"},
    {L'X', L"\u0652"},  // ْ sukun
    {L'C', L"}"},
    {L'V', L"{"},
    {L'B', L"\u0644\u0622"},  // لآ (ligature key)
    {L'N', L"\u0622"},  // آ
    {L'M', L"\u2019"},  // ’

    // Shift+` types shadda on the Arabic layout.
    {L'~', L"\u0651"},  // ّ shadda
};

// Multi-character Arabic ligatures; must be tried before single characters.
struct LigatureEntry {
    const wchar_t* from;
    const wchar_t* to;
};

const LigatureEntry kArabicLigatures[] = {
    {L"\u0644\u0627", L"b"},  // لا
    {L"\u0644\u0622", L"B"},  // لآ
    {L"\u0644\u0623", L"G"},  // لأ
    {L"\u0644\u0625", L"T"},  // لإ
};

// Arabic output -> English key. Arabic punctuation is mapped to its ASCII
// equivalent (، -> ',', ؛ -> ';', ؟ -> '?') rather than to the English key
// that happens to sit under it, which is what users expect from text.
const MapEntry kArabicToEnglish[] = {
    {L'\u0636', L"q"},  // ض
    {L'\u0635', L"w"},  // ص
    {L'\u062B', L"e"},  // ث
    {L'\u0642', L"r"},  // ق
    {L'\u0641', L"t"},  // ف
    {L'\u063A', L"y"},  // غ
    {L'\u0639', L"u"},  // ع
    {L'\u0647', L"i"},  // ه
    {L'\u062E', L"o"},  // خ
    {L'\u062D', L"p"},  // ح

    {L'\u0634', L"a"},  // ش
    {L'\u0633', L"s"},  // س
    {L'\u064A', L"d"},  // ي
    {L'\u0628', L"f"},  // ب
    {L'\u0644', L"g"},  // ل
    {L'\u0627', L"h"},  // ا
    {L'\u062A', L"j"},  // ت
    {L'\u0646', L"k"},  // ن
    {L'\u0645', L"l"},  // م

    {L'\u0626', L"z"},  // ئ
    {L'\u0621', L"x"},  // ء
    {L'\u0624', L"c"},  // ؤ
    {L'\u0631', L"v"},  // ر
    {L'\u0649', L"n"},  // ى
    {L'\u0629', L"m"},  // ة

    {L'\u0643', L";"},  // ك
    {L'\u0637', L"'"},  // ط
    {L'\u0648', L","},  // و
    {L'\u0632', L"."},  // ز
    {L'\u0638', L"/"},  // ظ
    {L'\u062C', L"["},  // ج
    {L'\u062F', L"]"},  // د
    {L'\u0630', L"`"},  // ذ

    {L'\u064E', L"Q"},  // َ
    {L'\u064B', L"W"},  // ً
    {L'\u064F', L"E"},  // ُ
    {L'\u064C', L"R"},  // ٌ
    {L'\u0625', L"Y"},  // إ
    {L'\u2018', L"U"},  // ‘
    {L'\u00F7', L"I"},  // ÷
    {L'\u00D7', L"O"},  // ×
    {L'\u061B', L";"},  // ؛ (Arabic semicolon -> ASCII semicolon)

    {L'\u0650', L"A"},  // ِ
    {L'\u064D', L"S"},  // ٍ
    {L'\u0623', L"H"},  // أ
    {L'\u0640', L"J"},  // ـ
    {L'\u060C', L","},  // ، (Arabic comma -> ASCII comma)

    {L'\u0652', L"X"},  // ْ
    {L'\u0651', L"~"},  // ّ shadda (Shift+`)
    {L'\u0622', L"N"},  // آ
    {L'\u2019', L"M"},  // ’
    {L'\u061F', L"?"},  // ؟
};

const wchar_t* LookupSingle(const MapEntry* table, std::size_t count, wchar_t key) {
    for (std::size_t i = 0; i < count; ++i) {
        if (table[i].from == key) {
            return table[i].to;
        }
    }
    return nullptr;
}

const wchar_t* LookupSingleEnglish(wchar_t key) {
    return LookupSingle(kEnglishToArabic, sizeof(kEnglishToArabic) / sizeof(kEnglishToArabic[0]), key);
}

const wchar_t* LookupSingleArabic(wchar_t key) {
    return LookupSingle(kArabicToEnglish, sizeof(kArabicToEnglish) / sizeof(kArabicToEnglish[0]), key);
}

bool IsLatinLetter(wchar_t c) {
    return (c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z');
}

bool IsArabicLetter(wchar_t c) {
    // Arabic, Arabic Supplement, Arabic Extended-A/B, presentation forms.
    return (c >= 0x0600 && c <= 0x06FF) ||
           (c >= 0x0750 && c <= 0x077F) ||
           (c >= 0x08A0 && c <= 0x08FF) ||
           (c >= 0xFB50 && c <= 0xFDFF) ||
           (c >= 0xFE70 && c <= 0xFEFF);
}

}  // namespace

std::wstring ToArabic(const std::wstring& text) {
    std::wstring out;
    out.reserve(text.size() + text.size() / 4);
    for (wchar_t c : text) {
        const wchar_t* mapped = LookupSingleEnglish(c);
        if (mapped != nullptr) {
            out.append(mapped);
        } else {
            out.push_back(c);
        }
    }
    return out;
}

std::wstring ToEnglish(const std::wstring& text) {
    std::wstring out;
    out.reserve(text.size());

    constexpr std::size_t kLigatureCount =
        sizeof(kArabicLigatures) / sizeof(kArabicLigatures[0]);

    for (std::size_t i = 0; i < text.size();) {
        bool matched = false;

        // Ligatures are two characters and must win over the single ل below.
        if (i + 1 < text.size()) {
            for (std::size_t l = 0; l < kLigatureCount; ++l) {
                const wchar_t* from = kArabicLigatures[l].from;
                if (text[i] == from[0] && text[i + 1] == from[1]) {
                    out.append(kArabicLigatures[l].to);
                    i += 2;
                    matched = true;
                    break;
                }
            }
        }
        if (matched) {
            continue;
        }

        const wchar_t* mapped = LookupSingleArabic(text[i]);
        if (mapped != nullptr) {
            out.append(mapped);
        } else {
            out.push_back(text[i]);
        }
        ++i;
    }
    return out;
}

Direction DetectDirection(const std::wstring& text) {
    int arabic = 0;
    int latin = 0;
    for (wchar_t c : text) {
        if (IsArabicLetter(c)) {
            ++arabic;
        } else if (IsLatinLetter(c)) {
            ++latin;
        }
    }
    // A strict majority of Arabic means the user meant to type Arabic.
    return arabic > latin ? Direction::ArabicToEnglish : Direction::EnglishToArabic;
}

std::wstring Convert(const std::wstring& text, Direction* direction) {
    const Direction dir = DetectDirection(text);
    if (direction != nullptr) {
        *direction = dir;
    }
    return dir == Direction::ArabicToEnglish ? ToEnglish(text) : ToArabic(text);
}

}  // namespace aren
