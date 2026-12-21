#include "ListQueryBuilder.h"
#include "ClipDuplicate.h"
#include "sqlite/sqlite3mc_amalgamation.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace ListQuery;

static sqlite3* db;
static int g_failures = 0;
#define CHECK_TRUE(condition) do { \
	if (!(condition)) { \
		++g_failures; \
		std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
	} \
} while (0)

// 测试数据和查询均为 ASCII，避免依赖 Windows 的 wchar_t 宽度。
static std::vector<int> Query(const std::wstring& sql)
{
	std::vector<int> ids;
	const auto collect = [](void* rows, int, char** values, char**) {
		static_cast<std::vector<int>*>(rows)->push_back(std::atoi(values[0]));
		return 0;
	};
	const std::string text(sql.begin(), sql.end());
	if (sqlite3_exec(db, text.c_str(), collect, &ids, nullptr) != SQLITE_OK)
	{
		std::fprintf(stderr, "%s\n%s\n", sqlite3_errmsg(db), text.c_str());
		std::abort();
	}
	return ids;
}

static void Expect(const BaseView& view, const std::vector<int>& ids)
{
	const auto sql = L"SELECT lID FROM Main WHERE " + view.filter + L" ORDER BY " + view.sort;
	CHECK_TRUE(Query(sql) == ids);
	for (size_t i = 0; i < ids.size(); ++i)
	{
		CHECK_TRUE(Query(sql + L" LIMIT 1 OFFSET " + std::to_wstring(i)) == std::vector<int>{ids[i]});
		const auto selection = BuildSelectionSql(view.filter, {ids[i]}, view.sort);
		CHECK_TRUE(Query(selection) == std::vector<int>{static_cast<int>(i)});
		CHECK_TRUE(Query(L"SELECT lID FROM (" + selection + L")") == std::vector<int>{ids[i]});
	}
}

static void TestCachedOrder()
{
	struct Row
	{
		int m_lID;
		bool m_bIsGroup;
		double m_stickyClipOrder, m_clipOrder, m_stickyClipGroupOrder, m_clipGroupOrder;
	};
	std::vector<Row> rows = {
		{12,true,-2147483647,NullOrder,2,0}, {3,false,-2147483647,10,1,1},
		{7,true,2,NullOrder,1,10}, {11,true,-2147483647,-2,2,0},
		{8,false,2,3,1,1}, {1,false,-2147483647,10,1,3}
	};
	const auto check = [&](bool grouped, const std::vector<int>& expected) {
		std::sort(rows.begin(), rows.end(), [grouped](const Row& a, const Row& b) {
			return RowBefore(a, b, grouped);
		});
		std::vector<int> actual;
		for (const auto& row : rows)
			actual.push_back(row.m_lID);
		CHECK_TRUE(actual == expected);
	};
	check(false, {8,7,1,3,11,12});
	check(true, {11,12,1,3,8,7});
	CHECK_TRUE(CanSortCache(rows, 6));
	CHECK_TRUE(!CanSortCache(rows, 7));
	rows[2].m_lID = -1;
	CHECK_TRUE(!CanSortCache(rows, 6));
}

static void TestMovesUseOrderingScope()
{
	Query(L"DELETE FROM Main; DELETE FROM Data;");
	Query(L"INSERT INTO Main (lID,bIsGroup,lParentID,lDontAutoDelete,stickyClipOrder,clipOrder,"
		L"stickyClipGroupOrder,clipGroupOrder,mText,lShortCut,QuickPasteText,lDate,lastPasteDate) VALUES "
		L"(201,0,-1,0,-2147483647,30,-2147483647,30,'match first',0,'',0,0),"
		L"(202,0,-1,0,-2147483647,20,-2147483647,20,'hidden middle',0,'',0,0),"
		L"(203,0,-1,0,-2147483647,10,-2147483647,10,'match last',0,'',0,0);");
	Query(L"INSERT INTO Data(lID,lParentID,strClipBoardFormat) VALUES "
		L"(5001,201,'CF_UNICODETEXT'),(5002,202,'CF_DIB'),(5003,203,'CF_TEXT');");

	const auto view = BaseViewSql(false, -1, false, true);
	const auto searchFilter = view.filter + L" AND " + LikePredicate(L"Main.mText", L"match");
	const auto typeFilter = view.filter + L" AND " + TypeFilterSql(ChipText);
	const std::vector<int> displayed = {201, 203};
	CHECK_TRUE(Query(L"SELECT lID FROM Main WHERE " + searchFilter + L" ORDER BY clipOrder DESC") == displayed);
	CHECK_TRUE(Query(L"SELECT lID FROM Main WHERE " + typeFilter + L" ORDER BY clipOrder DESC") == displayed);

	const std::vector<int> expectedAfterMove = {201, 203, 202};
	const auto moveUsingScope = [&](const std::wstring& scope)
	{
		const auto neighbors = Query(MoveNeighborsSql(scope, 203, false, false, true));
		if (neighbors.empty())
			return std::vector<int>{};
		const double nearestOrder = neighbors[0] == 202 ? 20 : 30;
		const std::optional<double> nextOrder = neighbors.size() > 1
			? std::optional<double>(neighbors[1] == 202 ? 20 : 30) : std::nullopt;
		double newOrder = 0;
		const auto move = PlanMove(neighbors[0], -1, nearestOrder, nextOrder, true, false, newOrder);
		CHECK_TRUE(move == Move::Update);
		if (move != Move::Update)
			return std::vector<int>{};
		Query(L"UPDATE Main SET clipOrder = " + std::to_wstring(newOrder) + L" WHERE lID = 203");
		return Query(L"SELECT lID FROM Main WHERE " + view.filter + L" ORDER BY " + view.sort);
	};
	const std::vector<int> visibleOnlyMove = {203, 201, 202};
	for (const auto& filter : {searchFilter, typeFilter})
	{
		CHECK_TRUE(Query(L"SELECT lID FROM Main WHERE " + filter + L" ORDER BY clipOrder DESC") == displayed);
		Query(L"UPDATE Main SET clipOrder = CASE lID WHEN 201 THEN 30 WHEN 202 THEN 20 ELSE 10 END");
		CHECK_TRUE(Query(MoveNeighborsSql(filter, 203, false, false, true)) == std::vector<int>{201});
		CHECK_TRUE(moveUsingScope(filter) == visibleOnlyMove);
		Query(L"UPDATE Main SET clipOrder = CASE lID WHEN 201 THEN 30 WHEN 202 THEN 20 ELSE 10 END");
		CHECK_TRUE(moveUsingScope(view.filter) == expectedAfterMove);
		CHECK_TRUE(Query(L"SELECT lID FROM Main WHERE " + filter + L" ORDER BY clipOrder DESC") == displayed);
	}
}

int main()
{
	TestCachedOrder();
	double value = 0;
	CHECK_TRUE(PlanMove(2, -1, 10, 14, true, false, value) == Move::Update && value == 12);
	CHECK_TRUE(PlanMove(2, -1, 10, 6, false, false, value) == Move::Update && value == 8);
	CHECK_TRUE(PlanMove(2, -1, 10, 10, false, false, value) == Move::Renumber);
	CHECK_TRUE(PlanMove(2, -1, 1.5, 1.5000000000000002, true, false, value) == Move::Renumber);
	CHECK_TRUE(PlanMove(2, -1, 0, 1, false, false, value) == Move::Renumber);
	CHECK_TRUE(PlanMove(2, -1, 1, std::nullopt, false, true, value) == Move::Renumber);
	CHECK_TRUE(PlanMove(2, -1, 1, std::nullopt, false, false, value) == Move::Update && value == 0);
	CHECK_TRUE(PlanMove(2, -1, NullOrder, std::nullopt, false, false, value) == Move::Renumber);
	CHECK_TRUE(PlanMove(2, -1, 9007199254740992.0, std::nullopt, true, false, value) == Move::Renumber);
	const int openResult = sqlite3_open(":memory:", &db);
	if (openResult != SQLITE_OK)
	{
		std::fprintf(stderr, "sqlite3_open failed (%d): %s\n", openResult,
			db ? sqlite3_errmsg(db) : "no database handle");
		if (db)
			sqlite3_close(db);
		return 1;
	}
	Query(L"CREATE TABLE Main(lID INTEGER PRIMARY KEY, CRC INTEGER, bIsGroup INTEGER, clipOrder REAL);"
		L"INSERT INTO Main VALUES (3,-9,0,2),(4,-9,1,1),(7,-9,0,5),(8,0,0,6)");
	CHECK_TRUE(Query(ClipDuplicate::CandidateSql(-9, -1)) == std::vector<int>({3,7}));
	CHECK_TRUE(Query(ClipDuplicate::CandidateSql(-9, 7)) == std::vector<int>{7});
	CHECK_TRUE(Query(ClipDuplicate::CandidateSql(-9, 8)).empty());
	CHECK_TRUE(Query(ClipDuplicate::CandidateSql(0, 8)) == std::vector<int>{8});
	Query(L"CREATE TABLE Data(lID INTEGER PRIMARY KEY AUTOINCREMENT, lParentID INTEGER, strClipBoardFormat TEXT);"
		L"INSERT INTO Data(lID,lParentID) VALUES(4294967296,7),(4294967297,7)");
	Query(L"UPDATE Main SET clipOrder = 11.500000238418579 WHERE lID = 3");
	const auto update = ClipDuplicate::UpdateOrderSql(7, -9, 2, 4294967297LL);
	CHECK_TRUE(Query(update) == std::vector<int>{7});
	CHECK_TRUE(Query(L"SELECT lID FROM Main WHERE clipOrder = 12.500000238418579") == std::vector<int>{7});
	Query(L"DELETE FROM Data WHERE lID = 4294967296");
	CHECK_TRUE(Query(update).empty());
	Query(L"INSERT INTO Data(lParentID) VALUES(7)");
	CHECK_TRUE(Query(update).empty());
	Query(L"INSERT INTO Data(lParentID) VALUES(7)");
	CHECK_TRUE(Query(update).empty());
	Query(L"DELETE FROM Main WHERE lID = 7");
	CHECK_TRUE(Query(update).empty());
	CHECK_TRUE(Query(ClipDuplicate::CandidateSql(-9, 7)).empty());
	Query(L"DROP TABLE Main");
	Query(L"CREATE TABLE Main(lID INTEGER PRIMARY KEY, bIsGroup, lParentID, lDontAutoDelete, "
		L"stickyClipOrder REAL, clipOrder REAL, stickyClipGroupOrder REAL, clipGroupOrder REAL);"
		L"INSERT INTO Main VALUES (1,0,-1,1,-2147483647,10,-2147483647,8),"
		L"(4,0,-1,1,-2147483647,10,-2147483647,4),(3,0,-1,0,-2147483647,10,-2147483647,4),"
		L"(7,1,-1,0,2,NULL,-2147483647,NULL),(8,0,-1,0,2,3,-2147483647,0),"
		L"(5,0,7,1,-2147483647,20,-2147483647,1.5),(6,0,7,1,-2147483647,19,-2147483647,1.5),"
		L"(9,0,7,0,-2147483647,17,-2147483647,1.5000000000000002),"
		L"(10,0,7,0,-2147483647,16,-2147483647,0);"
		L"ALTER TABLE Main ADD mText TEXT; ALTER TABLE Main ADD lShortCut INTEGER;"
		L"ALTER TABLE Main ADD QuickPasteText TEXT; ALTER TABLE Main ADD lDate INTEGER;"
		L"ALTER TABLE Main ADD lastPasteDate INTEGER");
	const auto mainView = BaseViewSql(false, -1, false, true);
	const auto group = BaseViewSql(false, 7, true, true);
	Expect(mainView, {8,7,1,3,4});
	Expect(group, {9,5,6,10});
	Expect(BaseViewSql(true, 7, true, true), {5,6,1,4});
	CHECK_TRUE(Query(BuildSelectionSql(group.filter, {1}, group.sort)).empty());
	CHECK_TRUE(Query(MoveNeighborsSql(mainView.filter, 4, false, false, true)) == std::vector<int>({3,1}));
	CHECK_TRUE(Query(MoveNeighborsSql(mainView.filter, 1, false, false, false)) == std::vector<int>({3,4}));
	CHECK_TRUE(Query(MoveNeighborsSql(mainView.filter, 1, false, false, true)).empty());
	// 选中最前面的 1、3 一起上移。第一行无法再上移，第二行不能越过它。
	const auto above = Query(MoveNeighborsSql(mainView.filter, 3, false, false, true));
	const auto below = Query(MoveNeighborsSql(mainView.filter, 3, false, false, false));
	CHECK_TRUE(above.size() == 1 && PlanMove(above[0], 1, 10, std::nullopt, true, false, value) == Move::Skip);
	CHECK_TRUE(below.size() == 1 && PlanMove(below[0], 4, 10, std::nullopt, false, false, value) == Move::Skip);
	CHECK_TRUE(Query(MoveNeighborsSql(mainView.filter, 7, false, true, true)) == std::vector<int>{8});
	CHECK_TRUE(Query(MoveNeighborsSql(group.filter, 6, true, false, true)) == std::vector<int>({5,9}));
	Query(RenumberMoveSql(-1, false, 4, 3, true));
	Expect(mainView, {8,7,1,4,3});
	// 置顶项 8 的原普通顺序为 3，应继续排在其他剪贴项之后。
	CHECK_TRUE(Query(L"SELECT lID FROM Main WHERE bIsGroup = 0 ORDER BY clipOrder DESC, lID") ==
		std::vector<int>({5,6,9,10,1,4,3,8}));
	CHECK_TRUE(Query(BuildSelectionSql(mainView.filter, {3,4}, mainView.sort)) == std::vector<int>({3,4}));
	CHECK_TRUE(Query(BuildSelectionSql(group.filter, {3,5}, group.sort)) == std::vector<int>{1});
	CHECK_TRUE(Query(BuildSelectionSql(group.filter, {10}, group.sort)) == std::vector<int>{3});
	CHECK_TRUE(Query(MoveEdgeSql(mainView.filter, 4, false, false, true)) == std::vector<int>{1});
	CHECK_TRUE(Query(MoveEdgeSql(mainView.filter, 4, false, false, false)) == std::vector<int>{3});
	Query(RenumberMoveSql(7, false, 6, 5, true));
	Expect(group, {9,6,5,10});
	Query(RenumberMoveSql(7, false, 6, 5, false));
	Expect(group, {9,5,6,10});
	Query(RenumberMoveSql(-1, true, 7, 8, true));
	Expect(mainView, {7,8,1,4,3});
	Query(L"INSERT INTO Main(lID,bIsGroup,lParentID,lDontAutoDelete,stickyClipOrder,clipOrder,stickyClipGroupOrder,clipGroupOrder) "
		L"VALUES (11,1,-1,0,-2147483647,NULL,-2147483647,NULL),"
		L"(12,1,-1,0,-2147483647,NULL,-2147483647,NULL)");
	CHECK_TRUE(Query(MoveNeighborsSql(mainView.filter, 12, false, false, true)) == std::vector<int>{11});
	CHECK_TRUE(Query(MoveEdgeSql(mainView.filter, 11, false, false, false)) == std::vector<int>{12});
	Query(RenumberMoveSql(-1, false, 12, 11, true));
	Expect(mainView, {7,8,1,4,3,12,11});
	TestMovesUseOrderingScope();
	Query(L"DROP TABLE Data");
	CHECK_TRUE(sqlite3_close(db) == SQLITE_OK);
	if (g_failures != 0)
		return 1;
	std::puts("clip order SQL passed");
	return 0;
}
