#include "stdafx.h"
#include "QPasteWndThread.h"
#include "Misc.h"
#include "Options.h"
#include "QPasteWnd.h"
#include "cp_main.h"
#include "ListQueryBuilder.h"
#include <algorithm>

CQPasteWndThread::CQPasteWndThread(void)
{
	m_threadName = "CQPasteWndThread";
	m_waitTimeout = ONE_HOUR * 12;
	for (int eventId = 0; eventId < ECQPASTEWNDTHREADEVENTS_COUNT; ++eventId)
		AddEvent(eventId);
}

CQPasteWndThread::~CQPasteWndThread(void)
{
	StopAndWait();
}

void CQPasteWndThread::StopAndWait()
{
	if (!ThreadWasStarted())
		return;
	Stop(0);
	WaitForSingleObject(m_thread, INFINITE);
}

void CQPasteWndThread::OnTimeOut(void *param)
{
}

void CQPasteWndThread::OnEvent(int eventId, void *param)
{
	DWORD startTick = GetTickCount();
	switch (static_cast<eCQPasteWndThreadEvents>(eventId))
	{
	case LOAD_ACCELERATORS:
		OnLoadAccelerators(param);
		break;
	case UNLOAD_ACCELERATORS:
		OnUnloadAccelerators(param);
		break;
	case LOAD_ITEMS:
		OnLoadItems(param);
		break;
	case LOAD_EXTRA_DATA:
		OnLoadExtraData(param);
		break;
	}
	Log(StrF(_T("End of OnEvent, eventId: %s, Time: %d(ms)"),
		EnumName(static_cast<eCQPasteWndThreadEvents>(eventId)), GetTickCount() - startTick));
}

void CQPasteWndThread::OnLoadItems(void *param)
{
	CQPasteWnd* pasteWnd = static_cast<CQPasteWnd*>(param);
	while (!IsCancelled())
	{
		ListRequest::Request request;
		CListQueryContext query;
		{
			ATL::CCritSecLock csLock(pasteWnd->m_CritSection.m_sect);
			if (!pasteWnd->m_requests.Pop(request))
				break;
			query = pasteWnd->m_query;
		}
		auto accepts = [&]()
		{
			ATL::CCritSecLock csLock(pasteWnd->m_CritSection.m_sect);
			return !IsCancelled() && pasteWnd->m_requests.Accepts(request.generation);
		};
		if (!accepts())
			continue;

		std::vector<CMainTable> rows;
		std::vector<ListRequest::Position> positions;
		int count = 0;
		bool countSucceeded = false;
		try
		{
			if (request.kind == ListRequest::Kind::Count)
			{
				static CEvent updateTimeEvent(TRUE, TRUE, _T("Ditto_Update_Clip_Time"), NULL);
				WaitForSingleObject(updateTimeEvent, 2000);
				if (!accepts())
					continue;
				count = theApp.m_db.execScalar(query.countSql);
				countSucceeded = true;
			}
			else if (request.kind == ListRequest::Kind::Page)
			{
				CString sql = query.sql + StrF(_T(" LIMIT %d OFFSET %d"), request.count, request.first);
				CppSQLite3Query result = theApp.m_db.execQuery(sql);
				while (!result.eof() && accepts())
				{
					CMainTable row;
					CQPasteWnd::FillMainTable(row, result);
					rows.push_back(row);
					result.nextRow();
				}
			}
			else
			{
				CString positionsSql(ListQuery::BuildIdPositionsSql(std::wstring(query.filter),
					std::wstring(query.sort), request.ids).c_str());
				CString sql = _T("SELECT Main.*, Requested.position FROM Main INNER JOIN (") +
					positionsSql + _T(") AS Requested ON Requested.lID = Main.lID ORDER BY Requested.position");
				CppSQLite3Query result = theApp.m_db.execQuery(sql);
				while (!result.eof() && accepts())
				{
					CMainTable row;
					CQPasteWnd::FillMainTable(row, result);
					rows.push_back(row);
					positions.push_back({ result.getIntField(_T("lID")), result.getIntField(_T("position")) });
					result.nextRow();
				}
			}
		}
		catch (CppSQLite3Exception& error)
		{
			Log(StrF(_T("List request - SQLITE Exception %d - %s"), error.errorCode(), error.errorMessage()));
			rows.clear();
			positions.clear();
		}

		ATL::CCritSecLock csLock(pasteWnd->m_CritSection.m_sect);
		if (IsCancelled() || !pasteWnd->m_requests.Accepts(request.generation))
			continue;
		if (request.kind == ListRequest::Kind::Count)
		{
			// A failed COUNT must not publish the provisional value zero. Keep the
			// loaded page and make one bounded retry on this generation.
			if (countSucceeded)
				::PostMessage(pasteWnd->m_hWnd, NM_SET_LIST_COUNT, request.generation, count);
			else if (request.retryCount == 0)
				pasteWnd->m_requests.QueueCount(1);
		}
		else if (request.kind == ListRequest::Kind::Page)
		{
			if (!rows.empty())
			{
				const size_t end = request.first + rows.size();
				if (pasteWnd->m_listItems.size() < end)
					pasteWnd->m_listItems.resize(end);
				std::copy(rows.begin(), rows.end(), pasteWnd->m_listItems.begin() + request.first);
			}
			if (request.firstPage)
				pasteWnd->m_query.firstPageCount = static_cast<int>(rows.size());
			if (request.firstPage || !rows.empty())
				::PostMessage(pasteWnd->m_hWnd, NM_REFRESH_ROW, request.generation,
					request.firstPage ? FirstPageLoaded : RowsLoaded);
			if (request.firstPage)
				FireLoadAccelerators();
		}
		else
		{
			std::vector<int> loadedIds;
			loadedIds.reserve(pasteWnd->m_listItems.size());
			for (const CMainTable& row : pasteWnd->m_listItems)
				loadedIds.push_back(row.m_lID);
			const bool duplicateRow = ListRequest::HasPositionConflict(loadedIds, positions);
			if (duplicateRow)
			{
				// A paste can reorder the database after this restore query began.
				// Drop the stale cache and queue a fresh first page and restore under
				// a new generation instead of introducing duplicate IDs.
				const ListRequest::RestoreSnapshot pending = pasteWnd->m_requests.PendingRestore();
				pasteWnd->m_requests.Invalidate(true);
				pasteWnd->m_listItems.clear();
				pasteWnd->m_query.countReady = false;
				const int pageSize = pasteWnd->m_query.pageSize > 0 ? pasteWnd->m_query.pageSize : 32;
				pasteWnd->m_requests.QueuePage(0, pageSize, true);
				pasteWnd->m_requests.QueueCount();
				pasteWnd->m_requests.QueueRestore(pending.ids, pending.focusId, pending.focusList);
				continue;
			}
			std::vector<ListRequest::Position> loadedPositions;
			for (size_t index = 0; index < positions.size(); ++index)
			{
				const auto& position = positions[index];
				if (position.index < 0)
					continue;
				if (pasteWnd->m_listItems.size() <= static_cast<size_t>(position.index))
					pasteWnd->m_listItems.resize(static_cast<size_t>(position.index) + 1);
				pasteWnd->m_listItems[position.index] = rows[index];
				loadedPositions.push_back(position);
			}
			if (pasteWnd->m_requests.CompleteRestore(request.generation, std::move(loadedPositions)))
				::PostMessage(pasteWnd->m_hWnd, NM_REFRESH_ROW, request.generation, SelectionReady);
		}
	}
}

void ReduceMapItems(CF_DibTypeMap &mapItem, CCriticalSection &critSection, CString mapName)
{
	ATL::CCritSecLock csLock(critSection.m_sect);
	if (mapItem.size() <= 50)
		return;
	std::vector<INT64> counters;
	for (const auto& item : mapItem)
		counters.push_back(item.second.m_counter);
	std::sort(counters.begin(), counters.end());
	counters.erase(counters.begin(), counters.end() - 30);
	for (auto item = mapItem.begin(); item != mapItem.end();)
	{
		if (!std::binary_search(counters.begin(), counters.end(), item->second.m_counter))
			item = mapItem.erase(item);
		else
			++item;
	}
	Log(StrF(_T("Reduced %s cache, count: %d"), mapName, mapItem.size()));
}

void CQPasteWndThread::OnLoadExtraData(void *param)
{
	CQPasteWnd* pasteWnd = static_cast<CQPasteWnd*>(param);
	while (!IsCancelled())
	{
		CListExtraDataRequest request;
		{
			ATL::CCritSecLock csLock(pasteWnd->m_CritSection.m_sect);
			if (pasteWnd->m_ExtraDataLoadItems.empty())
				break;
			request = pasteWnd->m_ExtraDataLoadItems.front();
			pasteWnd->m_ExtraDataLoadItems.pop_front();
			if (!pasteWnd->m_requests.Accepts(request.generation))
				continue;
		}
		CClipFormatQListCtrl& format = request.format;
		{
			ATL::CCritSecLock csLock(pasteWnd->m_CritSection.m_sect);
			if (format.m_cfType == CF_DIB &&
				(pasteWnd->m_cf_dibCache.count(format.m_parentId) || pasteWnd->m_cf_NO_dibCache.count(format.m_parentId)))
				continue;
			if (format.m_cfType == theApp.m_RTFFormat &&
				(pasteWnd->m_cf_rtfCache.count(format.m_parentId) || pasteWnd->m_cf_NO_rtfCache.count(format.m_parentId)))
				continue;
		}

		BOOL found = theApp.GetClipData(format.m_parentId, format);
		if (!found && format.m_cfType == CF_DIB)
		{
			format.Free();
			format.m_cfType = theApp.m_PNG_Format;
			found = theApp.GetClipData(format.m_parentId, format);
		}
		const bool image = format.m_cfType == CF_DIB || format.m_cfType == theApp.m_PNG_Format;
		if (found && image && !IsCancelled())
		{
			HDC dc = GetDC(NULL);
			format.GetDibFittingToHeight(CDC::FromHandle(dc), request.rowHeight);
			ReleaseDC(NULL, dc);
		}
		{
			ATL::CCritSecLock csLock(pasteWnd->m_CritSection.m_sect);
			if (IsCancelled() || !pasteWnd->m_requests.Accepts(request.generation))
			{
				if (found && format.m_hgData)
				{
					format.m_autoDeleteData = true;
					format.Free();
				}
				continue;
			}
			if (found)
			{
				CF_DibTypeMap& cache = image ? pasteWnd->m_cf_dibCache : pasteWnd->m_cf_rtfCache;
				cache[format.m_parentId] = format;
				cache[format.m_parentId].m_autoDeleteData = true;
				format.m_autoDeleteData = false;
				if (format.m_clipRow >= 0 && format.m_clipRow < static_cast<int>(pasteWnd->m_listItems.size()) &&
					pasteWnd->m_listItems[format.m_clipRow].m_lID == format.m_parentId)
					::PostMessage(pasteWnd->m_hWnd, NM_REFRESH_ROW, request.generation, format.m_clipRow);
			}
			else
			{
				CF_NoDibTypeMap& cache = image ? pasteWnd->m_cf_NO_dibCache : pasteWnd->m_cf_NO_rtfCache;
				cache[format.m_parentId] = true;
			}
		}
		if (image)
			ReduceMapItems(pasteWnd->m_cf_dibCache, pasteWnd->m_CritSection, _T("image"));
		else if (format.m_cfType == theApp.m_RTFFormat)
			ReduceMapItems(pasteWnd->m_cf_rtfCache, pasteWnd->m_CritSection, _T("rtf"));
	}
}

void CQPasteWndThread::OnLoadAccelerators(void *param)
{
	CQPasteWnd* pasteWnd = static_cast<CQPasteWnd*>(param);
	std::vector<CAccel> records;
	bool querySucceeded = true;
	try
	{
		CppSQLite3Query clips = theApp.m_db.execQuery(_T("SELECT lID, lShortCut FROM Main WHERE lShortCut > 0"));
		while (!clips.eof())
		{
			CAccel accel;
			accel.Cmd = clips.getIntField(_T("lID"));
			accel.Key = clips.getIntField(_T("lShortCut"));
			accel.RefId = CHotKey::PASTE_OPEN_CLIP;
			records.push_back(accel);
			clips.nextRow();
		}
		CppSQLite3Query groups = theApp.m_db.execQuery(_T("SELECT lID, MoveToGroupShortCut FROM Main WHERE MoveToGroupShortCut > 0"));
		while (!groups.eof())
		{
			CAccel accel;
			accel.Cmd = groups.getIntField(_T("lID"));
			accel.Key = groups.getIntField(_T("MoveToGroupShortCut"));
			accel.RefId = CHotKey::MOVE_TO_GROUP;
			records.push_back(accel);
			groups.nextRow();
		}
	}
	catch (CppSQLite3Exception& error)
	{
		querySucceeded = false;
		Log(StrF(_T("Accelerator query failed: %d - %s"), error.errorCode(), error.errorMessage()));
	}
	ATL::CCritSecLock csLock(pasteWnd->m_CritSection.m_sect);
	if (!IsCancelled() && querySucceeded)
	{
		pasteWnd->m_pendingAcceleratorRecords = std::move(records);
		::PostMessage(pasteWnd->m_hWnd, NM_REFRESH_ROW, pasteWnd->m_requests.Current(), ReloadAccelerators);
	}
}
void CQPasteWndThread::OnUnloadAccelerators(void *param)
{
	CQPasteWnd* pasteWnd = static_cast<CQPasteWnd*>(param);
	ATL::CCritSecLock csLock(pasteWnd->m_CritSection.m_sect);
	if (!IsCancelled())
		::PostMessage(pasteWnd->m_hWnd, NM_REFRESH_ROW, pasteWnd->m_requests.Current(), ClearAccelerators);
}

CString CQPasteWndThread::EnumName(eCQPasteWndThreadEvents eventId)
{
	switch (eventId)
	{
	case LOAD_ACCELERATORS: return _T("Load Accelerators");
	case UNLOAD_ACCELERATORS: return _T("Unload Accelerators");
	case LOAD_ITEMS: return _T("Load clips");
	case LOAD_EXTRA_DATA: return _T("Load Extra Data (rtf/bitmaps)");
	}
	return _T("");
}
