#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace ListRequest
{
using Generation = std::uintptr_t;

enum class Kind { Page, Count, Restore };

struct Request
{
	Generation generation = 0;
	Kind kind = Kind::Page;
	int first = 0;
	int count = 0;
	bool firstPage = false;
	int retryCount = 0;
	std::vector<int> ids;
};

struct Position
{
	int id;
	int index;
};

inline bool HasPositionConflict(const std::vector<int>& loadedIds,
	const std::vector<Position>& requestedPositions)
{
	std::unordered_map<int, int> firstRowById;
	std::unordered_set<int> duplicateIds;
	for (std::size_t row = 0; row < loadedIds.size(); ++row)
	{
		const int id = loadedIds[row];
		if (id <= 0)
			continue;
		if (!firstRowById.emplace(id, static_cast<int>(row)).second)
			duplicateIds.insert(id);
	}
	for (const Position& position : requestedPositions)
	{
		if (duplicateIds.count(position.id) != 0)
			return true;
		const auto loaded = firstRowById.find(position.id);
		if (loaded != firstRowById.end() && loaded->second != position.index)
			return true;
	}
	return false;
}

struct RestoreSnapshot
{
	std::vector<int> ids;
	int focusId = -1;
	bool focusList = false;
};

// The window's critical section protects this state and its query/cache together.
class State
{
public:
	Generation Current() const { return m_generation; }
	bool Accepts(Generation generation) const { return generation == m_generation; }

	void Invalidate(bool preservePendingRestore = false)
	{
		++m_generation;
		m_requests.clear();
		m_positions.clear();
		if (!preservePendingRestore)
			m_pendingRestore = {};
		m_hasRestore = HasPendingRestore();
		m_restoreQueued = false;
		m_restoreReady = false;
	}

	void QueuePage(int first, int count, bool firstPage = false)
	{
		if (first < 0 || count <= 0)
			return;
		for (const auto& pending : m_requests)
		{
			if (pending.kind == Kind::Page && pending.first <= first &&
				static_cast<std::int64_t>(pending.first) + pending.count >= static_cast<std::int64_t>(first) + count)
				return;
		}
		Request request;
		request.generation = m_generation;
		request.first = first;
		request.count = count;
		request.firstPage = firstPage;
		m_requests.push_back(std::move(request));
	}

	void QueueCount(int retryCount = 0)
	{
		Request request;
		request.generation = m_generation;
		request.kind = Kind::Count;
		request.retryCount = retryCount;
		m_requests.push_back(std::move(request));
	}

	void QueueRestore(const std::vector<int>& ids, int focusId, bool focusList)
	{
		m_pendingRestore = { ids, focusId, focusList };
		m_positions.clear();
		m_hasRestore = HasPendingRestore();
		m_restoreQueued = m_hasRestore;
		m_restoreReady = false;
		if (!m_hasRestore)
		{
			m_pendingRestore = {};
			return;
		}
		Request request;
		request.generation = m_generation;
		request.kind = Kind::Restore;
		request.ids = ids;
		if (focusId > 0 && std::find(ids.begin(), ids.end(), focusId) == ids.end())
			request.ids.push_back(focusId);
		m_requests.push_back(std::move(request));
	}

	bool Pop(Request& request)
	{
		if (m_requests.empty())
			return false;
		request = std::move(m_requests.front());
		m_requests.pop_front();
		return true;
	}

	bool HasRestore() const { return m_hasRestore; }
	bool HasPendingRestore() const
	{
		return !m_pendingRestore.ids.empty() || m_pendingRestore.focusId > 0;
	}
	const RestoreSnapshot& PendingRestore() const { return m_pendingRestore; }
	const std::vector<int>& RestoreIds() const { return m_pendingRestore.ids; }

	bool CompleteRestore(Generation generation, std::vector<Position> positions)
	{
		if (!Accepts(generation) || !m_restoreQueued || m_restoreReady)
			return false;
		m_positions = std::move(positions);
		m_restoreReady = true;
		return true;
	}

	bool CancelRestore(Generation generation)
	{
		if (!Accepts(generation))
			return false;
		m_requests.erase(std::remove_if(m_requests.begin(), m_requests.end(),
			[generation](const Request& request) {
				return request.generation == generation && request.kind == Kind::Restore;
			}), m_requests.end());
		m_pendingRestore = {};
		m_positions.clear();
		m_hasRestore = false;
		m_restoreQueued = false;
		m_restoreReady = false;
		return true;
	}

	bool TakeRestore(Generation generation, std::vector<Position>& positions,
		int& focusId, bool& focusList)
	{
		if (!Accepts(generation) || !m_restoreReady)
			return false;
		positions = std::move(m_positions);
		focusId = m_pendingRestore.focusId;
		focusList = m_pendingRestore.focusList;
		m_pendingRestore = {};
		m_restoreQueued = false;
		m_restoreReady = false;
		// Keep HasRestore set until invalidation so a later COUNT cannot select the first row.
		return true;
	}

private:
	Generation m_generation = 0;
	std::deque<Request> m_requests;
	std::vector<Position> m_positions;
	RestoreSnapshot m_pendingRestore;
	bool m_hasRestore = false;
	bool m_restoreQueued = false;
	bool m_restoreReady = false;
};
}
