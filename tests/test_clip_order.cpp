// Compile sqlite3mc_amalgamation.c as C, then link this C++17 test against it.
#include "../src/ClipOrder.h"
#include "../src/ListQueryBuilder.h"

#include <atomic>
#include <cstdio>
#include <limits>
#include <thread>
#include <utility>

static void Check(bool condition, const char* message)
{
	if (!condition)
		throw std::runtime_error(message);
}

class Database
{
public:
	Database()
	{
		Check(sqlite3_open(":memory:", &handle) == SQLITE_OK, "open fixture");
		ClipOrder::Execute(handle,
			"CREATE TABLE Main(lID INTEGER PRIMARY KEY AUTOINCREMENT, lDate INTEGER, mText TEXT, "
			"lShortCut INTEGER, lDontAutoDelete INTEGER, CRC INTEGER, bIsGroup INTEGER, lParentID INTEGER, "
			"QuickPasteText TEXT, clipOrder REAL, clipGroupOrder REAL, globalShortCut INTEGER, "
			"lastPasteDate INTEGER, stickyClipOrder REAL, stickyClipGroupOrder REAL, "
			"MoveToGroupShortCut INTEGER, GlobalMoveToGroupShortCut INTEGER);"
			"CREATE TABLE Data(lID INTEGER PRIMARY KEY AUTOINCREMENT, lParentID INTEGER, "
			"strClipBoardFormat TEXT, ooData BLOB);"
			"CREATE UNIQUE INDEX Main_ID ON Main(lID ASC);"
			"CREATE UNIQUE INDEX Data_ID ON Data(lID ASC);"
			"CREATE INDEX Main_ClipOrder ON Main(clipOrder DESC);"
			"CREATE INDEX Main_ClipGroupOrder ON Main(clipGroupOrder DESC);"
			"CREATE INDEX Main_ParentId ON Main(lParentID DESC);"
			"CREATE INDEX Main_IsGroup ON Main(bIsGroup DESC);");
	}

	~Database() { sqlite3_close(handle); }
	Database(const Database&) = delete;
	Database& operator=(const Database&) = delete;

	void Add(int id, int parent, int isGroup, double order, double groupOrder,
		double sticky = ClipOrder::InvalidSticky, double groupSticky = ClipOrder::InvalidSticky)
	{
		ClipOrder::Statement statement(handle,
			"INSERT INTO Main(lID, lParentID, bIsGroup, clipOrder, clipGroupOrder, "
			"stickyClipOrder, stickyClipGroupOrder, mText, QuickPasteText, lDontAutoDelete) "
			"VALUES(?, ?, ?, ?, ?, ?, ?, 'visible', '', 1)");
		statement.Bind(1, id);
		statement.Bind(2, parent);
		statement.Bind(3, isGroup);
		statement.Bind(4, order);
		statement.Bind(5, groupOrder);
		statement.Bind(6, sticky);
		statement.Bind(7, groupSticky);
		statement.Next();
	}

	sqlite3* handle = nullptr;
};

static std::string AsciiSql(const std::wstring& sql)
{
	return std::string(sql.begin(), sql.end());
}

static double Scalar(sqlite3* database, const std::string& sql)
{
	ClipOrder::Statement statement(database, sql);
	Check(statement.Next(), "scalar must return a row");
	return statement.Double(0);
}

static std::vector<int> Ids(sqlite3* database, const std::string& sql)
{
	ClipOrder::Statement statement(database, sql);
	std::vector<int> ids;
	while (statement.Next())
		ids.push_back(statement.Int(0));
	return ids;
}

static void ExpectIds(sqlite3* database, const std::wstring& filter,
	const std::wstring& sort, const std::vector<int>& expected)
{
	Check(Ids(database, AsciiSql(L"SELECT Main.lID FROM Main WHERE " + filter +
		L" ORDER BY " + sort)) == expected, "visible ID order");
}

template<typename Operation>
static void ExpectFailure(Operation operation)
{
	bool failed = false;
	try
	{
		operation();
	}
	catch (const std::runtime_error&)
	{
		failed = true;
	}
	Check(failed, "operation should fail");
}

static void TestVisibleNeighborsAndPartitions()
{
	Database database;
	database.Add(1, -1, 0, 50, 3);
	database.Add(2, 7, 0, 40, 2);
	database.Add(3, -1, 0, 30, 1);
	database.Add(90, -1, 1, 100, 100);
	database.Add(91, -1, 0, 200, 200, 1);
	const std::string filter = "Main.lParentID = -1";
	Check(ClipOrder::Move(database.handle, 3, -1, filter, true).moved, "move across hidden neighbor");
	ExpectIds(database.handle, L"Main.lParentID = -1", ListQuery::MainSortSql(), { 91, 3, 1, 90 });
	Check(Scalar(database.handle, "SELECT clipOrder FROM Main WHERE lID = 2") == 40, "hidden row unchanged without ties");
	Check(Scalar(database.handle, "SELECT clipOrder FROM Main WHERE lID = 90") == 100, "group partition unchanged");
	Check(!ClipOrder::Move(database.handle, 3, -1, filter, true).moved, "first nonsticky boundary");
	Check(!ClipOrder::Move(database.handle, 90, -1, filter, false).moved, "single group boundary");
	Check(!ClipOrder::Move(database.handle, 2, -1, filter, true).moved, "hidden target rejected");
	Check(!ClipOrder::Move(database.handle, 999, -1, filter, true).moved, "missing target rejected");
	Check(ClipOrder::Move(database.handle, 3, -1, filter, false).moved, "move down inverse");
	ExpectIds(database.handle, L"1", ListQuery::MainSortSql(), { 91, 1, 2, 3, 90 });
	Check(sqlite3_get_autocommit(database.handle) != 0, "boundary leaves no transaction");
}

static void TestSelectionBlocks()
{
	const struct
	{
		const char* name;
		bool moveUp;
		std::vector<int> selected;
		std::vector<int> expected;
		bool moved;
	} cases[] = {
		{ "first pair up unchanged", true, { 5, 6, 5 }, { 6, 5, 4, 3, 2, 1 }, false },
		{ "last pair down unchanged", false, { 2, 1, 2 }, { 6, 5, 4, 3, 2, 1 }, false },
		{ "interior contiguous up", true, { 4, 5, 4 }, { 5, 4, 6, 3, 2, 1 }, true },
		{ "interior contiguous down", false, { 4, 5, 4 }, { 6, 3, 5, 4, 2, 1 }, true },
		{ "interior discontiguous up", true, { 3, 5, 3 }, { 5, 6, 3, 4, 2, 1 }, true },
		{ "interior discontiguous down", false, { 3, 5, 3 }, { 6, 4, 5, 2, 3, 1 }, true },
		{ "boundary and interior up", true, { 3, 5, 6 }, { 6, 5, 3, 4, 2, 1 }, true },
		{ "boundary and interior down", false, { 1, 4, 2 }, { 6, 5, 3, 4, 2, 1 }, true },
		{ "all selected up unchanged", true, { 1, 3, 2, 6, 4, 5 }, { 6, 5, 4, 3, 2, 1 }, false },
		{ "all selected down unchanged", false, { 1, 3, 2, 6, 4, 5 }, { 6, 5, 4, 3, 2, 1 }, false },
		{ "empty selection unchanged", true, {}, { 6, 5, 4, 3, 2, 1 }, false },
		{ "missing selection unchanged", false, { 999, 999 }, { 6, 5, 4, 3, 2, 1 }, false },
	};
	for (const auto& test : cases)
	{
		Database database;
		for (int id = 1; id <= 6; ++id)
			database.Add(id, -1, 0, id, 100 + id);
		if (!test.moved)
			ClipOrder::Execute(database.handle, "CREATE TRIGGER reject_noop_write BEFORE UPDATE ON Main "
				"BEGIN SELECT RAISE(ABORT, 'boundary must not write'); END");
		Check(ClipOrder::MoveSelection(database.handle, test.selected, -1, "1", test.moveUp).moved == test.moved,
			test.name);
		ExpectIds(database.handle, L"1", ListQuery::MainSortSql(), test.expected);
		Check(Scalar(database.handle, "SELECT COUNT(*) FROM Main WHERE clipGroupOrder <> 100 + lID") == 0,
			"batch leaves other order domain unchanged");
		Check(sqlite3_get_autocommit(database.handle) != 0, "batch leaves no transaction");
		std::printf("%s: passed\n", test.name);
	}
}

static void TestSelectionPartitions()
{
	for (int parent : { -1, 7 })
	{
		for (bool moveUp : { true, false })
		{
			Database database;
			for (int id = 1; id <= 10; ++id)
				database.Add(id, id == 10 ? 8 : 7, id == 2 || (id >= 7 && id <= 9), 2000 - id, 1000 - id,
					id <= 3 ? 200 - id : ClipOrder::InvalidSticky, id <= 3 ? 100 - id : ClipOrder::InvalidSticky);
			const std::string filter = parent < 0 ? "Main.lParentID = 7" : "1";
			const std::wstring sort = parent < 0 ? ListQuery::MainSortSql() : ListQuery::GroupSortSql();
			const std::vector<int> boundary = moveUp ? std::vector<int>{ 8, 2, 4, 7, 1, 5 } :
				std::vector<int>{ 9, 3, 5, 8, 2, 6 };
			Check(!ClipOrder::MoveSelection(database.handle, boundary, parent, filter, moveUp).moved,
				"selected pairs at each partition boundary stay still");
			ExpectIds(database.handle, L"Main.lParentID = 7", sort, { 1, 2, 3, 4, 5, 6, 7, 8, 9 });
			const std::vector<int> selected = moveUp ? std::vector<int>{ 8, 3, 6, 2, 9, 5, 5, 10, 999 } :
				std::vector<int>{ 8, 2, 4, 7, 1, 5, 5, 10, 999 };
			Check(ClipOrder::MoveSelection(database.handle, selected, parent, filter, moveUp).moved,
				"batch moves independently inside sticky, normal and group partitions");
			ExpectIds(database.handle, L"Main.lParentID = 7", sort, moveUp ?
				std::vector<int>{ 2, 3, 1, 5, 6, 4, 8, 9, 7 } : std::vector<int>{ 3, 1, 2, 6, 4, 5, 9, 7, 8 });
			const std::string otherOrder = parent < 0 ? "clipGroupOrder" : "clipOrder";
			const std::string otherSticky = parent < 0 ? "stickyClipGroupOrder" : "stickyClipOrder";
			Check(Scalar(database.handle, "SELECT COUNT(*) FROM Main WHERE " + otherOrder + " <> " +
				(parent < 0 ? "1000" : "2000") + " - lID OR " + otherSticky + " <> CASE WHEN lID <= 3 THEN " +
				(parent < 0 ? "100" : "200") + " - lID ELSE -2147483647 END") == 0,
				"partition batches preserve both columns of the other domain");
			Check(Scalar(database.handle, "SELECT clipOrder FROM Main WHERE lID = 10") == 1990 &&
				Scalar(database.handle, "SELECT clipGroupOrder FROM Main WHERE lID = 10") == 990,
				"hidden or wrong-parent selection is excluded");
			std::printf("selection partitions parent=%d up=%d: passed\n", parent, moveUp);
		}
	}
}

static void TestSelectionHiddenTies()
{
	for (int parent : { -1, 7 })
	{
		for (bool sticky : { false, true })
		{
			for (bool moveUp : { true, false })
			{
				Database database;
				for (int id = 1; id <= 5; ++id)
					database.Add(id, 7, 0, 10, 10, sticky ? 10 : ClipOrder::InvalidSticky,
						sticky ? 10 : ClipOrder::InvalidSticky);
				database.Add(6, 7, 1, 10, 10);
				Check(ClipOrder::MoveSelection(database.handle, { 4, 2, 3, 4 }, parent,
					"Main.lParentID = 7 AND Main.lID <> 2", moveUp).moved, "batch across hidden ties");
				const std::wstring sort = parent < 0 ? ListQuery::MainSortSql() : ListQuery::GroupSortSql();
				ExpectIds(database.handle, L"Main.lID <= 5 AND Main.lID <> 2", sort,
					moveUp ? std::vector<int>{ 3, 4, 1, 5 } : std::vector<int>{ 1, 5, 3, 4 });
				ExpectIds(database.handle, L"Main.lID <= 5", sort,
					moveUp ? std::vector<int>{ 3, 2, 4, 1, 5 } : std::vector<int>{ 1, 2, 5, 3, 4 });
				const std::string column = sticky ? (parent < 0 ? "stickyClipOrder" : "stickyClipGroupOrder") :
					(parent < 0 ? "clipOrder" : "clipGroupOrder");
				Check(Scalar(database.handle, "SELECT COUNT(DISTINCT " + column + ") FROM Main WHERE lID <= 5") == 5,
					"batch tie repair includes hidden rows");
				Check(Scalar(database.handle, "SELECT " + column + " FROM Main WHERE lID = 2") == 4,
					"hidden selected ID only participates in normalization");
				Check(Scalar(database.handle, "SELECT " + column + " FROM Main WHERE lID = 6") ==
					(sticky ? ClipOrder::InvalidSticky : 10), "other partition is not normalized");
				std::printf("selection hidden ties parent=%d sticky=%d up=%d: passed\n", parent, sticky, moveUp);
			}
		}
	}
}

static void TestSelectionRollback()
{
	for (int parent : { -1, 7 })
	{
		for (bool tie : { false, true })
		{
			for (bool moveUp : { true, false })
			{
				Database database;
				for (int id = 1; id <= 5; ++id)
					database.Add(id, 7, 0, tie ? 10 : (6 - id) * 10, tie ? 10 : (6 - id) * 10);
				const std::string column = parent < 0 ? "clipOrder" : "clipGroupOrder";
				const int earlierId = moveUp ? 2 : 4;
				const int laterId = moveUp ? 4 : 2;
				const int earlierOrder = moveUp ? (tie ? 5 : 50) : (tie ? 1 : 10);
				const int neighborId = moveUp ? 1 : 5;
				const int neighborOrder = moveUp ? (tie ? 4 : 40) : (tie ? 2 : 20);
				const std::string trigger = "CREATE TRIGGER fail_batch BEFORE UPDATE OF " + column +
					" ON Main WHEN NEW.lID = " + std::to_string(laterId) + " AND (SELECT " + column +
					" FROM Main WHERE lID = " + std::to_string(earlierId) + ") = " + std::to_string(earlierOrder) +
					" AND (SELECT " + column + " FROM Main WHERE lID = " + std::to_string(neighborId) + ") = " +
					std::to_string(neighborOrder) + " BEGIN SELECT RAISE(ABORT, 'failure after earlier move'); END";
				ClipOrder::Execute(database.handle, trigger.c_str());
				bool failed = false;
				try
				{
					ClipOrder::MoveSelection(database.handle, { 4, 2, 4 }, parent, "Main.lParentID = 7", moveUp);
				}
				catch (const std::runtime_error& error)
				{
					Check(std::string(error.what()) == "failure after earlier move", "failure occurs after an earlier swap");
					failed = true;
				}
				Check(failed, "later selected item must fail the batch");
				for (int id = 1; id <= 5; ++id)
				{
					const int original = tie ? 10 : (6 - id) * 10;
					Check(Scalar(database.handle, "SELECT clipOrder FROM Main WHERE lID = " + std::to_string(id)) == original &&
						Scalar(database.handle, "SELECT clipGroupOrder FROM Main WHERE lID = " + std::to_string(id)) == original,
						"batch failure restores every swap and reindex write");
				}
				ExpectIds(database.handle, L"1", parent < 0 ? ListQuery::MainSortSql() : ListQuery::GroupSortSql(),
					{ 1, 2, 3, 4, 5 });
				Check(sqlite3_get_autocommit(database.handle) != 0, "failed batch leaves no owned transaction");
				std::printf("selection rollback parent=%d ties=%d up=%d: passed\n", parent, tie, moveUp);
			}
		}
	}
}

static void TestTiesAndHiddenReindex()
{
	for (bool thirdRowTie : { false, true })
	{
		Database database;
		database.Add(1, -1, 0, 10, 100);
		database.Add(2, 7, 0, 10, 200);
		database.Add(3, -1, 0, thirdRowTie ? 5 : 10, 300);
		database.Add(4, -1, 0, 1, 400);
		database.Add(90, -1, 1, 10, 900);
		Check(ClipOrder::Move(database.handle, 3, -1, "Main.lParentID = -1", true).moved, "tie move committed");
		ExpectIds(database.handle, L"Main.bIsGroup = 0", ListQuery::MainSortSql(), { 3, 2, 1, 4 });
		Check(Scalar(database.handle, "SELECT COUNT(DISTINCT clipOrder) FROM Main WHERE bIsGroup = 0") == 4,
			"reindex includes every hidden row");
		Check(Scalar(database.handle, "SELECT clipOrder FROM Main WHERE lID = 2") == 3, "hidden tie normalized");
		Check(Scalar(database.handle, "SELECT clipOrder FROM Main WHERE lID = 90") == 10, "other type is not reindexed");
		Check(Scalar(database.handle, "SELECT clipGroupOrder FROM Main WHERE lID = 3") == 300, "other order domain unchanged");
	}
	// Only the target endpoint ties with a hidden third row; neighbor is distinct.
	Database database;
	database.Add(1, -1, 0, 10, 0);
	database.Add(2, -1, 0, 5, 0);
	database.Add(3, 7, 0, 5, 0);
	Check(ClipOrder::Move(database.handle, 2, -1, "Main.lParentID = -1", true).moved, "target third-row tie");
	ExpectIds(database.handle, L"1", ListQuery::MainSortSql(), { 2, 1, 3 });
}

static void TestGroupAndStickyMoves()
{
	Database group;
	group.Add(1, 7, 0, 100, 10);
	group.Add(2, 7, 0, 200, 10);
	group.Add(3, 7, 0, 300, 10);
	group.Add(4, 8, 0, 400, 10);
	group.Add(5, 7, 1, 500, 10);
	Check(ClipOrder::Move(group.handle, 3, 7, "Main.lParentID = 7 AND Main.lID <> 2", true).moved, "group hidden tie");
	ExpectIds(group.handle, L"Main.lParentID = 7", ListQuery::GroupSortSql(), { 3, 2, 1, 5 });
	Check(Scalar(group.handle, "SELECT clipGroupOrder FROM Main WHERE lID = 4") == 10, "different parent unchanged");
	Check(Scalar(group.handle, "SELECT clipOrder FROM Main WHERE lID = 3") == 300, "main order unchanged");
	Check(!ClipOrder::Move(group.handle, 4, 7, "1", true).moved, "wrong parent rejected");

	for (int parent : { -1, 7 })
	{
		Database sticky;
		sticky.Add(1, 7, 0, 50, 50, 0, 0);
		sticky.Add(2, 7, 1, 60, 60, 0, 0);
		sticky.Add(3, 7, 0, 40, 40, -1, -1);
		sticky.Add(4, 8, 0, 70, 70, -2, 0);
		sticky.Add(5, 7, 0, 80, 80);
		const std::string filter = "Main.lParentID = 7 AND Main.lID <> 2";
		Check(ClipOrder::Move(sticky.handle, 3, parent, filter, true).moved, "sticky visible move");
		const std::wstring sort = parent < 0 ? ListQuery::MainSortSql() : ListQuery::GroupSortSql();
		ExpectIds(sticky.handle, L"Main.lParentID = 7", sort, { 3, 2, 1, 5 });
		const std::string column = parent < 0 ? "stickyClipOrder" : "stickyClipGroupOrder";
		Check(Scalar(sticky.handle, "SELECT MIN(" + column + ") FROM Main WHERE lID IN (1,2,3)") > 0,
			"sticky reindex uses positive integers across types");
		Check(Scalar(sticky.handle, "SELECT " + column + " FROM Main WHERE lID = 5") == ClipOrder::InvalidSticky,
			"sticky move leaves nonsticky membership intact");
		if (parent > 0)
			Check(Scalar(sticky.handle, "SELECT stickyClipGroupOrder FROM Main WHERE lID = 4") == 0,
				"group sticky reindex excludes other parent");
		Check(ClipOrder::Move(sticky.handle, 3, parent, "Main.lParentID = 7", false).moved,
			"sticky clips exchange across group types");
		ExpectIds(sticky.handle, L"Main.lParentID = 7", sort, { 2, 3, 1, 5 });
	}
}

static void TestRepeatedPrecisionAndNonfinite()
{
	const double lower = 1.0;
	const double upper = std::nextafter(lower, 2.0);
	for (int parent : { -1, 7 })
	{
		for (bool sticky : { false, true })
		{
			Database database;
			database.Add(1, 7, 0, upper, upper, sticky ? upper : ClipOrder::InvalidSticky, sticky ? upper : ClipOrder::InvalidSticky);
			database.Add(2, 7, 0, lower, lower, sticky ? lower : ClipOrder::InvalidSticky, sticky ? lower : ClipOrder::InvalidSticky);
			for (int index = 0; index < 64; ++index)
			{
				Check(ClipOrder::Move(database.handle, 2, parent, "1", index % 2 == 0).moved, "repeated adjacent-double move");
				ExpectIds(database.handle, L"1", parent < 0 ? ListQuery::MainSortSql() : ListQuery::GroupSortSql(),
					index % 2 == 0 ? std::vector<int>{ 2, 1 } : std::vector<int>{ 1, 2 });
			}
			Check(Scalar(database.handle, "SELECT stickyClipOrder FROM Main WHERE lID = 1") ==
				(sticky ? upper : ClipOrder::InvalidSticky), "sticky precision preserved");
			Check(Scalar(database.handle, "SELECT clipOrder FROM Main WHERE lID = 1") == upper, "main precision preserved");
			Check(Scalar(database.handle, "SELECT clipGroupOrder FROM Main WHERE lID = 1") == upper, "group precision preserved");
			Check(Scalar(database.handle, "SELECT stickyClipGroupOrder FROM Main WHERE lID = 1") ==
				(sticky ? upper : ClipOrder::InvalidSticky), "group sticky precision preserved");
		}
	}

	Database nonfinite;
	nonfinite.Add(1, -1, 0, std::numeric_limits<double>::infinity(), 0);
	nonfinite.Add(2, -1, 0, 1, 0);
	Check(ClipOrder::Move(nonfinite.handle, 2, -1, "1", true).moved, "nonfinite endpoint repaired");
	Check(Scalar(nonfinite.handle, "SELECT clipOrder FROM Main WHERE lID = 2") == 2, "nonfinite becomes finite integer");
}

static void TestRollbackAndForeignTransactions()
{
	for (bool tie : { false, true })
	{
		Database database;
		database.Add(1, -1, 0, 10, 0);
		database.Add(2, -1, 0, tie ? 10 : 5, 0);
		const std::string trigger = "CREATE TRIGGER fail_order BEFORE UPDATE OF clipOrder ON Main "
			"WHEN NEW.lID = " + std::to_string(tie ? 2 : 1) +
			" BEGIN SELECT RAISE(ABORT, 'injected ordering failure'); END";
		ClipOrder::Execute(database.handle, trigger.c_str());
		ExpectFailure([&] { ClipOrder::Move(database.handle, 2, -1, "1", true); });
		Check(Scalar(database.handle, "SELECT clipOrder FROM Main WHERE lID = 2") == (tie ? 10 : 5), "failed move rolls back all writes");
		Check(Scalar(database.handle, "SELECT clipOrder FROM Main WHERE lID = 1") == 10, "failed reindex restores original values");
		Check(sqlite3_get_autocommit(database.handle) != 0, "failed move leaves no owned transaction");
	}
	Database database;
	database.Add(1, -1, 0, 10, 0);
	database.Add(2, -1, 0, 5, 0);
	ClipOrder::Execute(database.handle, "BEGIN; UPDATE Main SET mText = 'unrelated' WHERE lID = 1");
	ExpectFailure([&] { ClipOrder::Move(database.handle, 2, -1, "1", true); });
	ExpectFailure([&] { ClipOrder::MoveSelection(database.handle, { 2, 1, 2 }, -1, "1", true); });
	Check(sqlite3_get_autocommit(database.handle) == 0, "unrelated transaction stays active");
	Check(Scalar(database.handle, "SELECT COUNT(*) FROM Main WHERE mText = 'unrelated'") == 1, "unrelated write retained");
	ClipOrder::Execute(database.handle, "COMMIT");
	ExpectIds(database.handle, L"1", ListQuery::MainSortSql(), { 1, 2 });

	// Ordinary SQLite calls on the shared connection honor the same native mutex.
	std::atomic<bool> started{ false };
	std::atomic<bool> finished{ false };
	int result = SQLITE_ERROR;
	int mutexResult = SQLITE_ERROR;
	bool blocked = false;
	std::thread reader;
	{
		ClipOrder::ConnectionLock lock(database.handle);
		reader = std::thread([&]
		{
			mutexResult = sqlite3_mutex_try(sqlite3_db_mutex(database.handle));
			if (mutexResult == SQLITE_OK)
				sqlite3_mutex_leave(sqlite3_db_mutex(database.handle));
			started = true;
			result = sqlite3_exec(database.handle, "SELECT lID FROM Main", nullptr, nullptr, nullptr);
			finished = true;
		});
		while (!started)
			std::this_thread::yield();
		blocked = !finished;
	}
	reader.join();
	Check(mutexResult == SQLITE_BUSY, "another thread cannot enter the owned native mutex");
	Check(blocked, "native mutex blocks ordinary shared readers");
	Check(finished && result == SQLITE_OK, "reader resumes after releasing mutex");
}

static void TestMigration()
{
	Database old;
	old.Add(1, -1, 0, 10, 10, 0, 0);
	old.Add(2, -1, 1, 9, 9, 1, -1);
	ClipOrder::Execute(old.handle, "UPDATE Main SET stickyClipOrder = NULL, stickyClipGroupOrder = NULL WHERE lID = 2");
	ClipOrder::UpgradeSortSchema(old.handle);
	Check(Scalar(old.handle, "SELECT COUNT(*) FROM Main WHERE stickyClipOrder = -2147483647 AND stickyClipGroupOrder = -2147483647") == 2,
		"old zeros and NULLs converted");
	Check(Scalar(old.handle, "SELECT COUNT(*) FROM DittoSortMigration WHERE name = 'legacy_zero_sticky_v1' AND completed = 1") == 1,
		"zero conversion has a dedicated completion marker");
	ClipOrder::Execute(old.handle, "UPDATE Main SET stickyClipOrder = 0, stickyClipGroupOrder = 0 WHERE lID = 1");
	ClipOrder::UpgradeSortSchema(old.handle);
	ClipOrder::UpgradeSortSchema(old.handle);
	Check(Scalar(old.handle, "SELECT COUNT(*) FROM Main WHERE stickyClipOrder = 0 AND stickyClipGroupOrder = 0") == 1,
		"subsequent modern zeros survive repeated startup");

	for (const char* index : {
		"CREATE INDEX Main_NoGroup ON Main(bIsGroup ASC, stickyClipOrder DESC, clipOrder DESC)",
		"CREATE INDEX Main_TopLevelParentID ON Main(lParentId ASC, stickyClipOrder DESC, bIsGroup ASC, clipOrder DESC)",
		"CREATE INDEX Main_TopLevel ON Main(stickyClipOrder DESC, bIsGroup ASC, clipOrder DESC)",
		"CREATE INDEX Main_InGroup2 ON Main(lParentId ASC, stickyClipGroupOrder DESC, bIsGroup ASC, clipGroupOrder DESC)" })
	{
		Database converted;
		converted.Add(1, -1, 0, 10, 10, 0, 0);
		converted.Add(2, -1, 1, 9, 9, 1, -1);
		ClipOrder::Execute(converted.handle, index);
		ClipOrder::UpgradeSortSchema(converted.handle);
		ClipOrder::UpgradeSortSchema(converted.handle);
		Check(Scalar(converted.handle, "SELECT COUNT(*) FROM Main WHERE stickyClipOrder = 0 AND stickyClipGroupOrder = 0") == 1,
			"legacy-index or any modern-index zero survives");
		Check(Scalar(converted.handle, "SELECT COUNT(*) FROM DittoSortMigration WHERE name = 'legacy_zero_sticky_v1'") == 0,
			"ambiguous indexed zeros do not receive a conversion marker");
		Check(Scalar(converted.handle, "SELECT stickyClipOrder FROM Main WHERE lID = 2") == 1, "positive sticky preserved");
		Check(Scalar(converted.handle, "SELECT stickyClipGroupOrder FROM Main WHERE lID = 2") == -1, "negative sticky preserved");
	}

	Database previouslyMigrated;
	previouslyMigrated.Add(1, -1, 0, 10, 10, 0, 0);
	ClipOrder::Execute(previouslyMigrated.handle,
		"CREATE TABLE DittoSortMigration(name TEXT PRIMARY KEY, completed INTEGER NOT NULL);"
		"INSERT INTO DittoSortMigration VALUES('sort_schema_v2', 1)");
	ClipOrder::UpgradeSortSchema(previouslyMigrated.handle);
	Check(Scalar(previouslyMigrated.handle, "SELECT stickyClipOrder FROM Main WHERE lID = 1") == 0,
		"prior schema marker is not proof that ambiguous zeros were converted");
	Check(Scalar(previouslyMigrated.handle, "SELECT COUNT(*) FROM DittoSortMigration WHERE name = 'legacy_zero_sticky_v1'") == 0,
		"ambiguous prior schema receives no zero conversion marker");
	ClipOrder::RepairLegacyZeroStickyOrders(previouslyMigrated.handle);
	Check(Scalar(previouslyMigrated.handle, "SELECT stickyClipOrder FROM Main WHERE lID = 1") == ClipOrder::InvalidSticky,
		"explicit repair clears ambiguous legacy zero");

	Database failed;
	failed.Add(1, -1, 0, 10, 10, 0, 0);
	ClipOrder::Execute(failed.handle, "DROP TABLE Data");
	ExpectFailure([&] { ClipOrder::UpgradeSortSchema(failed.handle); });
	Check(Scalar(failed.handle, "SELECT stickyClipOrder FROM Main WHERE lID = 1") == 0, "migration failure rolls back conversion");
	Check(Scalar(failed.handle, "SELECT COUNT(*) FROM sqlite_master WHERE type = 'index' AND name LIKE 'Main_TopLevel%'") == 0,
		"migration failure has no completion marker");
	ClipOrder::Execute(failed.handle, "CREATE TABLE Data(lParentID INTEGER, strClipBoardFormat TEXT)");
	ClipOrder::UpgradeSortSchema(failed.handle);
	Check(Scalar(failed.handle, "SELECT stickyClipOrder FROM Main WHERE lID = 1") == ClipOrder::InvalidSticky, "failed migration is retried");
	ClipOrder::Execute(failed.handle, "BEGIN");
	ExpectFailure([&] { ClipOrder::UpgradeSortSchema(failed.handle); });
	Check(!sqlite3_get_autocommit(failed.handle), "migration rejects foreign transaction without rollback");
	ClipOrder::Execute(failed.handle, "ROLLBACK");

	Database failedIndex;
	failedIndex.Add(1, -1, 0, 10, 10, 0, 0);
	ClipOrder::Check(failedIndex.handle, sqlite3_set_authorizer(failedIndex.handle,
		[](void*, int action, const char* name, const char*, const char*, const char*)
		{
			return action == SQLITE_CREATE_INDEX && name && std::string(name) == "Main_InGroup2"
				? SQLITE_DENY : SQLITE_OK;
		}, nullptr));
	ExpectFailure([&] { ClipOrder::UpgradeSortSchema(failedIndex.handle); });
	Check(Scalar(failedIndex.handle, "SELECT stickyClipOrder FROM Main WHERE lID = 1") == 0,
		"index creation failure rolls back conversion");
	Check(Scalar(failedIndex.handle, "SELECT COUNT(*) FROM sqlite_master WHERE type = 'index' AND name LIKE 'Main_TopLevel%'") == 0,
		"index creation failure rolls back installed completion indices");
	ClipOrder::Check(failedIndex.handle, sqlite3_set_authorizer(failedIndex.handle, nullptr, nullptr));
	ClipOrder::UpgradeSortSchema(failedIndex.handle);
	Check(Scalar(failedIndex.handle, "SELECT stickyClipOrder FROM Main WHERE lID = 1") == ClipOrder::InvalidSticky,
		"index creation failure remains retryable");
}

static void TestActualPageAndPositions()
{
	Database database;
	for (int id : { 30, 10, 20, 40, 50, 60 })
		database.Add(id, id == 60 ? 8 : 7, id == 50 ? 1 : 0, 10, id == 40 ? 20 : 5);
	ClipOrder::UpgradeSortSchema(database.handle);
	for (const auto& view : std::vector<std::pair<std::wstring, std::wstring>>{
		{ L"1", ListQuery::MainSortSql() },
		{ ListQuery::GroupFilterSql(7), ListQuery::GroupSortSql() },
		{ L"Main.lDontAutoDelete > 0 AND Main.bIsGroup = 0", ListQuery::MainSortSql() },
		{ L"Main.lParentID = 7 AND Main.lID <> 10", ListQuery::GroupSortSql() } })
	{
		std::string page = AsciiSql(ListQuery::BuildPageSql(L"", L"", view.first, view.second));
		const std::vector<int> all = Ids(database.handle, page);
		std::vector<int> pages;
		for (size_t offset = 0; offset < all.size(); offset += 2)
		{
			auto ids = Ids(database.handle, page + " LIMIT 2 OFFSET " + std::to_string(offset));
			pages.insert(pages.end(), ids.begin(), ids.end());
		}
		Check(pages == all, "page concatenation equals full query");
		for (size_t position = 0; position < all.size(); ++position)
			Check(Scalar(database.handle, AsciiSql(ListQuery::BuildGoToRankSql(view.first, view.second, all[position]))) ==
				static_cast<double>(position), "target ID maps to exact visible position");
		ClipOrder::Statement positions(database.handle,
			AsciiSql(ListQuery::BuildIdPositionsSql(view.first, view.second, { 60, 50, 40, 30, 20, 10, 999 })));
		size_t position = 0;
		while (positions.Next())
		{
			Check(position < all.size() && positions.Int(0) == all[position] &&
				positions.Int(1) == static_cast<int>(position), "batch lID and position aliases match final view");
			++position;
		}
		Check(position == all.size(), "batch positions complete");
		Check(Ids(database.handle, AsciiSql(ListQuery::BuildGoToRankSql(view.first, view.second, 999))).empty(),
			"excluded target has no fallback position");
	}
	ExpectIds(database.handle, L"1", ListQuery::MainSortSql(), { 10, 20, 30, 40, 60, 50 });
	ExpectIds(database.handle, ListQuery::GroupFilterSql(7), ListQuery::GroupSortSql(), { 40, 10, 20, 30, 50 });
}

static void TestOptimizeAndIndexPlans()
{
	Database database;
	ClipOrder::UpgradeSortSchema(database.handle);
	ClipOrder::Execute(database.handle,
		"CREATE INDEX Main_ShortCut2 ON Main(lShortCut DESC, globalShortCut DESC);"
		"CREATE INDEX Main_MoveToGroup ON Main(MoveToGroupShortCut DESC, GlobalMoveToGroupShortCut DESC);"
		"CREATE INDEX Main_CRC ON Main(CRC ASC);"
		"WITH RECURSIVE ids(id) AS (VALUES(1) UNION ALL SELECT id+1 FROM ids WHERE id < 2000) "
		"INSERT INTO Main(lID, lParentID, bIsGroup, clipOrder, clipGroupOrder, stickyClipOrder, stickyClipGroupOrder) "
		"SELECT id, CASE WHEN id%10=0 AND id%20<>0 THEN 7 ELSE -1 END, id%20=0, id, 2000-id, -2147483647, -2147483647 FROM ids");
	ClipOrder::Optimize(database.handle);
	Check(Scalar(database.handle, "SELECT COUNT(*) FROM sqlite_stat1") > 0, "optimize initializes statistics");
	for (const auto& view : std::vector<std::pair<std::wstring, std::wstring>>{
		{ L"1", ListQuery::MainSortSql() },
		{ L"Main.lParentID = -1", ListQuery::MainSortSql() },
		{ ListQuery::GroupFilterSql(7), ListQuery::GroupSortSql() },
		{ ListQuery::TopLevelFilterSql(true, true), ListQuery::MainSortSql() } })
	{
		const std::string sql = "EXPLAIN QUERY PLAN SELECT Main.lID FROM Main WHERE " +
			AsciiSql(view.first) + " ORDER BY " + AsciiSql(view.second) + " LIMIT 50";
		sqlite3_stmt* statement = nullptr;
		ClipOrder::Check(database.handle, sqlite3_prepare_v2(database.handle, sql.c_str(), -1, &statement, nullptr));
		bool temporarySort = false;
		bool indexUsed = false;
		int result = SQLITE_ROW;
		while ((result = sqlite3_step(statement)) == SQLITE_ROW)
		{
			const std::string detail(reinterpret_cast<const char*>(sqlite3_column_text(statement, 3)));
			std::printf("plan: %s\n", detail.c_str());
			temporarySort = temporarySort || detail.find("TEMP B-TREE") != std::string::npos;
			indexUsed = indexUsed || detail.find("Main_TopLevel") != std::string::npos ||
				detail.find("Main_InGroup2") != std::string::npos;
		}
		sqlite3_finalize(statement);
		Check(result == SQLITE_DONE && indexUsed && !temporarySort, "existing rowid suffix covers unique sort without rebuilding indices");
	}
	ClipOrder::Execute(database.handle, "BEGIN");
	ExpectFailure([&] { ClipOrder::Optimize(database.handle); });
	Check(!sqlite3_get_autocommit(database.handle), "statistics reject foreign transaction");
	ClipOrder::Execute(database.handle, "ROLLBACK");
}

int main()
{
	try
	{
		std::printf("bundled SQLite %s\n", sqlite3_libversion());
		TestVisibleNeighborsAndPartitions();
		TestSelectionBlocks();
		TestSelectionPartitions();
		TestSelectionHiddenTies();
		TestSelectionRollback();
		TestTiesAndHiddenReindex();
		TestGroupAndStickyMoves();
		TestRepeatedPrecisionAndNonfinite();
		TestRollbackAndForeignTransactions();
		TestMigration();
		TestActualPageAndPositions();
		TestOptimizeAndIndexPlans();
		std::puts("all clip order SQLite tests passed");
		return 0;
	}
	catch (const std::exception& error)
	{
		std::fprintf(stderr, "FAIL: %s\n", error.what());
		return 1;
	}
}
