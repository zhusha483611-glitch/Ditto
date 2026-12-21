#pragma once

// Shared SQLite implementation for ordering and its one-time schema migration.
#include "sqlite/sqlite3mc_amalgamation.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ClipOrder
{
constexpr double InvalidSticky = -2147483647.0;

class SqliteError : public std::runtime_error
{
public:
	SqliteError(int result, const char* message)
		: std::runtime_error(message ? message : "SQLite error"), m_result(result) {}

	int Result() const { return m_result; }

private:
	int m_result;
};

inline void Check(sqlite3* database, int result)
{
	if (result != SQLITE_OK)
		throw SqliteError(result, sqlite3_errmsg(database));
}

inline void Execute(sqlite3* database, const char* sql)
{
	Check(database, sqlite3_exec(database, sql, nullptr, nullptr, nullptr));
}

class ConnectionLock
{
public:
	explicit ConnectionLock(sqlite3* database)
		: mutex(database ? sqlite3_db_mutex(database) : nullptr)
	{
		if (!mutex)
			throw std::runtime_error("Ordering requires an open serialized SQLite connection");
		sqlite3_mutex_enter(mutex);
	}

	~ConnectionLock() { sqlite3_mutex_leave(mutex); }
	ConnectionLock(const ConnectionLock&) = delete;
	ConnectionLock& operator=(const ConnectionLock&) = delete;

private:
	sqlite3_mutex* mutex;
};

class Transaction
{
public:
	explicit Transaction(sqlite3* connection)
		: connectionLock(connection), database(connection)
	{
		// A shared connection may already hold a transaction owned by another caller.
		if (!sqlite3_get_autocommit(connection))
			throw std::runtime_error("Ordering rejected while another SQLite transaction is active");
		Execute(connection, "BEGIN IMMEDIATE");
		active = true;
	}

	~Transaction()
	{
		if (active && !sqlite3_get_autocommit(database))
			sqlite3_exec(database, "ROLLBACK", nullptr, nullptr, nullptr);
	}

	void Commit()
	{
		Execute(database, "COMMIT");
		active = false;
	}

	Transaction(const Transaction&) = delete;
	Transaction& operator=(const Transaction&) = delete;

private:
	ConnectionLock connectionLock;
	sqlite3* database;
	bool active = false;
};

class Statement
{
public:
	Statement(sqlite3* connection, const std::string& sql) : database(connection)
	{
		int result = sqlite3_prepare_v2(connection, sql.c_str(), -1, &statement, nullptr);
		if (result != SQLITE_OK)
		{
			sqlite3_finalize(statement);
			Check(connection, result);
		}
	}

	~Statement() { sqlite3_finalize(statement); }
	Statement(const Statement&) = delete;
	Statement& operator=(const Statement&) = delete;

	void Bind(int parameter, int value)
	{
		Check(database, sqlite3_bind_int(statement, parameter, value));
	}

	void Bind(int parameter, double value)
	{
		Check(database, sqlite3_bind_double(statement, parameter, value));
	}

	bool Next()
	{
		int result = sqlite3_step(statement);
		if (result == SQLITE_ROW)
			return true;
		if (result != SQLITE_DONE)
			Check(database, result);
		return false;
	}

	void Reset() { Check(database, sqlite3_reset(statement)); }
	int Int(int column) const { return sqlite3_column_int(statement, column); }
	double Double(int column) const { return sqlite3_column_double(statement, column); }
	bool IsNull(int column) const { return sqlite3_column_type(statement, column) == SQLITE_NULL; }

private:
	sqlite3* database;
	sqlite3_stmt* statement = nullptr;
};

struct MoveResult
{
	bool moved = false;
	bool sticky = false;
	double order = 0;
};

inline MoveResult MoveSelection(sqlite3* database, const std::vector<int>& targetIds, int parentId,
	const std::string& visibleFilter, bool moveUp)
{
	Transaction transaction(database);
	const std::unordered_set<int> selectedIds(targetIds.begin(), targetIds.end());
	if (selectedIds.empty())
		return {};
	const bool inGroup = parentId >= 0;
	const std::string filter = visibleFilter.empty() ? "1" : visibleFilter;
	struct Partition
	{
		bool sticky;
		int isGroup;
		std::vector<int> targets;
	};
	std::vector<Partition> partitions;
	// Resolve selected rows first. The visible order is read once per partition,
	// so a multi-selection never runs a window query for each selected clip.
	for (int targetId : selectedIds)
	{
		Statement target(database, "SELECT bIsGroup, lParentID, stickyClipOrder, stickyClipGroupOrder "
			"FROM Main WHERE lID = ? AND (" + filter + ")" +
			(inGroup ? " AND lParentID = " + std::to_string(parentId) : ""));
		target.Bind(1, targetId);
		if (!target.Next())
			continue;
		const int isGroup = target.Int(0);
		const int stickyColumnIndex = inGroup ? 3 : 2;
		if (target.IsNull(stickyColumnIndex))
			throw std::runtime_error("Clip has no sticky order; database normalization is required");
		const bool sticky = target.Double(stickyColumnIndex) != InvalidSticky;
		auto partition = std::find_if(partitions.begin(), partitions.end(),
			[&](const Partition& value) { return value.sticky == sticky &&
				(sticky || value.isGroup == isGroup); });
		if (partition == partitions.end())
		{
			partitions.push_back({ sticky, isGroup, {} });
			partition = partitions.end() - 1;
		}
		partition->targets.push_back(targetId);
	}

	MoveResult result;
	for (const Partition& current : partitions)
	{
		const std::string stickyColumn = inGroup ? "stickyClipGroupOrder" : "stickyClipOrder";
		const std::string orderColumn = inGroup ? "clipGroupOrder" : "clipOrder";
		const std::string partitionSql = "Main." + stickyColumn + (current.sticky ? " <> " : " = ") +
			"-2147483647" + (current.sticky ? "" : " AND Main.bIsGroup = " + std::to_string(current.isGroup)) +
			(inGroup ? " AND Main.lParentID = " + std::to_string(parentId) : "");
		const std::string sort = "Main." + stickyColumn + " DESC, Main.bIsGroup ASC, Main." +
			orderColumn + " DESC, Main.lID ASC";
		const std::string primaryColumn = current.sticky ? stickyColumn : orderColumn;

		// Include hidden rows when checking ties and repairing the partition.
		std::vector<std::pair<int, double>> allRows;
		{
			Statement all(database, "SELECT Main.lID, Main." + primaryColumn +
				" FROM Main WHERE " + partitionSql + " ORDER BY " + sort);
			while (all.Next())
				allRows.emplace_back(all.Int(0), all.Double(1));
		}
		bool reindex = false;
		std::unordered_set<double> seenOrders;
		for (const auto& row : allRows)
		{
			if (!std::isfinite(row.second) || !seenOrders.insert(row.second).second)
				reindex = true;
		}
		Statement update(database, "UPDATE Main SET " + primaryColumn + " = ? WHERE lID = ?");
		const auto writeOrder = [&](int id, double value)
		{
			update.Bind(1, value);
			update.Bind(2, id);
			update.Next();
			if (sqlite3_changes(database) != 1)
				throw std::runtime_error("Ordering update did not affect exactly one clip");
			update.Reset();
		};
		// Swaps are computed from one visible snapshot. A selected neighbor is
		// never crossed, which keeps contiguous selections together.
		std::vector<std::pair<int, double>> visibleRows;
		{
			Statement visible(database, "SELECT Main.lID, Main." + primaryColumn +
				" FROM Main WHERE (" + filter + ") AND " + partitionSql + " ORDER BY " + sort);
			while (visible.Next())
				visibleRows.emplace_back(visible.Int(0), visible.Double(1));
		}
		const std::vector<std::pair<int, double>> originalVisibleRows = visibleRows;
		std::unordered_set<int> partitionTargets(current.targets.begin(), current.targets.end());
		bool partitionMoved = false;
		if (moveUp)
		{
			for (size_t index = 1; index < visibleRows.size(); ++index)
			{
				if (partitionTargets.count(visibleRows[index].first) != 0 &&
					partitionTargets.count(visibleRows[index - 1].first) == 0)
				{
					std::swap(visibleRows[index].first, visibleRows[index - 1].first);
					partitionMoved = true;
				}
			}
		}
		else
		{
			for (size_t index = visibleRows.size(); index-- > 1;)
			{
				if (partitionTargets.count(visibleRows[index - 1].first) != 0 &&
					partitionTargets.count(visibleRows[index].first) == 0)
				{
					std::swap(visibleRows[index].first, visibleRows[index - 1].first);
					partitionMoved = true;
				}
			}
		}
		if (!partitionMoved)
			continue;

		std::vector<int> desiredIds;
		for (const auto& row : visibleRows)
			desiredIds.push_back(row.first);
		if (reindex)
		{
			if (static_cast<double>(allRows.size()) > 9007199254740991.0)
				throw std::runtime_error("Too many clips for distinct finite order values");
			for (size_t index = 0; index < allRows.size(); ++index)
			{
				allRows[index].second = static_cast<double>(allRows.size() - index);
				writeOrder(allRows[index].first, allRows[index].second);
			}
			std::unordered_map<int, double> repairedOrders;
			for (const auto& row : allRows)
				repairedOrders[row.first] = row.second;
			for (size_t index = 0; index < visibleRows.size() && index < desiredIds.size(); ++index)
			{
				visibleRows[index].first = desiredIds[index];
				visibleRows[index].second = repairedOrders[originalVisibleRows[index].first];
			}
		}

		// The snapshot stores the order value of each old position. After the
		// in-memory swaps, assign those values to the rows now occupying them.
		std::unordered_map<int, double> originalOrders;
		for (const auto& row : allRows)
			originalOrders[row.first] = row.second;
		if (moveUp)
		{
			for (size_t index = 0; index < visibleRows.size(); ++index)
			{
				const int id = visibleRows[index].first;
				const double desired = visibleRows[index].second;
				if (originalOrders[id] != desired)
					writeOrder(id, desired);
			}
		}
		else
		{
			for (size_t index = visibleRows.size(); index-- > 0;)
			{
				const int id = visibleRows[index].first;
				const double desired = visibleRows[index].second;
				if (originalOrders[id] != desired)
					writeOrder(id, desired);
			}
		}
		result = { true, current.sticky, visibleRows.front().second };
	}
	if (result.moved)
		transaction.Commit();
	return result;
}
inline MoveResult Move(sqlite3* database, int targetId, int parentId,
	const std::string& visibleFilter, bool moveUp)
{
	return MoveSelection(database, { targetId }, parentId, visibleFilter, moveUp);
}

inline void UpgradeSortSchema(sqlite3* database)
{
	Transaction transaction(database);
	Execute(database, "CREATE TABLE IF NOT EXISTS DittoSortMigration("
		"name TEXT PRIMARY KEY, completed INTEGER NOT NULL)");
	bool convertedLegacyZeros = false;
	{
		Statement marker(database, "SELECT completed FROM DittoSortMigration WHERE name = 'legacy_zero_sticky_v1'");
		convertedLegacyZeros = marker.Next() && marker.Int(0) != 0;
	}
	bool hasPriorSortSchemaMarker = false;
	{
		Statement marker(database, "SELECT completed FROM DittoSortMigration WHERE name = 'sort_schema_v2'");
		hasPriorSortSchemaMarker = marker.Next() && marker.Int(0) != 0;
	}
	bool hasReplacementIndexes = false;
	{
		Statement indexes(database, "SELECT COUNT(*) FROM sqlite_master WHERE type = 'index' AND "
			"name COLLATE NOCASE IN ('Main_NoGroup', 'Main_TopLevelParentID', 'Main_TopLevel', 'Main_InGroup2')");
		hasReplacementIndexes = indexes.Next() && indexes.Int(0) != 0;
	}
	Execute(database, "UPDATE Main SET stickyClipOrder = -2147483647 WHERE stickyClipOrder IS NULL");
	Execute(database, "UPDATE Main SET stickyClipGroupOrder = -2147483647 WHERE stickyClipGroupOrder IS NULL");
	// The dedicated marker records only a zero conversion completed here.
	// Indexes on older databases leave deliberate pins and legacy zeros
	// indistinguishable, so those databases remain unchanged until the explicit
	// RepairLegacyZeroStickyOrders path is requested.
	if (!convertedLegacyZeros && !hasPriorSortSchemaMarker && !hasReplacementIndexes)
	{
		Execute(database, "UPDATE Main SET stickyClipOrder = -2147483647 WHERE stickyClipOrder = 0");
		Execute(database, "UPDATE Main SET stickyClipGroupOrder = -2147483647 WHERE stickyClipGroupOrder = 0");
		Execute(database, "INSERT OR REPLACE INTO DittoSortMigration(name, completed) "
			"VALUES('legacy_zero_sticky_v1', 1)");
	}
	Execute(database, "CREATE INDEX IF NOT EXISTS Data_ParentId_Format ON Data(lParentID COLLATE BINARY ASC, strClipBoardFormat COLLATE NOCASE ASC)");
	Execute(database, "CREATE INDEX IF NOT EXISTS Main_TopLevelParentID ON Main(lParentId ASC, stickyClipOrder DESC, bIsGroup ASC, clipOrder DESC)");
	Execute(database, "CREATE INDEX IF NOT EXISTS Main_TopLevel ON Main(stickyClipOrder DESC, bIsGroup ASC, clipOrder DESC)");
	Execute(database, "CREATE INDEX IF NOT EXISTS Main_InGroup2 ON Main(lParentId ASC, stickyClipGroupOrder DESC, bIsGroup ASC, clipGroupOrder DESC)");
	Execute(database, "DROP INDEX IF EXISTS Main_NoGroup");
	Execute(database, "DROP INDEX IF EXISTS Main_InGroup");
	transaction.Commit();
}

inline void RepairLegacyZeroStickyOrders(sqlite3* database)
{
	Transaction transaction(database);
	Execute(database, "CREATE TABLE IF NOT EXISTS DittoSortMigration("
		"name TEXT PRIMARY KEY, completed INTEGER NOT NULL)");
	Execute(database, "UPDATE Main SET stickyClipOrder = -2147483647 WHERE stickyClipOrder = 0");
	Execute(database, "UPDATE Main SET stickyClipGroupOrder = -2147483647 WHERE stickyClipGroupOrder = 0");
	Execute(database, "INSERT OR REPLACE INTO DittoSortMigration(name, completed) VALUES('legacy_zero_repair_v1', 1)");
	transaction.Commit();
}
inline void Optimize(sqlite3* database)
{
	ConnectionLock connectionLock(database);
	if (!sqlite3_get_autocommit(database))
		throw std::runtime_error("Statistics maintenance rejected while another SQLite transaction is active");
	Execute(database, "PRAGMA optimize=0x10002");
}
}
