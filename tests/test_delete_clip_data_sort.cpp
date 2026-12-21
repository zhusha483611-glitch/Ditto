#include "DeleteClipDataSort.h"
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

struct Row
{
	int m_DatalID, m_lID;
	std::string m_Desc, m_quickPasteText;
	int m_createdDateTime, m_lastUsedDateTime;
	std::string m_clipboardFormat;
	int m_dataSize;
};

int main()
{
	std::vector<Row> rows = {
		{2, 11, "b", "a", 2, 1, "PNG", 20},
		{1, 11, "b", "a", 2, 1, "BMP", 30},
		{3, 10, "a", "z", 1, 2, "RTF", 10}
	};
	DeleteClipDataSort sort;
	const auto expect = [&](int column, int first, int second, int third) {
		assert(sort.Click(column));
		sort.Apply(rows);
		assert(rows[0].m_DatalID == first && rows[1].m_DatalID == second && rows[2].m_DatalID == third);
	};
	expect(0, 1,2,3);
	expect(1, 1,2,3);
	expect(1, 3,1,2);
	expect(2, 3,1,2);
	assert(!sort.Click(7));
	expect(2, 1,2,3);
	expect(3, 1,2,3);
	expect(4, 3,1,2);
	expect(5, 3,2,1);
	expect(6, 1,2,3);
	expect(6, 3,2,1);
	expect(2, 3,1,2);
	DeleteClipDataSort otherWindow;
	assert(otherWindow.Click(2));
	otherWindow.Apply(rows);
	assert(rows.front().m_DatalID == 3);
	std::puts("delete clip data sort passed");
}
