#pragma once

#include <algorithm>
#include <vector>

class DeleteClipDataSort
{
public:
	bool Click(int column)
	{
		if (column < 0 || column > 6)
			return false;
		m_descending = column != m_column || !m_descending;
		m_column = column;
		return true;
	}

	template<class Row>
	void Apply(std::vector<Row>& rows) const
	{
		const auto by = [&](auto field) {
			std::sort(rows.begin(), rows.end(), [&](const Row& a, const Row& b) {
				if (a.*field == b.*field)
					return a.m_DatalID < b.m_DatalID;
				return m_descending ? a.*field > b.*field : a.*field < b.*field;
			});
		};
		switch (m_column)
		{
		case 0: by(&Row::m_lID); break;
		case 1: by(&Row::m_Desc); break;
		case 2: by(&Row::m_quickPasteText); break;
		case 3: by(&Row::m_createdDateTime); break;
		case 4: by(&Row::m_lastUsedDateTime); break;
		case 5: by(&Row::m_clipboardFormat); break;
		case 6: by(&Row::m_dataSize); break;
		}
	}

private:
	int m_column = -1;
	bool m_descending = true;
};
