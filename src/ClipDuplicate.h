#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace ClipDuplicate
{
	enum class DataKind { Raw, Text, UnicodeText, Rtf };

	inline std::wstring CandidateSql(int crc, int recentId)
	{
		auto sql = L"SELECT lID FROM Main WHERE bIsGroup = 0 AND CRC = " + std::to_wstring(crc);
		if (recentId >= 0)
			sql += L" AND lID = " + std::to_wstring(recentId);
		return sql + L" ORDER BY lID";
	}

	inline std::wstring UpdateOrderSql(int candidateId, int crc,
		long long formatCount, long long maxDataId)
	{
		// Data 只删不改，新增行使用自增 ID。删除会减少行数，等量替换也会增大最大 ID。
		return L"UPDATE Main SET clipOrder = (SELECT COALESCE(MAX(clipOrder), 0) + 1 FROM Main) "
			L"WHERE lID = " + std::to_wstring(candidateId) + L" AND CRC = " + std::to_wstring(crc) +
			L" AND bIsGroup = 0 AND (" + std::to_wstring(formatCount) + L", " + std::to_wstring(maxDataId) +
			L") = (SELECT COUNT(*), MAX(lID) FROM Data WHERE lParentID = Main.lID) RETURNING lID, clipOrder";
	}

	template<class Query>
	bool FinishOrderUpdate(Query& rows, int candidateId)
	{
		if (rows.eof())
			return false;
		const bool matched = rows.getIntField(0) == candidateId;
		// 主键最多返回一行，必须再步进到 SQLITE_DONE 才能确认写入成功。
		rows.nextRow();
		return matched && rows.eof();
	}

	inline void NormalizeRtf(std::string& value)
	{
		// 沿用旧 CRC 的规则，只删除第一个完整的 datastore 段。
		const auto sectionStart = value.find("{\\*\\datastore");
		if (sectionStart != std::string::npos)
		{
			std::size_t depth = 1;
			for (auto pos = sectionStart + 1; pos < value.size(); ++pos)
			{
				if (value[pos] == '{')
					++depth;
				else if (value[pos] == '}' && --depth == 0)
				{
					value.erase(sectionStart, pos - sectionStart + 1);
					break;
				}
			}
		}

		const auto removeParam = [&value](std::string_view param, bool trailingDigits) {
			std::size_t start = 0;
			while ((start = value.find(param, start)) != std::string::npos)
			{
				if (start > 0 && value[start - 1] == '\\')
				{
					++start;
					continue;
				}
				const auto afterParam = start + param.size();
				auto end = afterParam;
				if (trailingDigits)
				{
					// 数字后必须有非数字字符，旧 CRC 会保留末尾的数字参数。
					end = value.find_first_not_of("0123456789", afterParam);
					if (end == std::string::npos)
						break;
					if (end == afterParam)
					{
						++start;
						continue;
					}
				}
				value.erase(start, end - start);
			}
		};
		removeParam("\\rsid", true);
		removeParam("\\insrsid", true);
		removeParam("\\mdispDef1", false);
	}

	// 返回的视图借用 data，只有调整后的 RTF 借用 scratch。
	inline std::string_view ComparableData(std::string_view data, DataKind kind, bool adjustCrc,
		std::string& scratch)
	{
		if (!adjustCrc)
			return data;

		if (kind == DataKind::Rtf)
		{
			scratch.assign(data.substr(0, data.find('\0')));
			NormalizeRtf(scratch);
			return scratch;
		}
		if (kind == DataKind::Text)
		{
			const auto end = data.find('\0');
			if (end != std::string_view::npos)
				return data.substr(0, end + 1);
		}
		else if (kind == DataKind::UnicodeText)
		{
			for (std::size_t pos = 0; pos + 1 < data.size(); pos += 2)
			{
				if (data[pos] == '\0' && data[pos + 1] == '\0')
					return data.substr(0, pos + 2);
			}
		}
		return data;
	}

	inline bool FormatEqual(std::wstring_view incomingName, std::string_view incoming,
		std::wstring_view storedName, std::string_view stored, DataKind kind, bool adjustCrc)
	{
		if (incomingName != storedName)
			return false;

		std::string incomingScratch, storedScratch;
		return ComparableData(incoming, kind, adjustCrc, incomingScratch) ==
			ComparableData(stored, kind, adjustCrc, storedScratch);
	}
}
