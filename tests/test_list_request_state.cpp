#include "ListRequestState.h"
#include <cassert>
#include <iostream>

int main()
{
	assert(!ListRequest::HasPositionConflict({ 11, 22, -1, 44 }, { { 11, 0 }, { 22, 1 }, { 44, 3 } }));
	assert(ListRequest::HasPositionConflict({ 11, 22, 44 }, { { 11, 2 } }));
	assert(ListRequest::HasPositionConflict({ 11, 22, 11 }, { { 11, 0 } }));
	assert(!ListRequest::HasPositionConflict({ -1, 0, 22 }, { { 22, 2 } }));

	ListRequest::State state;
	state.Invalidate();
	const auto firstGeneration = state.Current();
	state.QueuePage(0, 50, true);
	state.QueueCount();
	state.QueueRestore({ 41, 72 }, 72, true);

	ListRequest::Request firstPage;
	assert(state.Pop(firstPage));
	assert(firstPage.firstPage && firstPage.generation == firstGeneration);
	// A running old page cannot erase a request queued by a newer search.
	state.Invalidate();
	state.QueuePage(1000, 50, true);
	state.QueueCount();
	state.QueueRestore({ 99 }, 99, false);
	assert(!state.Accepts(firstPage.generation));
	assert(!state.CompleteRestore(firstGeneration, { { 41, 0 } }));

	ListRequest::Request request;
	assert(state.Pop(request));
	assert(request.first == 1000 && request.firstPage);
	assert(state.Pop(request) && request.kind == ListRequest::Kind::Count);
	assert(state.Pop(request) && request.kind == ListRequest::Kind::Restore);
	assert(request.ids == std::vector<int>{ 99 });
	assert(!state.Pop(request));
	// One coalesced wake drains every queued page; contained hints do not duplicate work.
	state.QueuePage(0, 50);
	state.QueuePage(10, 20);
	state.QueuePage(2000, 50);
	assert(state.Pop(request) && request.first == 0);
	assert(state.Pop(request) && request.first == 2000);
	assert(!state.Pop(request));

	const auto currentGeneration = state.Current();
	assert(state.CompleteRestore(currentGeneration, { { 99, 1009 } }));
	std::vector<ListRequest::Position> positions;
	int focusId = -1;
	bool focusList = true;
	assert(!state.TakeRestore(firstGeneration, positions, focusId, focusList));
	assert(state.TakeRestore(currentGeneration, positions, focusId, focusList));
	assert(positions.size() == 1 && positions[0].id == 99 && positions[0].index == 1009);
	assert(focusId == 99 && !focusList);
	assert(state.RestoreIds().empty());
	assert(!state.HasPendingRestore());
	assert(state.PendingRestore().focusId == -1 && !state.PendingRestore().focusList);
	assert(state.HasRestore());
	assert(!state.TakeRestore(currentGeneration, positions, focusId, focusList));
	assert(!state.CompleteRestore(currentGeneration, { { 99, 1009 } }));
	// A focused row may be outside the selected set; fetch it without selecting it.
	state.Invalidate();
	state.QueueRestore({ 41, 72 }, 99, false);
	assert(state.Pop(request) && request.ids == (std::vector<int>{ 41, 72, 99 }));
	assert(state.RestoreIds() == (std::vector<int>{ 41, 72 }));
	assert(state.CompleteRestore(state.Current(), { { 41, 100 }, { 72, 200 }, { 99, 300 } }));
	assert(state.TakeRestore(state.Current(), positions, focusId, focusList));
	assert(focusId == 99 && positions.size() == 3);
	// An already-posted restore notification is rejected after hide or refresh.
	state.Invalidate();
	state.QueueRestore({ 99 }, 99, true);
	const auto postedGeneration = state.Current();
	assert(state.CompleteRestore(postedGeneration, { { 99, 1009 } }));
	state.Invalidate();
	assert(!state.Accepts(postedGeneration));
	assert(!state.TakeRestore(postedGeneration, positions, focusId, focusList));

	// Hide must discard queued/ready results but retain the unapplied intent in both windows.
	for (bool workerCompleted : { false, true })
	{
		ListRequest::State hidden;
		hidden.Invalidate();
		hidden.QueueRestore({ 41, 72 }, 99, true);
		const auto hiddenGeneration = hidden.Current();
		assert(hidden.Pop(request) && request.kind == ListRequest::Kind::Restore);
		assert(request.ids == (std::vector<int>{ 41, 72, 99 }));
		if (workerCompleted)
			assert(hidden.CompleteRestore(hiddenGeneration, { { 41, 10 }, { 72, 20 }, { 99, 30 } }));
		hidden.Invalidate(true);
		assert(!hidden.Accepts(hiddenGeneration));
		assert(hidden.HasPendingRestore() && hidden.HasRestore());
		assert(hidden.RestoreIds() == (std::vector<int>{ 41, 72 }));
		assert(hidden.PendingRestore().focusId == 99 && hidden.PendingRestore().focusList);
		assert(!hidden.Pop(request));
		assert(!hidden.CompleteRestore(hiddenGeneration, { { 99, 30 } }));
		assert(!hidden.TakeRestore(hiddenGeneration, positions, focusId, focusList));
		assert(!hidden.CompleteRestore(hidden.Current(), { { 99, 30 } }));
		assert(!hidden.TakeRestore(hidden.Current(), positions, focusId, focusList));

		// Reopen and repeated refresh copy intent before cancellation, then query fresh positions.
		for (int refresh = 0; refresh < 3; ++refresh)
		{
			const auto pending = hidden.PendingRestore();
			const auto previousGeneration = hidden.Current();
			hidden.Invalidate();
			hidden.QueueRestore(pending.ids, pending.focusId, pending.focusList);
			assert(!hidden.CompleteRestore(previousGeneration, { { 99, 30 } }));
			assert(!hidden.TakeRestore(previousGeneration, positions, focusId, focusList));
			assert(hidden.Pop(request) && request.kind == ListRequest::Kind::Restore);
			assert(request.generation == hidden.Current());
			assert(request.ids == (std::vector<int>{ 41, 72, 99 }));
			assert(hidden.RestoreIds() == (std::vector<int>{ 41, 72 }));
			assert(hidden.PendingRestore().focusId == 99 && hidden.PendingRestore().focusList);
		}
		assert(hidden.CompleteRestore(hidden.Current(), { { 41, 110 }, { 72, 220 }, { 99, 330 } }));
		assert(!hidden.CompleteRestore(hidden.Current(), { { 99, 30 } }));
		assert(hidden.TakeRestore(hidden.Current(), positions, focusId, focusList));
		assert(positions.size() == 3 && positions[2].id == 99 && positions[2].index == 330);
		assert(focusId == 99 && focusList);
		assert(hidden.HasRestore() && !hidden.HasPendingRestore());
		assert(hidden.RestoreIds().empty());
		assert(hidden.PendingRestore().focusId == -1 && !hidden.PendingRestore().focusList);
		assert(!hidden.CompleteRestore(hidden.Current(), { { 99, 30 } }));
		assert(!hidden.TakeRestore(hidden.Current(), positions, focusId, focusList));
		hidden.Invalidate(true);
		assert(!hidden.HasRestore() && !hidden.HasPendingRestore());
	}

	// A newer user selection cancels the queued restoration without changing
	// the query generation, so its already-posted result cannot replace it.
	state.Invalidate();
	state.QueueRestore({ 41, 72 }, 99, false);
	const auto userSelectionGeneration = state.Current();
	assert(state.CompleteRestore(userSelectionGeneration, { { 41, 10 }, { 72, 20 }, { 99, 30 } }));
	assert(state.CancelRestore(userSelectionGeneration));
	assert(state.Accepts(userSelectionGeneration));
	assert(!state.HasRestore() && !state.HasPendingRestore());
	assert(!state.TakeRestore(userSelectionGeneration, positions, focusId, focusList));
	assert(!state.Pop(request));

	// A newer explicit selection/focus (including GoToEntry) supersedes a posted snapshot.
	state.Invalidate();
	state.QueueRestore({ 41, 72 }, 99, true);
	const auto supersededGeneration = state.Current();
	assert(state.CompleteRestore(supersededGeneration, { { 41, 10 }, { 72, 20 }, { 99, 30 } }));
	state.Invalidate();
	state.QueueRestore({ 800 }, 900, false);
	assert(!state.CompleteRestore(supersededGeneration, { { 99, 30 } }));
	assert(!state.TakeRestore(supersededGeneration, positions, focusId, focusList));
	assert(state.Pop(request) && request.ids == (std::vector<int>{ 800, 900 }));
	assert(state.RestoreIds() == (std::vector<int>{ 800 }));
	assert(state.CompleteRestore(state.Current(), { { 800, 100 }, { 900, 200 } }));
	assert(state.TakeRestore(state.Current(), positions, focusId, focusList));
	assert(focusId == 900 && !focusList);
	assert(state.PendingRestore().focusId == -1 && !state.PendingRestore().focusList);
	state.Invalidate();
	state.QueueRestore({ 1000 }, 1000, true);
	assert(state.CompleteRestore(state.Current(), { { 1000, 400 } }));
	assert(state.TakeRestore(state.Current(), positions, focusId, focusList));
	assert(positions.size() == 1 && positions[0].id == 1000 && focusId == 1000 && focusList);

	// Empty snapshots cannot complete; focus-only snapshots never imply selection.
	state.Invalidate();
	state.QueueRestore({}, -1, true);
	assert(!state.HasRestore() && !state.HasPendingRestore());
	assert(state.PendingRestore().focusId == -1 && !state.PendingRestore().focusList);
	assert(!state.Pop(request));
	assert(!state.CompleteRestore(state.Current(), {}));
	assert(!state.TakeRestore(state.Current(), positions, focusId, focusList));
	state.QueueRestore({}, 99, false);
	assert(state.HasPendingRestore() && state.RestoreIds().empty());
	assert(state.Pop(request) && request.ids == (std::vector<int>{ 99 }));
	assert(state.CompleteRestore(state.Current(), { { 99, 300 } }));
	assert(state.TakeRestore(state.Current(), positions, focusId, focusList));
	assert(focusId == 99 && !focusList && positions.size() == 1);

	// Missing rows and SQL failures complete with no selection and do not wait forever.
	state.Invalidate();
	state.QueueRestore({ 800 }, 800, true);
	assert(state.CompleteRestore(state.Current(), {}));
	assert(state.TakeRestore(state.Current(), positions, focusId, focusList));
	assert(positions.empty() && focusId == 800 && focusList);
	assert(state.HasRestore());
	assert(!state.HasPendingRestore());
	assert(state.PendingRestore().focusId == -1 && !state.PendingRestore().focusList);
	// An unrelated view clears an unapplied snapshot instead of carrying its focus forward.
	state.Invalidate();
	state.QueueRestore({ 41, 72 }, 99, true);
	state.Invalidate();
	assert(!state.HasRestore() && state.RestoreIds().empty());
	assert(state.PendingRestore().focusId == -1 && !state.PendingRestore().focusList);
	assert(!state.TakeRestore(currentGeneration, positions, focusId, focusList));
	std::cout << "list request state tests passed\n";
}
