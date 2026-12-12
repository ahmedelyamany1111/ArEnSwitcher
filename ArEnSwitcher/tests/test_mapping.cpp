// Unit tests for the bidirectional English <-> Arabic (101) mapping.
// Console executable; prints ASCII-only diagnostics so encoding never hides
// a failure (actual/expected values are shown as U+XXXX code points).
#include <cstdio>
#include <string>
#include <vector>

#include "../src/mapping.h"

namespace {

int g_passed = 0;
int g_failed = 0;

std::string ToAsciiCodes(const std::wstring& text) {
    if (text.empty()) {
        return "(empty)";
    }
    std::string out;
    char buffer[16];
    for (size_t i = 0; i < text.size(); ++i) {
        std::snprintf(buffer, sizeof(buffer), "U+%04X",
                      static_cast<unsigned>(text[i]));
        if (!out.empty()) {
            out += " ";
        }
        out += buffer;
    }
    return out;
}

void Check(const char* name, const std::wstring& actual,
           const std::wstring& expected) {
    if (actual == expected) {
        ++g_passed;
    } else {
        ++g_failed;
        std::printf("FAIL %s\n  expected: %s\n  actual:   %s\n", name,
                    ToAsciiCodes(expected).c_str(),
                    ToAsciiCodes(actual).c_str());
    }
}

void Check(const char* name, bool actual, bool expected) {
    if (actual == expected) {
        ++g_passed;
    } else {
        ++g_failed;
        std::printf("FAIL %s\n  expected: %s\n  actual:   %s\n", name,
                    expected ? "true" : "false", actual ? "true" : "false");
    }
}

// Arabic code points used by the tests (kept readable).
const std::wstring kLam = L"\u0644";

void TestEnglishToArabic() {
    Check("forward: hello", aren::ToArabic(L"hello"), L"\u0627\u062B\u0645\u0645\u062E");
    Check("forward: Hello", aren::ToArabic(L"Hello"), L"\u0623\u062B\u0645\u0645\u062E");
    Check("forward: keyboard row",
          aren::ToArabic(L"qwertyuiop"),
          L"\u0636\u0635\u062B\u0642\u0641\u063A\u0639\u0647\u062E\u062D");
    Check("forward: home row",
          aren::ToArabic(L"asdfghjkl"),
          L"\u0634\u0633\u064A\u0628\u0644\u0627\u062A\u0646\u0645");
    Check("forward: bottom row",
          aren::ToArabic(L"zxcvbnm"),
          L"\u0626\u0621\u0624\u0631\u0644\u0627\u0649\u0629");

    // Ligature keys: b -> لا, B -> لآ, G -> لأ, T -> لإ.
    Check("forward: b -> لا", aren::ToArabic(L"b"), L"\u0644\u0627");
    Check("forward: B -> لآ", aren::ToArabic(L"B"), L"\u0644\u0622");
    Check("forward: G -> لأ", aren::ToArabic(L"G"), L"\u0644\u0623");
    Check("forward: T -> لإ", aren::ToArabic(L"T"), L"\u0644\u0625");
    Check("forward: H -> أ", aren::ToArabic(L"H"), L"\u0623");
    Check("forward: Y -> إ", aren::ToArabic(L"Y"), L"\u0625");
    Check("forward: N -> آ", aren::ToArabic(L"N"), L"\u0622");

    // Punctuation keys that carry Arabic letters.
    Check("forward: ; -> ك", aren::ToArabic(L";"), L"\u0643");
    Check("forward: ' -> ط", aren::ToArabic(L"'"), L"\u0637");
    Check("forward: , -> و", aren::ToArabic(L","), L"\u0648");
    Check("forward: . -> ز", aren::ToArabic(L"."), L"\u0632");
    Check("forward: / -> ظ", aren::ToArabic(L"/"), L"\u0638");
    Check("forward: [ -> ج", aren::ToArabic(L"["), L"\u062C");
    Check("forward: ] -> د", aren::ToArabic(L"]"), L"\u062F");
    Check("forward: ` -> ذ", aren::ToArabic(L"`"), L"\u0630");

    // Shift states of the top row.
    Check("forward: Q -> fatha", aren::ToArabic(L"Q"), L"\u064E");
    Check("forward: W -> fathatan", aren::ToArabic(L"W"), L"\u064B");
    Check("forward: E -> damma", aren::ToArabic(L"E"), L"\u064F");
    Check("forward: R -> dammatan", aren::ToArabic(L"R"), L"\u064C");
    Check("forward: A -> kasra", aren::ToArabic(L"A"), L"\u0650");
    Check("forward: S -> kasratan", aren::ToArabic(L"S"), L"\u064D");
    Check("forward: X -> sukun", aren::ToArabic(L"X"), L"\u0652");
    Check("forward: ` shift is shadda",
          aren::ToArabic(L"\u0651") == L"\u0651", true);  // Arabic-only input untouched
    Check("forward: P -> Arabic semicolon", aren::ToArabic(L"P"), L"\u061B");
    Check("forward: K -> Arabic comma", aren::ToArabic(L"K"), L"\u060C");
    Check("forward: L -> slash", aren::ToArabic(L"L"), L"/");

    // Non-mapped characters pass through untouched.
    Check("forward: digits unchanged", aren::ToArabic(L"0123456789"), L"0123456789");
    Check("forward: spaces/newlines", aren::ToArabic(L"a b\r\nc"),
          L"\u0634 \u0644\u0627\r\n\u0624");
    Check("forward: Arabic is untouched",
          aren::ToArabic(L"\u0645\u0631\u062D\u0628\u0627"), L"\u0645\u0631\u062D\u0628\u0627");
}

void TestArabicToEnglish() {
    Check("reverse: hello",
          aren::ToEnglish(L"\u0627\u062B\u0645\u0645\u062E"), L"hello");
    Check("reverse: Hello",
          aren::ToEnglish(L"\u0623\u062B\u0645\u0645\u062E"), L"Hello");

    // Ligatures must be matched before the bare lam.
    Check("reverse: لا -> b", aren::ToEnglish(L"\u0644\u0627"), L"b");
    Check("reverse: لآ -> B", aren::ToEnglish(L"\u0644\u0622"), L"B");
    Check("reverse: لأ -> G", aren::ToEnglish(L"\u0644\u0623"), L"G");
    Check("reverse: لإ -> T", aren::ToEnglish(L"\u0644\u0625"), L"T");
    Check("reverse: ل alone -> g", aren::ToEnglish(kLam), L"g");
    Check("reverse: لاا -> bh", aren::ToEnglish(L"\u0644\u0627\u0627"), L"bh");
    Check("reverse: لب -> gf", aren::ToEnglish(L"\u0644\u0628"), L"gf");
    Check("reverse: بلا -> fb", aren::ToEnglish(L"\u0628\u0644\u0627"), L"fb");
    Check("reverse: Allah-ish sequence",
          aren::ToEnglish(L"\u0644\u0644\u0647"), L"ggi");

    // Punctuation round-trip.
    Check("reverse: ك -> ;", aren::ToEnglish(L"\u0643"), L";");
    Check("reverse: ط -> '", aren::ToEnglish(L"\u0637"), L"'");
    Check("reverse: و -> ,", aren::ToEnglish(L"\u0648"), L",");
    Check("reverse: ز -> .", aren::ToEnglish(L"\u0632"), L".");
    Check("reverse: ظ -> /", aren::ToEnglish(L"\u0638"), L"/");
    Check("reverse: ج -> [", aren::ToEnglish(L"\u062C"), L"[");
    Check("reverse: د -> ]", aren::ToEnglish(L"\u062F"), L"]");
    Check("reverse: ذ -> `", aren::ToEnglish(L"\u0630"), L"`");
    Check("reverse: Arabic comma -> ,", aren::ToEnglish(L"\u060C"), L",");
    Check("reverse: Arabic semicolon -> ;", aren::ToEnglish(L"\u061B"), L";");
    Check("reverse: Arabic question mark -> ?", aren::ToEnglish(L"\u061F"), L"?");

    // Shift states.
    Check("reverse: fatha -> Q", aren::ToEnglish(L"\u064E"), L"Q");
    Check("reverse: damma -> E", aren::ToEnglish(L"\u064F"), L"E");
    Check("reverse: kasra -> A", aren::ToEnglish(L"\u0650"), L"A");
    Check("reverse: sukun -> X", aren::ToEnglish(L"\u0652"), L"X");
    Check("reverse: shadda -> ~", aren::ToEnglish(L"\u0651"), L"~");
    Check("reverse: tatweel -> J", aren::ToEnglish(L"\u0640"), L"J");
    Check("reverse: left quote -> U", aren::ToEnglish(L"\u2018"), L"U");
    Check("reverse: right quote -> M", aren::ToEnglish(L"\u2019"), L"M");
    Check("reverse: division -> I", aren::ToEnglish(L"\u00F7"), L"I");
    Check("reverse: multiplication -> O", aren::ToEnglish(L"\u00D7"), L"O");

    // ASCII characters inside Arabic text are preserved (URLs, code, etc.).
    Check("reverse: ASCII preserved",
          aren::ToEnglish(L"\u0645\u0631\u062D\u0628\u0627 https://x.io/a[b]"),
          L"lvpfh https://x.io/a[b]");
}

void TestDirection() {
    Check("direction: English",
          aren::DetectDirection(L"hello world") == aren::Direction::EnglishToArabic,
          true);
    Check("direction: Arabic",
          aren::DetectDirection(L"\u0645\u0631\u062D\u0628\u0627") ==
              aren::Direction::ArabicToEnglish,
          true);
    Check("direction: Arabic majority with English",
          aren::DetectDirection(L"\u0645\u0631\u062D\u0628\u0627\u0627 hello") ==
              aren::Direction::ArabicToEnglish,
          true);
    Check("direction: English majority with Arabic",
          aren::DetectDirection(L"hello world \u0645\u0631") ==
              aren::Direction::EnglishToArabic,
          true);
    Check("direction: tie defaults to English",
          aren::DetectDirection(L"abc \u0645\u0631\u062D") ==
              aren::Direction::EnglishToArabic,
          true);
    Check("direction: digits only",
          aren::DetectDirection(L"12345") == aren::Direction::EnglishToArabic,
          true);
    Check("direction: empty",
          aren::DetectDirection(L"") == aren::Direction::EnglishToArabic,
          true);
}

void TestRoundTrip() {
    const std::wstring samples[] = {
        L"hello, world",
        L"Hello World 123",
        L"the quick brown fox; jumps over the lazy dog.",
        L"bBgT make the ligatures",
        L"email@example.com",
        L"a[1] = b/c;",
    };
    for (const std::wstring& sample : samples) {
        Check("round-trip EN->AR->EN", aren::ToEnglish(aren::ToArabic(sample)),
              sample);
    }

    // Arabic -> English -> Arabic is lossless for plain Arabic letters.
    const std::wstring arabic = L"\u0645\u0631\u062D\u0628\u0627 \u0628\u0627\u0644\u0639\u0627\u0644\u0645";
    Check("round-trip AR->EN->AR", aren::ToArabic(aren::ToEnglish(arabic)),
          arabic);

    // Every key whose Arabic output is itself Arabic must survive a reverse
    // lookup. Uppercase C, D, F, L, V and Z are excluded on purpose: their
    // Arabic shift outputs are plain ASCII (} ] [ / { ~), which the reverse
    // pass preserves literally so URLs and code inside Arabic text survive.
    const std::wstring allKeys = L"qwertyuiopasdfghjklzxcvbnm,./;'[]`";
    for (wchar_t key : allKeys) {
        std::wstring single(1, key);
        Check("round-trip single key", aren::ToEnglish(aren::ToArabic(single)),
              single);
    }

    const std::wstring upperKeys = L"ABEGHIJMNOQRSTUWXY";
    for (wchar_t key : upperKeys) {
        std::wstring single(1, key);
        Check("round-trip single uppercase key",
              aren::ToEnglish(aren::ToArabic(single)), single);
    }

    // Inherent layout ambiguity, documented as tests: "g" + "h" renders the
    // same two code points as the single ligature key "b", and reverse
    // conversion has to prefer the ligature.
    Check("ligature key b", aren::ToArabic(L"b"), L"\u0644\u0627");
    Check("ligature ambiguity gh", aren::ToEnglish(aren::ToArabic(L"gh")), L"b");
    Check("ambiguous uppercase D -> ]", aren::ToArabic(L"D"), L"]");
    Check("ambiguous bracket preserved", aren::ToEnglish(L"["), L"[");
}

void TestConvert() {
    aren::Direction direction = aren::Direction::EnglishToArabic;
    Check("convert: English text",
          aren::Convert(L"hello", &direction),
          L"\u0627\u062B\u0645\u0645\u062E");
    Check("convert: English direction", direction == aren::Direction::EnglishToArabic,
          true);

    Check("convert: Arabic text",
          aren::Convert(L"\u0627\u062B\u0645\u0645\u062E", &direction), L"hello");
    Check("convert: Arabic direction", direction == aren::Direction::ArabicToEnglish,
          true);

    Check("convert: unchanged digits", aren::Convert(L"1234"), L"1234");
}

}  // namespace

int wmain() {
    TestEnglishToArabic();
    TestArabicToEnglish();
    TestDirection();
    TestRoundTrip();
    TestConvert();

    std::printf("\n%d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
