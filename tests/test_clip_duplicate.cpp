// g++ -std=c++17 -Wall -Wextra -I src tests/test_clip_duplicate.cpp -o /tmp/opencode/test_clip_duplicate
#include "../src/ClipDuplicate.h"
#include <cstdio>
#include <string>
#include <string_view>

using namespace ClipDuplicate;
using namespace std::string_view_literals;

static int g_failures = 0;
#define CHECK_TRUE(cond) do { \
	if (!(cond)) { \
		++g_failures; \
		std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
	} \
} while (0)

static void test_unadjusted_and_binary_data_keep_every_byte()
{
	std::string scratch = "unused";
	const auto bytes = "\\rsid1 \0tail"sv;
	for (auto kind : { DataKind::Raw, DataKind::Text, DataKind::UnicodeText, DataKind::Rtf })
	{
		const auto result = ComparableData(bytes, kind, false, scratch);
		CHECK_TRUE(result == bytes && result.data() == bytes.data());
	}
	const auto raw = ComparableData(bytes, DataKind::Raw, true, scratch);
	CHECK_TRUE(raw == bytes && raw.data() == bytes.data());
	CHECK_TRUE(scratch == "unused");
}

static void test_text_includes_only_the_first_complete_terminator()
{
	std::string scratch = "unused";
	const auto ansi = "abc\0pad\0"sv;
	const auto text = ComparableData(ansi, DataKind::Text, true, scratch);
	CHECK_TRUE(text == "abc\0"sv && text.data() == ansi.data());
	CHECK_TRUE(ComparableData("\0x"sv, DataKind::Text, true, scratch) == "\0"sv);
	CHECK_TRUE(ComparableData("abc", DataKind::Text, true, scratch) == "abc");

	// 第 1、2 字节跨越两个 UTF-16 码元，不能算作终止符。
	const auto utf16 = "A\0\0B\0\0x"sv;
	const auto wide = ComparableData(utf16, DataKind::UnicodeText, true, scratch);
	CHECK_TRUE(wide == "A\0\0B\0\0"sv && wide.data() == utf16.data());
	CHECK_TRUE(ComparableData("A\0\0"sv, DataKind::UnicodeText, true, scratch) == "A\0\0"sv);
	CHECK_TRUE(ComparableData("\0\0x"sv, DataKind::UnicodeText, true, scratch) == "\0\0"sv);
	CHECK_TRUE(ComparableData({}, DataKind::UnicodeText, true, scratch).empty());
	CHECK_TRUE(scratch == "unused");
}

static void test_rtf_matches_legacy_crc_bytes()
{
	std::string scratch;
	const auto rtf = [&scratch](std::string_view bytes) {
		return ComparableData(bytes, DataKind::Rtf, true, scratch);
	};
	CHECK_TRUE(rtf("a{\\*\\datastore {nested}}b{\\*\\datastore c}") == "ab{\\*\\datastore c}");
	CHECK_TRUE(rtf("{\\*\\datastore {nested}") == "{\\*\\datastore {nested}");
	CHECK_TRUE(rtf("{\\rsid12\\rsid3\\insrsid4 text\\mdispDef1}") == "{ text}");
	CHECK_TRUE(rtf("\\rsidName\\insrsid-2\\mdispDef1") == "\\rsidName\\insrsid-2");
	const auto escaped = R"(\\rsid12 \\insrsid3 \\mdispDef1)"sv;
	CHECK_TRUE(rtf(escaped) == escaped);
	CHECK_TRUE(rtf("a\\rsid123") == "a\\rsid123");
	CHECK_TRUE(rtf("a\\rsid123 "sv.substr(0, 9)) == "a\\rsid123");
	CHECK_TRUE(rtf("a\\insrsid7\0 "sv) == "a\\insrsid7");
	CHECK_TRUE(rtf("a\0b\\rsid1 "sv) == "a");
	CHECK_TRUE(rtf({}).empty());
}

static void test_format_equality_requires_exact_name_and_normalized_bytes()
{
	CHECK_TRUE(!FormatEqual(L"CF_TEXT", "a", L"cf_text", "a", DataKind::Text, true));
	CHECK_TRUE(!FormatEqual(L"bin", "a\0b"sv, L"bin", "a\0c"sv, DataKind::Raw, true));
	CHECK_TRUE(!FormatEqual(L"CF_TEXT", "a", L"CF_TEXT", "a\0"sv, DataKind::Text, true));
	CHECK_TRUE(FormatEqual(L"CF_TEXT", "a\0x"sv, L"CF_TEXT", "a\0y"sv, DataKind::Text, true));
	CHECK_TRUE(!FormatEqual(L"CF_TEXT", "a\0x"sv, L"CF_TEXT", "a\0y"sv, DataKind::Text, false));

	const auto name = L"Rich Text Format"sv;
	const auto first = "{\\rtf1\\rsid123 text{\\*\\datastore hidden}}\0pad"sv;
	const auto second = "{\\rtf1\\insrsid7 text\\mdispDef1}"sv;
	CHECK_TRUE(FormatEqual(name, first, name, second, DataKind::Rtf, true));
	CHECK_TRUE(!FormatEqual(name, first, name, second, DataKind::Rtf, false));
	CHECK_TRUE(!FormatEqual(name, first, name, "{\\rtf1 other}", DataKind::Rtf, true));
	CHECK_TRUE(!FormatEqual(name, "a", name, "a\\rsid123", DataKind::Rtf, true));
	CHECK_TRUE(!FormatEqual(name, "a", name, "a\\insrsid7\0 "sv, DataKind::Rtf, true));
}

static void test_order_update_requires_the_returned_id_and_completion()
{
	struct Rows
	{
		int id;
		int remaining;
		bool eof() const { return remaining == 0; }
		int getIntField(int) const { return id; }
		void nextRow() { --remaining; }
	};

	Rows matched{12, 1};
	CHECK_TRUE(FinishOrderUpdate(matched, 12) && matched.eof());
	Rows different{13, 1};
	CHECK_TRUE(!FinishOrderUpdate(different, 12) && different.eof());
	Rows empty{12, 0};
	CHECK_TRUE(!FinishOrderUpdate(empty, 12) && empty.eof());
}

int main()
{
	test_unadjusted_and_binary_data_keep_every_byte();
	test_text_includes_only_the_first_complete_terminator();
	test_rtf_matches_legacy_crc_bytes();
	test_format_equality_requires_exact_name_and_normalized_bytes();
	test_order_update_requires_the_returned_id_and_completion();
	if (g_failures != 0)
		return 1;
	std::puts("All clip duplicate tests passed");
	return 0;
}
