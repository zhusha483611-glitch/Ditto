// This is an open source non-commercial project. Dear PVS-Studio, please check it.
// PVS-Studio Static Code Analyzer for C, C++ and C#: http://www.viva64.com

#include "stdafx.h"
#include "..\Shared\Tokenizer.h"
#include ".\qpastewnd.h"
#include "ActionEnums.h"
#include "Accels.h"
#include "CF_TextAggregator.h"
#include "CF_UnicodeTextAggregator.h"
#include "client.h"
#include "ClipCompare.h"
#include "CopyProperties.h"
#include "CP_Main.h"
#include "DimWnd.h"
#include "Fonts.h"
#include "FormatSQL.h"
#include "FriendPromptDlg.h"
#include "GroupName.h"
#include "htmlformataggregator.h"
#include "HyperLink.h"
#include "ListQueryBuilder.h"
#include "MainTableFunctions.h"
#include "Misc.h"
#include "MoveToGroupDlg.h"
#include "Path.h"
#include "ProcessPaste.h"
#include "QPasteWnd.h"
#include "SendMail.h"
#include <algorithm>
#include <map>
#include <unordered_set>
#include <signal.h>
#include "ListLayoutMath.h"
#include <tinyxml2.h>
#include "XmlFileLoad.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#undef THIS_FILE
static char THIS_FILE[] = __FILE__;
#endif 

#define QPASTE_TITLE			"Ditto"

#define ID_LIST_HEADER			0x201
#define ID_EDIT_SEARCH			0x202
#define ID_CANCEL				0x203
#define ID_GROUP_TEXT			0x204
#define ID_SHOW_GROUPS_BOTTOM	0x205
#define ID_SHOW_GROUPS_TOP		0x206
#define ID_BACK_BUTTON			0x207
#define ID_SEARCH_DESCRIPTION_BUTTON 0x208
#define ON_TOP_WARNING 0x209
#define ID_SYSTEM_BUTTON		0x210
#define ID_NO_SEARCH_RESULTS	0x211
#define ID_CHIP_BAR				0x212
#define ID_SIDEBAR				0x213


#define QPASTE_WIDTH			200
#define QPASTE_HEIGHT			200

#define TIMER_FILL_CACHE		1
#define TIMER_DO_SEARCH			2
#define TIMER_PASTE_FROM_MODIFER	3
#define TIMER_ERROR_MSG			4
#define TIMER_DRAG_HIDE_WINDOW	6
#define TIMER_DO_ACTION	7

#define THREAD_DO_QUERY				0
#define THREAD_EXIT_THREAD			1
#define THREAD_FILL_ACCELERATORS	2
#define THREAD_DESTROY_ACCELERATORS	3
#define THREAD_LOAD_ITEMS			4
#define THREAD_LOAD_EXTRA_DATA		5


/////////////////////////////////////////////////////////////////////////////
// CQPasteWnd

CQPasteWnd::CQPasteWnd()
{
	m_Title = QPASTE_TITLE;
	m_bHideWnd = true;
	m_strSQLSearch = "";
	m_strSearch = "";
	m_bHandleSearchTextChange = true;
	m_bModifersMoveActive = false;
	m_showScrollBars = false;
	m_leftSelectedCompareId = 0;
	m_extraDataCounter = 0;
	m_noSearchResults = false;
	m_bShowStarredClips = false;
	m_lastDbWrite = 0;
	m_pendingRefresh = false;
	m_lastNonActiveMouseMove = 0;
	m_typeFilter = CHIP_ALL;
	m_showSidebar = false;
}

CQPasteWnd::~CQPasteWnd()
{
	InvalidateListQuery();
	m_thread.StopAndWait();
	m_extraDataThread.StopAndWait();
}

BEGIN_MESSAGE_MAP(CQPasteWnd, CWndEx)
	//{{AFX_MSG_MAP(CQPasteWnd)
	ON_WM_ERASEBKGND()
	ON_WM_CREATE()
	ON_WM_SIZE()
	ON_WM_SETFOCUS()
	ON_WM_KILLFOCUS()
	ON_WM_ACTIVATE()
	ON_COMMAND(ID_MENU_LINESPERROW_1, OnMenuLinesperrow1)
	ON_COMMAND(ID_MENU_LINESPERROW_2, OnMenuLinesperrow2)
	ON_COMMAND(ID_MENU_LINESPERROW_3, OnMenuLinesperrow3)
	ON_COMMAND(ID_MENU_LINESPERROW_4, OnMenuLinesperrow4)
	ON_COMMAND(ID_MENU_LINESPERROW_5, OnMenuLinesperrow5)
	ON_COMMAND(ID_MENU_TRANSPARENCY_10, OnMenuTransparency10)
	ON_COMMAND(ID_MENU_TRANSPARENCY_15, OnMenuTransparency15)
	ON_COMMAND(ID_MENU_TRANSPARENCY_20, OnMenuTransparency20)
	ON_COMMAND(ID_MENU_TRANSPARENCY_25, OnMenuTransparency25)
	ON_COMMAND(ID_MENU_TRANSPARENCY_30, OnMenuTransparency30)
	ON_COMMAND(ID_MENU_TRANSPARENCY_40, OnMenuTransparency40)
	ON_COMMAND(ID_MENU_TRANSPARENCY_5, OnMenuTransparency5)
	ON_COMMAND(ID_MENU_TRANSPARENCY_NONE, OnMenuTransparencyNone)
	ON_COMMAND(ID_MENU_DELETE, OnMenuDelete)
	ON_COMMAND(ID_MENU_POSITIONING_ATCARET, OnMenuPositioningAtcaret)
	ON_COMMAND(ID_MENU_POSITIONING_ATCURSOR, OnMenuPositioningAtcursor)
	ON_COMMAND(ID_MENU_POSITIONING_ATPREVIOUSPOSITION, OnMenuPositioningAtpreviousposition)
	ON_COMMAND(ID_MENU_OPTIONS, OnMenuOptions)
	ON_COMMAND(ID_MENU_EXITPROGRAM, OnMenuExitprogram)
	ON_COMMAND(ID_MENU_TOGGLECONNECTCV, OnMenuToggleConnectCV)
	ON_COMMAND(ID_MENU_PROPERTIES, OnMenuProperties)
	ON_WM_CLOSE()
	ON_NOTIFY(LVN_BEGINDRAG, ID_LIST_HEADER, OnBegindrag)
	ON_NOTIFY(LVN_ITEMCHANGED, ID_LIST_HEADER, OnListItemChanged)
	ON_WM_SYSKEYDOWN()
	ON_NOTIFY(LVN_GETDISPINFO, ID_LIST_HEADER, GetDispInfo)
	ON_NOTIFY(LVN_ODFINDITEM, ID_LIST_HEADER, OnFindItem)
	ON_COMMAND(ID_MENU_FIRSTTENHOTKEYS_USECTRLNUM, OnMenuFirsttenhotkeysUsectrlnum)
	ON_COMMAND(ID_MENU_FIRSTTENHOTKEYS_SHOWHOTKEYTEXT, OnMenuFirsttenhotkeysShowhotkeytext)
	ON_COMMAND(ID_MENU_QUICKOPTIONS_ALLWAYSSHOWDESCRIPTION, OnMenuQuickoptionsAllwaysshowdescription)
	ON_COMMAND(ID_MENU_QUICKOPTIONS_DOUBLECLICKINGONCAPTION_TOGGLESALWAYSONTOP, OnMenuQuickoptionsDoubleclickingoncaptionTogglesalwaysontop)
	ON_COMMAND(ID_MENU_QUICKOPTIONS_DOUBLECLICKINGONCAPTION_ROLLUPWINDOW, OnMenuQuickoptionsDoubleclickingoncaptionRollupwindow)
	ON_COMMAND(ID_MENU_QUICKOPTIONS_DOUBLECLICKINGONCAPTION_TOGGLESALWAYSSHOWDESCRIPTION, OnMenuQuickoptionsDoubleclickingoncaptionTogglesshowdescription)
	ON_COMMAND(ID_MENU_QUICKOPTIONS_PROMPTFORNEWGROUPNAMES, OnMenuQuickoptionsPromptfornewgroupnames)
	ON_BN_CLICKED(ID_SHOW_GROUPS_BOTTOM, OnShowGroupsBottom)
	ON_BN_CLICKED(ID_SHOW_GROUPS_TOP, OnShowGroupsTop)
	ON_COMMAND(ID_MENU_VIEWGROUPS, OnMenuViewgroups)
	ON_COMMAND(ID_MENU_QUICKPROPERTIES_SETTONEVERAUTODELETE, OnMenuQuickpropertiesSettoneverautodelete)
	ON_COMMAND(ID_MENU_QUICKPROPERTIES_AUTODELETE, OnMenuQuickpropertiesAutodelete)
	ON_COMMAND(ID_MENU_QUICKPROPERTIES_REMOVEHOTKEY, OnMenuQuickpropertiesRemovehotkey)
	ON_COMMAND(ID_MENU_SENTTO_FRIEND_EIGHT, OnMenuSenttoFriendEight)
	ON_COMMAND(ID_MENU_SENTTO_FRIEND_ELEVEN, OnMenuSenttoFriendEleven)
	ON_COMMAND(ID_MENU_SENTTO_FRIEND_FIFTEEN, OnMenuSenttoFriendFifteen)
	ON_COMMAND(ID_MENU_SENTTO_FRIEND_FIVE, OnMenuSenttoFriendFive)
	ON_COMMAND(ID_MENU_SENTTO_FRIEND_FORE, OnMenuSenttoFriendFore)
	ON_COMMAND(ID_MENU_SENTTO_FRIEND_FORETEEN, OnMenuSenttoFriendForeteen)
	ON_COMMAND(ID_MENU_SENTTO_FRIEND_NINE, OnMenuSenttoFriendNine)
	ON_COMMAND(ID_MENU_SENTTO_FRIEND_SEVEN, OnMenuSenttoFriendSeven)
	ON_COMMAND(ID_MENU_SENTTO_FRIEND_SIX, OnMenuSenttoFriendSix)
	ON_COMMAND(ID_MENU_SENTTO_FRIEND_TEN, OnMenuSenttoFriendTen)
	ON_COMMAND(ID_MENU_SENTTO_FRIEND_THIRTEEN, OnMenuSenttoFriendThirteen)
	ON_COMMAND(ID_MENU_SENTTO_FRIEND_THREE, OnMenuSenttoFriendThree)
	ON_COMMAND(ID_MENU_SENTTO_FRIEND_TWELVE, OnMenuSenttoFriendTwelve)
	ON_COMMAND(ID_MENU_SENTTO_FRIEND_TWO, OnMenuSenttoFriendTwo)
	ON_COMMAND(ID_MENU_SENTTO_FRIENDONE, OnMenuSenttoFriendone)
	ON_COMMAND(ID_MENU_GROUPS_MOVETOGROUP, OnMenuGroupsMovetogroup)
	ON_COMMAND(ID_MENU_PASTEPLAINTEXTONLY, OnMenuPasteplaintextonly)
	ON_COMMAND(ID_MENU_HELP, OnMenuHelp)
	ON_COMMAND(ID_MENU_QUICKOPTIONS_FONT, OnMenuQuickoptionsFont)
	ON_COMMAND(ID_MENU_QUICKOPTIONS_SHOWTHUMBNAILS, OnMenuQuickoptionsShowthumbnails)
	ON_COMMAND(ID_MENU_QUICKOPTIONS_DRAWRTFTEXT, OnMenuQuickoptionsDrawrtftext)
	ON_COMMAND(ID_MENU_QUICKOPTIONS_PASTECLIPAFTERSELECTION, OnMenuQuickoptionsPasteclipafterselection)
	ON_EN_CHANGE(ID_EDIT_SEARCH, OnSearchEditChange)
	ON_COMMAND(ID_MENU_QUICKOPTIONS_FINDASYOUTYPE, OnMenuQuickoptionsFindasyoutype)
	ON_COMMAND(ID_MENU_QUICKOPTIONS_ENSUREENTIREWINDOWISVISIBLE, OnMenuQuickoptionsEnsureentirewindowisvisible)
	ON_COMMAND(ID_MENU_QUICKOPTIONS_SHOWCLIPSTHATAREINGROUPSINMAINLIST, OnMenuQuickoptionsShowclipsthatareingroupsinmainlist)
	ON_UPDATE_COMMAND_UI(ID_MENU_NEWGROUP, OnUpdateMenuNewgroup)
	ON_UPDATE_COMMAND_UI(ID_MENU_NEWGROUPSELECTION, OnUpdateMenuNewgroupselection)
	ON_UPDATE_COMMAND_UI(ID_MENU_ALLWAYSONTOP, OnUpdateMenuAllwaysontop)
	ON_UPDATE_COMMAND_UI(ID_MENU_VIEWFULLDESCRIPTION, OnUpdateMenuViewfulldescription)
	ON_UPDATE_COMMAND_UI(ID_MENU_VIEWGROUPS, OnUpdateMenuViewgroups)
	ON_UPDATE_COMMAND_UI(ID_MENU_PASTEPLAINTEXTONLY, OnUpdateMenuPasteplaintextonly)
	ON_UPDATE_COMMAND_UI(ID_MENU_DELETE, OnUpdateMenuDelete)
	ON_UPDATE_COMMAND_UI(ID_MENU_PROPERTIES, OnUpdateMenuProperties)
	ON_UPDATE_COMMAND_UI(ID_SPECIALPASTE_POSIXIFY_PATHS, &CQPasteWnd::OnUpdateSpecialPosixifyPaths)
	ON_COMMAND(ID_QUICKOPTIONS_PROMPTTODELETECLIP, OnPromptToDeleteClip)
	ON_COMMAND(ID_STICKYCLIPS_MAKETOPSTICKYCLIP, OnMakeTopStickyClip)
	ON_COMMAND(ID_STICKYCLIPS_MAKELASTSTICKYCLIP, OnMakeLastStickyClip)
	ON_COMMAND(ID_STICKYCLIPS_REMOVESTICKYSETTING, OnRemoveSticky)
	ON_COMMAND(ID_QUICKOPTIONS_ELEVATEPREVILEGESTOPASTEINTOELEVATEDAPPS, OnElevateAppToPasteIntoElevatedApp)

	ON_WM_DESTROY()

	//}}AFX_MSG_MAP
	ON_MESSAGE(NM_SEARCH_ENTER_PRESSED, OnSearchEnterKeyPressed)
	ON_MESSAGE(NM_COPY_CLIP, OnCopyClip)
	ON_MESSAGE(NM_END, OnListEnd)
	ON_MESSAGE(CB_SEARCH, OnSearch)
	ON_MESSAGE(NM_DELETE, OnDelete)
	ON_NOTIFY(NM_GETTOOLTIPTEXT, ID_LIST_HEADER, OnGetToolTipText)
	ON_MESSAGE(NM_SELECT_DB_ID, OnListSelect_DB_ID)
	ON_MESSAGE(WM_REFRESH_VIEW, OnRefreshView)
	ON_MESSAGE(WM_RELOAD_CLIP_IN_UI, OnReloadClipInUI)
	ON_WM_NCLBUTTONDBLCLK()
	ON_WM_WINDOWPOSCHANGING()
	ON_COMMAND(ID_VIEWCAPTIONBARON_RIGHT, OnViewcaptionbaronRight)
	ON_COMMAND(ID_VIEWCAPTIONBARON_BOTTOM, OnViewcaptionbaronBottom)
	ON_COMMAND(ID_VIEWCAPTIONBARON_LEFT, OnViewcaptionbaronLeft)
	ON_COMMAND(ID_VIEWCAPTIONBARON_TOP, OnViewcaptionbaronTop)
	ON_COMMAND(ID_MENU_AUTOHIDE, OnMenuAutohide)
	ON_COMMAND(ID_MENU_VIEWFULLDESCRIPTION, OnMenuViewfulldescription)
	ON_COMMAND(ID_MENU_ALLWAYSONTOP, OnMenuAllwaysontop)
	ON_COMMAND(ID_MENU_NEWGROUP, OnMenuNewGroup)
	ON_COMMAND(ID_MENU_NEWGROUPSELECTION, OnMenuNewGroupSelection)
	ON_MESSAGE(NM_GROUP_TREE_MESSAGE, OnGroupTreeMessage)
	ON_COMMAND(ID_BACK_BUTTON, OnBackButton)
	ON_COMMAND(ID_SYSTEM_BUTTON, OnSystemButton)
	ON_MESSAGE(CB_UPDOWN, OnUpDown)
	ON_MESSAGE(NM_INACTIVE_TOOLTIPWND, OnToolTipWndInactive)
	ON_MESSAGE(NM_SET_LIST_COUNT, OnSetListCount)
	ON_MESSAGE(NM_REFRESH_ROW, OnRefeshRow)
	ON_MESSAGE(NM_ITEM_DELETED, OnItemDeleted)
	ON_WM_TIMER()
	ON_COMMAND(ID_MENU_EXPORT, OnMenuExport)
	ON_COMMAND(ID_MENU_IMPORT, OnMenuImport)
	ON_COMMAND(ID_QUICKPROPERTIES_REMOVEQUICKPASTE, OnQuickpropertiesRemovequickpaste)
	ON_COMMAND(ID_MENU_EDITITEM, OnMenuEdititem)
	ON_COMMAND(ID_MENU_NEWCLIP, OnMenuNewclip)
	ON_UPDATE_COMMAND_UI(ID_MENU_EDITITEM, OnUpdateMenuEdititem)
	ON_UPDATE_COMMAND_UI(ID_MENU_NEWCLIP, OnUpdateMenuNewclip)
	ON_WM_CTLCOLOR_REFLECT()
	ON_MESSAGE(NM_ALL_SELECTED, OnSelectAll)
	ON_MESSAGE(NM_SHOW_HIDE_SCROLLBARS, OnShowHideScrollBar)
	ON_MESSAGE(NM_UPDATE_SCROLLBAR, OnUpdateScrollBar)
	ON_MESSAGE(NM_CANCEL_SEARCH, OnCancelFilter)
	ON_MESSAGE(NM_POST_OPTIONS_WINDOW, OnPostOptions)
	ON_MESSAGE(NM_CHIP_CLICKED, OnChipClicked)
	ON_MESSAGE(NM_SIDEBAR_VIEW_CLICKED, OnSidebarViewClicked)
	ON_COMMAND(ID_MENU_SEARCHDESCRIPTION, OnMenuSearchDescription)
	ON_COMMAND(ID_MENU_SEARCHFULLTEXT, OnMenuSearchFullText)
	ON_COMMAND(ID_MENU_SEARCHQUICKPASTE, OnMenuSearchQuickPaste)
	ON_COMMAND(ID_MENU_SHOWSTARREDCLIPS, OnMenuShowStarredClips)
	ON_COMMAND(ID_MENU_CONTAINSTEXTSEARCHONLY, OnMenuSimpleTextSearch)

	ON_COMMAND(ID_QUICKOPTIONS_SHOWINTASKBAR, &CQPasteWnd::OnQuickoptionsShowintaskbar)
	ON_COMMAND(ID_EXPORT_EXPORTTOTEXTFILE, &CQPasteWnd::OnExportExporttotextfile)
	ON_COMMAND(ID_COMPARE_COMPARE, &CQPasteWnd::OnCompareCompare)
	ON_COMMAND(ID_COMPARE_SELECTLEFTCOMPARE, &CQPasteWnd::OnCompareSelectleftcompare)
	ON_COMMAND(ID_COMPARE_COMPAREAGAINST, &CQPasteWnd::OnCompareCompareagainst)
	ON_UPDATE_COMMAND_UI(ID_COMPARE_COMPARE, &CQPasteWnd::OnUpdateCompareCompare)
	ON_MESSAGE(NM_SHOW_PROPERTIES, OnShowProperties)
	ON_MESSAGE(NM_NEW_GROUP, OnNewGroup)
	ON_MESSAGE(NM_DELETE_ID, OnDeleteId)
	ON_COMMAND(ID_MENU_REGULAREXPRESSIONSEARCH, &CQPasteWnd::OnMenuRegularexpressionsearch)

	ON_COMMAND(ID_IMPORT_EXPORTTOGOOGLETRANSLATE, &CQPasteWnd::OnImportExporttogoogletranslate)
	ON_UPDATE_COMMAND_UI(ID_IMPORT_EXPORTTOGOOGLETRANSLATE, &CQPasteWnd::OnUpdateImportExporttogoogletranslate)
	ON_COMMAND(ID_IMPORT_EXPORTCLIP_BITMAP, &CQPasteWnd::OnImportExportclipBitmap)
	ON_UPDATE_COMMAND_UI(ID_IMPORT_EXPORTCLIP_BITMAP, &CQPasteWnd::OnUpdateImportExportclipBitmap)

	ON_COMMAND(ID_MENU_WILDCARDSEARCH, &CQPasteWnd::OnMenuWildcardsearch)

	ON_COMMAND(ID_MENU_SAVECURRENTCLIPBOARD, &CQPasteWnd::OnMenuSavecurrentclipboard)
	ON_UPDATE_COMMAND_UI(ID_MENU_SAVECURRENTCLIPBOARD, &CQPasteWnd::OnUpdateMenuSavecurrentclipboard)
	ON_MESSAGE(NM_MOVE_TO_GROUP, OnListMoveSelectionToGroup)
	ON_COMMAND(ID_CLIPORDER_MOVEUP, &CQPasteWnd::OnCliporderMoveup)
	ON_UPDATE_COMMAND_UI(ID_CLIPORDER_MOVEUP, &CQPasteWnd::OnUpdateCliporderMoveup)
	ON_COMMAND(ID_CLIPORDER_MOVEDOWN, &CQPasteWnd::OnCliporderMovedown)
	ON_UPDATE_COMMAND_UI(ID_CLIPORDER_MOVEDOWN, &CQPasteWnd::OnUpdateCliporderMovedown)
	ON_COMMAND(ID_CLIPORDER_MOVETOTOP, &CQPasteWnd::OnCliporderMovetotop)
	ON_UPDATE_COMMAND_UI(ID_CLIPORDER_MOVETOTOP, &CQPasteWnd::OnUpdateCliporderMovetotop)
	ON_COMMAND(ID_MENU_FILTERON, &CQPasteWnd::OnMenuFilteron)
	ON_UPDATE_COMMAND_UI(ID_MENU_FILTERON, &CQPasteWnd::OnUpdateMenuFilteron)
	ON_COMMAND(ID_MENU_GOTOENTRY, &CQPasteWnd::OnMenuGoToEntry)
	ON_UPDATE_COMMAND_UI(ID_MENU_GOTOENTRY, &CQPasteWnd::OnUpdateMenuGoToEntry)
	ON_BN_CLICKED(ON_TOP_WARNING, OnAlwaysOnTopClicked)

	ON_COMMAND(ID_SPECIALPASTE_UPPERCASE, &CQPasteWnd::OnSpecialpasteUppercase)
	ON_UPDATE_COMMAND_UI(ID_SPECIALPASTE_UPPERCASE, &CQPasteWnd::OnUpdateSpecialpasteUppercase)
	ON_COMMAND(ID_SPECIALPASTE_LOWERCASE, &CQPasteWnd::OnSpecialpasteLowercase)
	ON_UPDATE_COMMAND_UI(ID_SPECIALPASTE_LOWERCASE, &CQPasteWnd::OnUpdateSpecialpasteLowercase)
	ON_COMMAND(ID_SPECIALPASTE_CAPITALIZE, &CQPasteWnd::OnSpecialpasteCapitalize)
	ON_UPDATE_COMMAND_UI(ID_SPECIALPASTE_CAPITALIZE, &CQPasteWnd::OnUpdateSpecialpasteCapitalize)
	ON_COMMAND(ID_SPECIALPASTE_SENTENCE, &CQPasteWnd::OnSpecialpasteSentence)
	ON_UPDATE_COMMAND_UI(ID_SPECIALPASTE_SENTENCE, &CQPasteWnd::OnUpdateSpecialpasteSentence)
	ON_COMMAND(ID_SPECIALPASTE_REMOVELINEFEEDS, &CQPasteWnd::OnSpecialpasteRemovelinefeeds)
	ON_UPDATE_COMMAND_UI(ID_SPECIALPASTE_REMOVELINEFEEDS, &CQPasteWnd::OnUpdateSpecialpasteRemovelinefeeds)
	ON_COMMAND(ID_SPECIALPASTE_PASTE, &CQPasteWnd::OnSpecialpastePaste)
	ON_UPDATE_COMMAND_UI(ID_SPECIALPASTE_PASTE, &CQPasteWnd::OnUpdateSpecialpastePaste)
	ON_COMMAND(ID_SPECIALPASTE_PASTE32919, &CQPasteWnd::OnSpecialpastePaste32919)
	ON_UPDATE_COMMAND_UI(ID_SPECIALPASTE_PASTE32919, &CQPasteWnd::OnUpdateSpecialpastePaste32919)
	ON_COMMAND(ID_SPECIALPASTE_TYPOGLYCEMIA, &CQPasteWnd::OnSpecialpasteTypoglycemia)
	ON_UPDATE_COMMAND_UI(ID_SPECIALPASTE_TYPOGLYCEMIA, &CQPasteWnd::OnUpdateSpecialpasteTypoglycemia)
	ON_NOTIFY(NM_CLICK, ID_LIST_HEADER, &CQPasteWnd::OnNMClickList1)
	ON_NOTIFY(NM_DBLCLK, ID_LIST_HEADER, &CQPasteWnd::OnNMDblclkList1)
	ON_NOTIFY(NM_RCLICK, ID_LIST_HEADER, &CQPasteWnd::OnNMRClickList1)
	ON_NOTIFY(NM_RDBLCLK, ID_LIST_HEADER, &CQPasteWnd::OnNMRDblclkList1)
	ON_COMMAND(ID_QUICKOPTIONS_SHOWTEXTFORFIRSTTENCOPYHOTKEYS, &CQPasteWnd::OnQuickoptionsShowtextforfirsttencopyhotkeys)
	ON_UPDATE_COMMAND_UI(ID_QUICKOPTIONS_SHOWTEXTFORFIRSTTENCOPYHOTKEYS, &CQPasteWnd::OnUpdateQuickoptionsShowtextforfirsttencopyhotkeys)
	ON_COMMAND(ID_QUICKOPTIONS_SHOWINDICATORACLIPHASBEENPASTED, &CQPasteWnd::OnQuickoptionsShowindicatoracliphasbeenpasted)
	ON_UPDATE_COMMAND_UI(ID_QUICKOPTIONS_SHOWINDICATORACLIPHASBEENPASTED, &CQPasteWnd::OnUpdateQuickoptionsShowindicatoracliphasbeenpasted)
	ON_COMMAND(ID_GROUPS_TOGGLELASTGROUP, &CQPasteWnd::OnGroupsTogglelastgroup)
	ON_UPDATE_COMMAND_UI(ID_GROUPS_TOGGLELASTGROUP, &CQPasteWnd::OnUpdateGroupsTogglelastgroup)
	ON_UPDATE_COMMAND_UI(ID_STICKYCLIPS_MAKETOPSTICKYCLIP, &CQPasteWnd::OnUpdateStickyclipsMaketopstickyclip)
	ON_UPDATE_COMMAND_UI(ID_STICKYCLIPS_MAKELASTSTICKYCLIP, &CQPasteWnd::OnUpdateStickyclipsMakelaststickyclip)
	ON_UPDATE_COMMAND_UI(ID_STICKYCLIPS_REMOVESTICKYSETTING, &CQPasteWnd::OnUpdateStickyclipsRemovestickysetting)
	ON_COMMAND(ID_SPECIALPASTE_PASTE32927, &CQPasteWnd::OnSpecialpastePaste32927)
	ON_UPDATE_COMMAND_UI(ID_SPECIALPASTE_PASTE32927, &CQPasteWnd::OnUpdateSpecialpastePaste32927)
	ON_COMMAND(ID_MENU_GLOBALHOTKEYS32933, &CQPasteWnd::OnMenuGlobalhotkeys32933)
	ON_COMMAND(ID_MENU_DELETECLIPDATA32934, &CQPasteWnd::OnMenuDeleteclipdata32934)
	ON_COMMAND(ID_MENU_IMPORTCLIP32935, &CQPasteWnd::OnMenuImportclip32935)
	ON_COMMAND(ID_MENU_NEWCLIP32937, &CQPasteWnd::OnMenuNewclip32937)
	ON_UPDATE_COMMAND_UI(ID_MENU_IMPORTCLIP32935, &CQPasteWnd::OnUpdateMenuImportclip32935)
	ON_UPDATE_COMMAND_UI(ID_MENU_NEWCLIP32937, &CQPasteWnd::OnUpdateMenuNewclip32937)
	ON_UPDATE_COMMAND_UI(ID_MENU_GLOBALHOTKEYS32933, &CQPasteWnd::OnUpdateMenuGlobalhotkeys32933)
	ON_UPDATE_COMMAND_UI(ID_MENU_DELETECLIPDATA32934, &CQPasteWnd::OnUpdateMenuDeleteclipdata32934)
	ON_MESSAGE(NM_FOCUS_ON_SEARCH, OnSearchFocused)
	ON_COMMAND(ID_CLIPORDER_REPLACETOPSTICKYCLIP, &CQPasteWnd::OnCliporderReplacetopstickyclip)
	ON_UPDATE_COMMAND_UI(ID_CLIPORDER_REPLACETOPSTICKYCLIP, &CQPasteWnd::OnUpdateCliporderReplacetopstickyclip)
	ON_COMMAND(ID_SENDTO_PROMPTFORNAME, &CQPasteWnd::OnSendtoPromptforname)
	ON_UPDATE_COMMAND_UI(ID_SENDTO_PROMPTFORNAME, &CQPasteWnd::OnUpdateSendtoPromptforname)
	ON_COMMAND(ID_IMPORT_IMPORTCOPIEDFILE, &CQPasteWnd::OnImportImportcopiedfile)
	ON_UPDATE_COMMAND_UI(ID_IMPORT_IMPORTCOPIEDFILE, &CQPasteWnd::OnUpdateImportImportcopiedfile)
	ON_UPDATE_COMMAND_UI(32775, &CQPasteWnd::OnUpdate32775)
	ON_COMMAND_RANGE(CustomFriendStartId, (CustomFriendStartId + MaxCustomFriends + 1), OnCustomSendToFriend)
	ON_MESSAGE(WM_DPICHANGED, OnDpiChanged)
	ON_COMMAND(ID_CLIPORDER_MOVETOLAST, &CQPasteWnd::OnCliporderMovetolast)
	ON_UPDATE_COMMAND_UI(ID_CLIPORDER_MOVETOLAST, &CQPasteWnd::OnUpdateCliporderMovetolast)
	ON_COMMAND(ID_SPECIALPASTE_PASTE32945, &CQPasteWnd::OnSpecialpastePasteDontUpdateOrder)
	ON_UPDATE_COMMAND_UI(ID_SPECIALPASTE_PASTE32945, &CQPasteWnd::OnUpdateOnSpecialPasteDontUpdateOrder)
	ON_COMMAND(ID_SPECIALPASTE_TRIM, &CQPasteWnd::OnSpecialpasteTrim)
	ON_COMMAND(ID_SPECIALPASTE_POSIXIFY_PATHS , &CQPasteWnd::OnSpecialpastePosixifyPaths)
	ON_UPDATE_COMMAND_UI(ID_SPECIALPASTE_TRIM, &CQPasteWnd::OnUpdateSpecialpasteTrim)
	ON_COMMAND(ID_TRANSPARENCY_INCREASE, &CQPasteWnd::OnTransparencyIncrease)
	ON_UPDATE_COMMAND_UI(ID_TRANSPARENCY_INCREASE, &CQPasteWnd::OnUpdateTransparencyIncrease)
	ON_COMMAND(ID_TRANSPARENCY_DECREASE, &CQPasteWnd::OnTransparencyDecrease)
	ON_UPDATE_COMMAND_UI(ID_TRANSPARENCY_DECREASE, &CQPasteWnd::OnUpdateTransparencyDecrease)
	ON_COMMAND(ID_TRANSPARENCY_TOGGLE, &CQPasteWnd::OnTransparencyToggle)
	ON_UPDATE_COMMAND_UI(ID_TRANSPARENCY_TOGGLE, &CQPasteWnd::OnUpdateTransparencyToggle)
	ON_UPDATE_COMMAND_UI(ID_MENU_TRANSPARENCY_NONE, &CQPasteWnd::OnUpdateTransparencyNone)
	ON_UPDATE_COMMAND_UI(ID_MENU_TRANSPARENCY_5, &CQPasteWnd::OnUpdateTransparency5)
	ON_UPDATE_COMMAND_UI(ID_MENU_TRANSPARENCY_10, &CQPasteWnd::OnUpdateTransparency10)
	ON_UPDATE_COMMAND_UI(ID_MENU_TRANSPARENCY_15, &CQPasteWnd::OnUpdateTransparency15)
	ON_UPDATE_COMMAND_UI(ID_MENU_TRANSPARENCY_20, &CQPasteWnd::OnUpdateTransparency20)
	ON_UPDATE_COMMAND_UI(ID_MENU_TRANSPARENCY_25, &CQPasteWnd::OnUpdateTransparency25)
	ON_UPDATE_COMMAND_UI(ID_MENU_TRANSPARENCY_30, &CQPasteWnd::OnUpdateTransparency30)
	ON_UPDATE_COMMAND_UI(ID_TRANSPARENCY_35, &CQPasteWnd::OnUpdateTransparency35)
	ON_UPDATE_COMMAND_UI(ID_MENU_TRANSPARENCY_40, &CQPasteWnd::OnUpdateTransparency40)
	ON_COMMAND(ID_TRANSPARENCY_35, &CQPasteWnd::OnTransparency35)
	ON_COMMAND(ID_IMPORT_EMAILTO, &CQPasteWnd::OnImportEmailto)
	ON_UPDATE_COMMAND_UI(ID_IMPORT_EMAILTO, &CQPasteWnd::OnUpdateImportEmailto)
	ON_COMMAND(ID_IMPORT_GMAIL, &CQPasteWnd::OnImportGmail)
	ON_UPDATE_COMMAND_UI(ID_IMPORT_GMAIL, &CQPasteWnd::OnUpdateImportGmail)
	ON_COMMAND(ID_IMPORT_EMAILTOASATTACHMENT, &CQPasteWnd::OnImportEmailtoasattachment)
	ON_UPDATE_COMMAND_UI(ID_IMPORT_EMAILTOASATTACHMENT, &CQPasteWnd::OnUpdateImportEmailtoasattachment)
	ON_COMMAND(ID_SPECIALPASTE_SLUGIFY, &CQPasteWnd::OnSpecialpasteSlugify)
	ON_UPDATE_COMMAND_UI(ID_SPECIALPASTE_SLUGIFY, &CQPasteWnd::OnUpdateSpecialpasteSlugify)
	ON_COMMAND(ID_IMPORT_EMAIL_CONTENT_ATTACH, &CQPasteWnd::OnImportEmailContentAttach)
	ON_UPDATE_COMMAND_UI(ID_IMPORT_EMAIL_CONTENT_ATTACH, &CQPasteWnd::OnUpdateImportEmailContentAttach)
	ON_COMMAND(ID_SPECIALPASTE_TOGGLECASE, &CQPasteWnd::OnSpecialpasteTogglecase)
	ON_UPDATE_COMMAND_UI(ID_SPECIALPASTE_TOGGLECASE, &CQPasteWnd::OnUpdateSpecialpasteTogglecase)
	ON_COMMAND(ID_FIRST_SHOWSTARTUPMESSAGE, &CQPasteWnd::OnFirstShowstartupmessage)

	ON_COMMAND(ID_MENU_RESTOREDATABSAE, &CQPasteWnd::OnFirstRestoreDb)
	ON_COMMAND(ID_MENU_BACKUPDATABASE, &CQPasteWnd::OnFirstBackupDb)
	ON_COMMAND(ID_MENU_DELETEALLNONUSEDCLIPS, &CQPasteWnd::OnMenuDeleteallnonusedclips)
	ON_UPDATE_COMMAND_UI(ID_MENU_DELETEALLNONUSEDCLIPS, &CQPasteWnd::OnUpdateMenuDeleteallnonusedclips)
	ON_COMMAND(ID_IMPORT_SETDRAGFILENAME, &CQPasteWnd::OnImportSetdragfilename)
	ON_UPDATE_COMMAND_UI(ID_IMPORT_SETDRAGFILENAME, &CQPasteWnd::OnUpdateImportSetdragfilename)
	ON_COMMAND(ID_SPECIALPASTE_CAMELCASE, &CQPasteWnd::OnSpecialpasteCamelcase)
	ON_UPDATE_COMMAND_UI(ID_SPECIALPASTE_CAMELCASE, &CQPasteWnd::OnUpdateSpecialpasteCamelcase)

	ON_COMMAND(ID_SPECIALPASTE_MULTIPLEIMAGESHORIZONTALLY, &CQPasteWnd::OnSpecialpasteMultipleImagesHorz)
	ON_UPDATE_COMMAND_UI(ID_SPECIALPASTE_MULTIPLEIMAGESHORIZONTALLY, &CQPasteWnd::OnUpdateSpecialpasteMultipleImagesHorz)

	ON_COMMAND(ID_SPECIALPASTE_MULTIPLEIMAGESVERTICALLY, &CQPasteWnd::OnSpecialpasteMultipleImagesVert)
	ON_UPDATE_COMMAND_UI(ID_SPECIALPASTE_MULTIPLEIMAGESVERTICALLY, &CQPasteWnd::OnUpdateSpecialpasteMultipleImagesVert)

	ON_COMMAND(ID_SPECIALPASTE_ASCIITEXTONLY, &CQPasteWnd::OnSpecialpasteAsciitextonly)
	ON_UPDATE_COMMAND_UI(ID_SPECIALPASTE_ASCIITEXTONLY, &CQPasteWnd::OnUpdateSpecialpasteAsciitextonly)
		ON_COMMAND(ID_IMPORT_EXPORTTOWEBSEARCH, &CQPasteWnd::OnImportExporttowebsearch)
		ON_UPDATE_COMMAND_UI(ID_IMPORT_EXPORTTOWEBSEARCH, &CQPasteWnd::OnUpdateImportExporttowebsearch)
		ON_COMMAND(ID_SPECIALPASTE_PASTENEWGUID, &CQPasteWnd::OnSpecialpastePastenewguid)
		ON_UPDATE_COMMAND_UI(ID_SPECIALPASTE_PASTENEWGUID, &CQPasteWnd::OnUpdateSpecialpastePastenewguid)
		ON_COMMAND(ID_SPECIALPASTE_PASTEASIMAGE, &CQPasteWnd::OnSpecialpastePasteAsImage)
		ON_UPDATE_COMMAND_UI(ID_SPECIALPASTE_PASTEASIMAGE, &CQPasteWnd::OnUpdateSpecialpastePasteAsImage)
		END_MESSAGE_MAP()


/////////////////////////////////////////////////////////////////////////////
// CQPasteWnd message handlers

HBRUSH CQPasteWnd::CtlColor(CDC* pDC, UINT nCtlColor)
{
	pDC->SetBkMode(TRANSPARENT);

	return (HBRUSH)GetStockObject(NULL_BRUSH);
}

BOOL CQPasteWnd::Create(CRect rect, CWnd* pParentWnd)
{
	return CWndEx::Create(rect, pParentWnd);
}

// Forward declarations: defined near the bottom of this file, used by OnCreate.
static void LoadPastSearchesInto(CSymbolEdit& edit, const CString& values);
static CString SavePastSearchesFrom(const CSymbolEdit& edit);

int CQPasteWnd::OnCreate(LPCREATESTRUCT lpCreateStruct)
{
	if (CWndEx::OnCreate(lpCreateStruct) == -1)
	{
		return -1;
	}

	HICON b = (HICON)LoadImage(AfxGetInstanceHandle(), MAKEINTRESOURCE(IDR_MAINFRAME), IMAGE_ICON, 64, 64, LR_SHARED);
	SetIcon(b, TRUE);

	//BOOL b = this->Register(this);

	SetWindowText(_T(QPASTE_TITLE));

	m_search.Create(WS_TABSTOP | WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, CRect(0, 0, 0, 0), this, ID_EDIT_SEARCH);
	m_search.SetDpiInfo(&m_DittoWindow.m_dpi);
	m_search.SetPromptText(theApp.m_Language.GetString(_T("Search"), _T("Search")));
	::SHAutoComplete(m_search.m_hWnd, SHACF_AUTOSUGGEST_FORCE_OFF);

	LoadPastSearchesInto(m_search, CGetSetOptions::GetPastSearchXml());

	// Create the header control
	if (!m_lstHeader.Create(WS_TABSTOP | WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | LVS_NOCOLUMNHEADER | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_OWNERDATA | LVS_OWNERDRAWFIXED, CRect(0, 0, 0, 0), this, ID_LIST_HEADER))
	{
		ASSERT(FALSE);
		return -1;
	}
	m_lstHeader.SetDpiInfo(&m_DittoWindow.m_dpi);
	m_lstHeader.ShowWindow(SW_SHOW);

	// Create modern scrollbar overlay (vertical)
	m_modernScrollBar.Create(this, &m_lstHeader, ScrollBarOrientation::Vertical);
	m_modernScrollBar.SetDPI(&m_DittoWindow.m_dpi);
	m_modernScrollBar.SetColors(
		CGetSetOptions::m_Theme.GetTokenSnapshot().scrollBarTrack,
		CGetSetOptions::m_Theme.GetTokenSnapshot().scrollBarThumb,
		CGetSetOptions::m_Theme.GetTokenSnapshot().scrollBarThumbHover
	);

	// Create modern scrollbar overlay (horizontal)
	m_modernScrollBarHorz.Create(this, &m_lstHeader, ScrollBarOrientation::Horizontal);
	m_modernScrollBarHorz.SetDPI(&m_DittoWindow.m_dpi);
	m_modernScrollBarHorz.SetColors(
		CGetSetOptions::m_Theme.GetTokenSnapshot().scrollBarTrack,
		CGetSetOptions::m_Theme.GetTokenSnapshot().scrollBarThumb,
		CGetSetOptions::m_Theme.GetTokenSnapshot().scrollBarThumbHover
	);

	// WS_CHILD is required: without it the tree is a top-level popup, so the later
	// SetParent(&m_sidebar) only changes the *owner* (not the parent), the tree is
	// never clipped or moved with the sidebar, and MoveWindow() then interprets the
	// sidebar's client rect as screen coordinates -- the group tree ends up parked
	// in the top-left corner of the monitor instead of inside the sidebar.
	((CWnd*)&m_GroupTree)->CreateEx(NULL, _T("SysTreeView32"), NULL,
		WS_CHILD | WS_CLIPSIBLINGS | TVS_HASLINES | TVS_LINESATROOT | TVS_HASBUTTONS,
		CRect(0, 0, 100, 100), this, 0);
	m_GroupTree.ModifyStyle(WS_CAPTION | WS_TABSTOP, 0);

	m_GroupTree.SetNotificationWndEx(m_hWnd);
	m_GroupTree.ShowWindow(SW_HIDE);
	m_GroupTree.m_showRightClickMenu = true;

	m_ShowGroupsFolderBottom.Create(NULL, WS_CHILD | BS_OWNERDRAW | WS_TABSTOP, CRect(0, 0, 0, 0), this, ID_SHOW_GROUPS_BOTTOM);
	//m_ShowGroupsFolderBottom.LoadBitmaps(IDB_CLOSED_FOLDER, IDB_CLOSED_FOLDER_PRESSED, IDB_CLOSED_FOLDER_FOCUSED);
	m_ShowGroupsFolderBottom.LoadStdImageDPI(m_DittoWindow.m_dpi.GetDPI(), open_folder_24, open_folder_30, open_folder_36, open_folder_42, open_folder_48, _T("PNG"), open_folder_54, open_folder_60, open_folder_66, open_folder_72, open_folder_78, open_folder_84);
	m_ShowGroupsFolderBottom.ShowWindow(SW_SHOW);
	m_ShowGroupsFolderBottom.SetToolTipText(theApp.m_Language.GetString(_T("GroupsTooltip"), _T("Groups")));
	m_ShowGroupsFolderBottom.ModifyStyle(WS_TABSTOP, 0);

	m_BackButton.Create(NULL, WS_CHILD | BS_OWNERDRAW | WS_TABSTOP, CRect(0, 0, 0, 0), this, ID_BACK_BUTTON);
	m_BackButton.LoadStdImageDPI(m_DittoWindow.m_dpi.GetDPI(), return_16, return_20, return_24, return_28, return_32, _T("PNG"));
	m_BackButton.ModifyStyle(WS_TABSTOP, 0);
	m_BackButton.ShowWindow(SW_SHOW);

	m_systemMenu.Create(NULL, WS_CHILD | BS_OWNERDRAW | WS_TABSTOP, CRect(0, 0, 0, 0), this, ID_SYSTEM_BUTTON);
	m_systemMenu.LoadStdImageDPI(m_DittoWindow.m_dpi.GetDPI(), system_menu_2_24, system_menu_2_30, system_menu_2_36, system_menu_2_42, system_menu_2_48, _T("PNG"), system_menu_54, system_menu_60, system_menu_66, system_menu_72, system_menu_78, system_menu_84);
	m_systemMenu.ModifyStyle(WS_TABSTOP, 0);
	m_systemMenu.ShowWindow(SW_SHOW);

	m_stGroup.Create(_T(""), WS_CHILD | WS_VISIBLE, CRect(0, 0, 0, 0), this, ID_GROUP_TEXT);

	//Set the z-order
	m_lstHeader.SetWindowPos(this, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE);
	m_search.SetWindowPos(&m_lstHeader, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE);
	m_ShowGroupsFolderBottom.SetWindowPos(&m_search, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE);

	//LVS_EX_FLATSB
	// Read-modify-write: the single argument CListCtrl::SetExtendedStyle sends
	// LVM_SETEXTENDEDLISTVIEWSTYLE with wParam (the mask) = 0, which replaces
	// every bit -- it silently dropped the LVS_EX_DOUBLEBUFFER that
	// CQListCtrl::OnCreate had just set, making it a no-op.
	DWORD dwListStyle = m_lstHeader.GetExtendedStyle();
	m_lstHeader.SetExtendedStyle(dwListStyle | LVS_EX_FULLROWSELECT | LVS_EX_HEADERDRAGDROP);

	// Create the columns
	if (m_lstHeader.InsertColumn(0, _T(""), LVCFMT_LEFT, 2500, 0) != 0)
	{
		ASSERT(FALSE);
		return -1;
	}

	m_Alpha.SetWindowHandle(m_hWnd);

	CString onTopMsg = theApp.m_Language.GetString(_T("TurnOfAlwaysOntop"), _T("Always on Top Enabled"));
	CString shortcutText = m_actions.GetCmdKeyText(ActionEnums::TOGGLESHOWPERSISTANT);
	if (shortcutText != _T("") &&
		shortcutText.Find("\t" + shortcutText) < 0)
	{
		onTopMsg += "\t(";
		onTopMsg += shortcutText;
		onTopMsg += ")";
	}

	m_alwaysOnToWarningStatic.Create(onTopMsg, WS_CHILD | SS_CENTERIMAGE | SS_NOTIFY, CRect(0, 0, 0, 0), this, ON_TOP_WARNING);
	m_alwaysOnToWarningStatic.SetToggleCursor(true);

	m_noSearchResultsStatic.Create(onTopMsg, WS_CHILD, CRect(0, 0, 0, 0), this, ID_NO_SEARCH_RESULTS);

	// type filter chips (above the list) and the docked sidebar
	CString csChipLabels[CHIP_COUNT];
	csChipLabels[CHIP_ALL] = theApp.m_Language.GetString(_T("Chip_All"), _T("All"));
	csChipLabels[CHIP_TEXT] = theApp.m_Language.GetString(_T("Chip_Text"), _T("Text"));
	csChipLabels[CHIP_IMAGE] = theApp.m_Language.GetString(_T("Chip_Image"), _T("Images"));
	csChipLabels[CHIP_FILE] = theApp.m_Language.GetString(_T("Chip_File"), _T("Files"));
	csChipLabels[CHIP_LINK] = theApp.m_Language.GetString(_T("Chip_Link"), _T("Links"));

	m_chipBar.Create(this, ID_CHIP_BAR);
	m_chipBar.SetDpiInfo(&m_DittoWindow.m_dpi);
	m_chipBar.SetLabels(csChipLabels);

	CString csViewLabels[VIEW_COUNT];
	csViewLabels[VIEW_ALL] = theApp.m_Language.GetString(_T("Chip_All"), _T("All"));
	csViewLabels[VIEW_TEXT] = theApp.m_Language.GetString(_T("Chip_Text"), _T("Text"));
	csViewLabels[VIEW_IMAGE] = theApp.m_Language.GetString(_T("Chip_Image"), _T("Images"));
	csViewLabels[VIEW_FILE] = theApp.m_Language.GetString(_T("Chip_File"), _T("Files"));
	csViewLabels[VIEW_LINK] = theApp.m_Language.GetString(_T("Chip_Link"), _T("Links"));
	csViewLabels[VIEW_STARRED] = theApp.m_Language.GetString(_T("Chip_Starred"), _T("Starred"));

	m_sidebar.Create(this, ID_SIDEBAR);
	m_sidebar.SetDpiInfo(&m_DittoWindow.m_dpi);
	m_sidebar.SetLabels(csViewLabels);
	m_sidebar.SetGroupsCaption(theApp.m_Language.GetString(_T("Chip_Groups"), _T("Groups")));

	m_showSidebar = CGetSetOptions::GetShowSidebar() ? true : false;
	UpdateSidebarTreeDock();

	if (m_showSidebar)
	{
		m_GroupTree.m_selectedFolderID = theApp.m_GroupID;
		m_GroupTree.FillTree();
		m_GroupTree.ShowWindow(SW_SHOW);
	}

	m_popupMsg.m_hWndPosRelativeTo = m_hWnd;

	UpdateFont();

	m_thread.Start(this);
	m_extraDataThread.Start(this);

	LoadShortcuts();

	InvalidateNc();

	return 0;
}

int CQPasteWnd::DpiScale(int x)
{
	return m_DittoWindow.m_dpi.Scale(x);
}

void CQPasteWnd::RefreshListAccelerators(BOOL bCreate, const std::vector<CAccel>* records)
{
	if (records)
		m_lstHeader.DestroyAndCreateAccelerator(bCreate, *records);
	else
		m_lstHeader.DestroyAndCreateAccelerator(bCreate, theApp.m_db);
}

bool CQPasteWnd::IsSearchFocused()
{
	return ::GetFocus() == m_search.m_hWnd;
}

void CQPasteWnd::LoadShortcuts()
{
	m_modifierKeyActions.RemoveAll();

	m_modifierKeyActions.m_checkModifierKeys = false;
	m_modifierKeyActions.AddAccel(ActionEnums::MODIFIER_ACTVE_SELECTIONUP, VK_UP);
	m_modifierKeyActions.AddAccel(ActionEnums::MODIFIER_ACTVE_SELECTIONDOWN, VK_DOWN);
	m_modifierKeyActions.AddAccel(ActionEnums::MODIFIER_ACTVE_MOVEFIRST, VK_HOME);
	m_modifierKeyActions.AddAccel(ActionEnums::MODIFIER_ACTVE_MOVELAST, VK_END);

	m_actions.RemoveAll();
	m_toolTipActions.RemoveAll();

	m_actions.AddAccel(ActionEnums::NEXTTABCONTROL, VK_TAB);
	m_actions.AddAccel(ActionEnums::PREVTABCONTROL, ACCEL_MAKEKEY(VK_TAB, HOTKEYF_CONTROL));
	m_actions.AddAccel(ActionEnums::BACKGRROUP, VK_BACK);
	m_actions.AddAccel(ActionEnums::DELETE_SELECTED, VK_DELETE);

	m_actions.AddAccel(ActionEnums::HOMELIST, VK_HOME);
	m_actions.AddAccel(ActionEnums::SHOWMENU, VK_APPS);
	m_actions.AddAccel(ActionEnums::SYSTEM_MENU, ACCEL_MAKEKEY(VK_APPS, HOTKEYF_CONTROL));

	m_search.SetLastSearchAccel(CAccel(0, ActionEnums::APPLY_LAST_SEARCH, 0));

	for (DWORD i = ActionEnums::FIRST_ACTION + 1; i < ActionEnums::LAST_ACTION; i++)
	{
		ActionEnums::ActionEnumValues action = (ActionEnums::ActionEnumValues)i;

		if (ActionEnums::UserConfigurable(action))
		{
			for (int i = 0; i < 10; i++)
			{
				int a = CGetSetOptions::GetActionShortCutA(action, i);
				if (a > 0)
				{
					int b = CGetSetOptions::GetActionShortCutB(action, i);
					m_actions.AddAccel(action, a, b);

					//always add a shift variation to show description F3 so it will search backwards in the text search
					if (action == ActionEnums::SHOWDESCRIPTION)
					{
						int shift = HOTKEYF_SHIFT;
						if ((HIBYTE(a) & HOTKEYF_SHIFT))
						{
							shift = 0;
						}

						m_actions.AddAccel(action, ACCEL_MAKEKEY(LOBYTE(a), shift), b);
					}
					else if (action == ActionEnums::APPLY_LAST_SEARCH)
					{
						m_search.SetLastSearchAccel(CAccel(a, action, b));
					}

					if (ActionEnums::ToolTipAction(action))
					{
						m_toolTipActions.AddAccel(action, a, b);

						if (action == ActionEnums::SHOWDESCRIPTION)
						{
							int shift = HOTKEYF_SHIFT;
							if ((HIBYTE(a) & HOTKEYF_SHIFT))
							{
								shift = 0;
							}

							m_toolTipActions.AddAccel(action, ACCEL_MAKEKEY(LOBYTE(a), shift), b);
						}
					}
				}
			}
		}
	}

	m_actions.AddAccel(ActionEnums::TOGGLEFILELOGGING, ACCEL_MAKEKEY('D', HOTKEYF_CONTROL), ACCEL_MAKEKEY('F', HOTKEYF_CONTROL));
	m_actions.AddAccel(ActionEnums::TOGGLEOUTPUTDEBUGSTRING, ACCEL_MAKEKEY('D', HOTKEYF_CONTROL), ACCEL_MAKEKEY('O', HOTKEYF_CONTROL));

	m_lstHeader.SetTooltipActions(&m_toolTipActions);
}

void CQPasteWnd::OnSize(UINT nType, int cx, int cy)
{
	CWndEx::OnSize(nType, cx, cy);

	if (!IsWindow(m_lstHeader.m_hWnd))
	{
		return;
	}

	m_popupMsg.Hide();

	MoveControls();
}

void CQPasteWnd::MoveControls()
{
	CRect crRect;
	GetClientRect(crRect);
	int cx = crRect.Width();
	int cy = crRect.Height();

	//Hide the two pixels of space at the top, not sure where this is coming from
	int topOfListBox = 0;

	int dpi = m_DittoWindow.m_dpi.GetDPI();
	bool inGroupMode = (theApp.m_GroupID >= 0 && m_bShowStarredClips == false);

	if (inGroupMode)
	{
		m_stGroup.ShowWindow(SW_SHOW);
		m_BackButton.ShowWindow(SW_SHOW);

		// The docked sidebar is created after these two and is opaque, so with the
		// sidebar open they were positioned underneath it: the back button and
		// the group title became invisible and unclickable. Offset them by the
		// same content origin the list uses.
		ListLayoutMath::GroupHeaderRects groupHeader = ListLayoutMath::ComputeGroupHeader(cx, m_showSidebar, dpi);

		m_BackButton.MoveWindow(groupHeader.backBtn.left, groupHeader.backBtn.top,
			groupHeader.backBtn.right - groupHeader.backBtn.left, groupHeader.backBtn.bottom - groupHeader.backBtn.top);
		m_stGroup.MoveWindow(groupHeader.title.left, groupHeader.title.top,
			groupHeader.title.right - groupHeader.title.left, groupHeader.title.bottom - groupHeader.title.top);

		topOfListBox = ListLayoutMath::ScaleValue(ListLayoutMath::kGroupBarHeight, dpi);
	}
	else
	{
		m_BackButton.ShowWindow(SW_HIDE);
		m_stGroup.ShowWindow(SW_HIDE);
	}

	/*if(CGetSetOptions::m_bShowPersistent)
	{
		searchRowStart = 41;
	}*/

	int nWidth = cx;
	ListLayoutMath::ContentLayout content = ListLayoutMath::ComputeContentLayout(cx, m_showSidebar, inGroupMode, dpi);
	int listBoxBottomOffset = content.bottomOffset;

	// sidebar docks on the left; without it the chip filter row sits above the list
	int contentX = content.contentX;
	int contentWidth = content.contentWidth;
	int chipsHeight = content.chipsHeight;

	if (m_showSidebar)
	{
		m_sidebar.ShowWindow(SW_SHOW);
		m_chipBar.ShowWindow(SW_HIDE);
		m_sidebar.MoveWindow(0, 0, contentX, cy - listBoxBottomOffset);

		CRect rcGroups;
		m_sidebar.GetGroupsArea(rcGroups);
		m_GroupTree.MoveWindow(rcGroups);
	}
	else
	{
		m_sidebar.ShowWindow(SW_HIDE);
		m_chipBar.ShowWindow(SW_SHOW);
		m_chipBar.MoveWindow(0, topOfListBox, cx, chipsHeight);
	}

	int listTop = content.listTop;

	int extraSize = 0;

	// Hide native scrollbar if using modern scrollbar OR if scrollbar is set to not always show
	bool hideNativeScrollbar = CGetSetOptions::m_useModernScrollBar ||
		(m_showScrollBars == false && CGetSetOptions::m_showScrollBar == false);

	if (hideNativeScrollbar)
	{
		extraSize = m_DittoWindow.m_dpi.Scale(::GetSystemMetrics(SM_CXVSCROLL));

		CRgn rgnRect;
		CRect r;
		m_lstHeader.GetWindowRect(&r);

		rgnRect.CreateRectRgn(0, 0, contentWidth, (cy - listBoxBottomOffset - listTop));

		m_lstHeader.SetWindowRgn(rgnRect, TRUE);
	}
	else
	{
		// Clear region to show native scrollbar
		m_lstHeader.SetWindowRgn(NULL, TRUE);
	}

	if (m_noSearchResults &&
		(m_strSearch != _T("") || m_bShowStarredClips || m_typeFilter != CHIP_ALL))
	{
		m_lstHeader.ShowWindow(SW_HIDE);
		m_noSearchResultsStatic.ShowWindow(SW_SHOW);
		m_modernScrollBar.ShowWindow(SW_HIDE);
		m_modernScrollBarHorz.ShowWindow(SW_HIDE);

		ListLayoutMath::IntRect noResults = ListLayoutMath::ComputeNoResultsRect(contentX, contentWidth, listTop, cy, listBoxBottomOffset, dpi);
		m_noSearchResultsStatic.MoveWindow(noResults.left, noResults.top,
			noResults.right - noResults.left, noResults.bottom - noResults.top);
	}
	else
	{
		m_lstHeader.ShowWindow(SW_SHOW);
		m_noSearchResultsStatic.ShowWindow(SW_HIDE);

		ListLayoutMath::IntRect listRect = ListLayoutMath::ComputeListRect(contentX, listTop, contentWidth, cy, listBoxBottomOffset, extraSize);
		m_lstHeader.MoveWindow(listRect.left, listRect.top,
			listRect.right - listRect.left, listRect.bottom - listRect.top);
		
		// Update modern scrollbar position and visibility (only if enabled)
		if (CGetSetOptions::m_useModernScrollBar)
		{
			if (CGetSetOptions::m_showScrollBar)
			{
				m_modernScrollBar.UpdateScrollBar();
				m_modernScrollBar.Show(false);
				m_modernScrollBarHorz.UpdateScrollBar();
				m_modernScrollBarHorz.Show(false);
			}
			else
			{
				m_modernScrollBar.UpdateScrollBar();
				m_modernScrollBar.Hide(false);
				m_modernScrollBarHorz.UpdateScrollBar();
				m_modernScrollBarHorz.Hide(false);
			}
		}
		else
		{
			m_modernScrollBar.Hide(false);
			m_modernScrollBarHorz.Hide(false);
		}
	}
	ListLayoutMath::SearchRowRects searchRow = ListLayoutMath::ComputeSearchRow(cx, cy, dpi);
	m_search.MoveWindow(searchRow.search.left, searchRow.search.top,
		searchRow.search.right - searchRow.search.left, searchRow.search.bottom - searchRow.search.top);

	m_systemMenu.MoveWindow(searchRow.sysMenu.left, searchRow.sysMenu.top,
		searchRow.sysMenu.right - searchRow.sysMenu.left, searchRow.sysMenu.bottom - searchRow.sysMenu.top);

	m_ShowGroupsFolderBottom.MoveWindow(searchRow.groupsBtn.left, searchRow.groupsBtn.top,
		searchRow.groupsBtn.right - searchRow.groupsBtn.left, searchRow.groupsBtn.bottom - searchRow.groupsBtn.top);

	/*if (CGetSetOptions::m_bShowPersistent &&
		CGetSetOptions::m_bShowAlwaysOnTopWarning)
	{
		m_alwaysOnToWarningStatic.ShowWindow(SW_SHOW);
		m_alwaysOnToWarningStatic.MoveWindow(m_DittoWindow.m_dpi.Scale(2), cy - m_DittoWindow.m_dpi.Scale(18), cx - m_DittoWindow.m_dpi.Scale(4), m_DittoWindow.m_dpi.Scale(17));
	}
	else*/
	{
		m_alwaysOnToWarningStatic.ShowWindow(SW_HIDE);
	}
}

void CQPasteWnd::OnSetFocus(CWnd* pOldWnd)
{
	CWndEx::OnSetFocus(pOldWnd);

	if (::IsWindow(m_lstHeader.m_hWnd))
	{
		m_lstHeader.SetFocus();
	}
}

void CQPasteWnd::OnKillFocus(CWnd* pOldWnd)
{
	CWndEx::OnKillFocus(pOldWnd);
}

void CQPasteWnd::OnActivate(UINT nState, CWnd* pWndOther, BOOL bMinimized)
{
	CWndEx::OnActivate(nState, pWndOther, bMinimized);

	if (m_bHideWnd == false || (m_lstHeader.GetToolTipHWnd() != NULL && m_lstHeader.GetToolTipHWnd() == pWndOther->GetSafeHwnd()))
	{
		return;
	}

	Log(StrF(_T("CQPasteWnd::OnActivate, nState: %d, Other: %d, Minimized: %d"), nState, pWndOther, bMinimized));

	if (nState == WA_INACTIVE)
	{
		SaveWindowSize();

		m_bModifersMoveActive = false;

		if (!CGetSetOptions::m_bShowPersistent && !CGetSetOptions::m_bDoNotHideOnDeactivate)
		{
			HideQPasteWindow(false);
		}
		else if (CGetSetOptions::GetAutoHide())
		{
			MinMaxWindow(FORCE_MIN);
		}

		//re register the global hot keys for the last ten
		if (theApp.m_bAppExiting == false)
		{
			g_HotKeys.RegisterAll();
		}

		m_lstHeader.HidePopup(true);
	}
	else if (nState == WA_ACTIVE || nState == WA_CLICKACTIVE)
	{
		if (bMinimized == FALSE)
		{
			if (theApp.m_bShowingQuickPaste == false)
			{
				BOOL fillList = FALSE;
				bool empty = false;
				{
					ATL::CCritSecLock csLock(m_CritSection.m_sect);
					empty = m_listItems.empty();
				}
				if (empty)
				{
					fillList = TRUE;
				}
				else if (theApp.m_databaseOnNetworkShare)
				{
					__int64 lastWrite = GetLastWriteTime(CGetSetOptions::GetDBPath());
					if (lastWrite > m_lastDbWrite)
					{
						m_lastDbWrite = lastWrite;
						fillList = TRUE;
					}
				}

				ShowQPasteWindow(fillList);
			}

			//Unregister the global hot keys for the last ten copies
			g_HotKeys.UnregisterAll(false, true);
		}
	}
}

BOOL CQPasteWnd::HideQPasteWindow(bool releaseFocus, BOOL clearSearchData)
{
	if (clearSearchData == -1)
	{
		if ((CGetSetOptions::m_maintainSearchView || CGetSetOptions::m_refreshViewAfterPasting == false) &&
			m_strSearch != _T(""))
		{
			Log(_T("Currently searching for something and setting to maintain search view is enabled, not refreshing"));
			clearSearchData = FALSE;
		}
		else
		{
			clearSearchData = TRUE;
		}
	}

	Log(_T("Start of HideQPasteWindow"));
	DWORD startTick = GetTickCount();

	if (!theApp.m_bShowingQuickPaste)
	{
		Log(_T("End of HideQPasteWindow, !theApp.m_bShowingQuickPaste"));
	}

	InvalidateListQuery(true);

	theApp.m_bShowingQuickPaste = false;

	//needs to be before we hide our window - inorder to set focus to another window we need to be the foreground window
	//http://msdn.microsoft.com/en-us/library/windows/desktop/ms632668%28v=vs.85%29.aspx
	if (releaseFocus)
	{
		theApp.m_activeWnd.ReleaseFocus();
	}

	KillTimer(TIMER_FILL_CACHE);

	m_lstHeader.HidePopup(true);

	m_popupMsg.Hide();

	//Save the size
	SaveWindowSize();

	if (CGetSetOptions::GetShowInTaskBar() && !CGetSetOptions::GetHideTaskbarIconOnClose())
	{
		ShowWindow(SW_MINIMIZE);
	}
	else
	{
		ShowWindow(SW_HIDE);
	}

	if (clearSearchData == TRUE)
	{
		//Reset the selection in the search combo
		m_bHandleSearchTextChange = false;
		m_search.SetWindowText(_T(""));
		m_bHandleSearchTextChange = true;
		m_bShowStarredClips = false;
		ApplyTypeFilter();

		if (m_strSQLSearch.IsEmpty() == FALSE || m_pendingRefresh)
		{
			{
				ATL::CCritSecLock csLock(m_CritSection.m_sect);

				m_listItems.clear();
				m_query.countReady = false;
			}
			m_applyingSelectionRestore = true;
			m_lstHeader.SetItemCountEx(0);
			m_applyingSelectionRestore = false;
		}
	}

	if (theApp.m_GroupID > 0 &&
		CGetSetOptions::GetRevertToTopLevelGroup())
	{
		theApp.EnterGroupID(-1);
	}
	else
	{
		theApp.TryEnterOldGroupState();
	}

	m_pendingRefresh = false;

	DWORD endTick = GetTickCount();
	if ((endTick - startTick) > 150)
		Log(StrF(_T("Paste Timing HideQPasteWindow: %d"), endTick - startTick));

	Log(_T("End of HideQPasteWindow"));

	return TRUE;
}

void CQPasteWnd::SaveWindowSize()
{
	if (this->IsIconic() == FALSE)
	{
		CRect rect;
		GetWindowRectEx(&rect);
		CSize s = rect.Size();
		CGetSetOptions::SetQuickPasteSize(CSize(m_DittoWindow.m_dpi.UnScale(s.cx), m_DittoWindow.m_dpi.UnScale(s.cy)));
		CGetSetOptions::SetQuickPastePoint(rect.TopLeft());
	}
}

BOOL CQPasteWnd::ShowQPasteWindow(BOOL bFillList)
{
	theApp.m_bShowingQuickPaste = true;
	{
		ATL::CCritSecLock csLock(m_CritSection.m_sect);
		if (!m_query.countReady || m_listItems.empty() || m_requests.HasPendingRestore())
			bFillList = TRUE;
		m_query.active = true;
	}

	Log(StrF(_T("Start - ShowQPasteWindow - Fill List: %d"), bFillList));

	theApp.m_pMainFrame->ReloadActiveTheme();

	SetCaptionColorActive(CGetSetOptions::m_bShowPersistent, theApp.GetConnectCV());
	SetCaptionOn(CGetSetOptions::GetCaptionPos(), true, CGetSetOptions::m_Theme.GetCaptionSize(), CGetSetOptions::m_Theme.GetCaptionFontSize());

	UpdateStatus();

	m_bHideWnd = true;

	SetCurrentTransparency();

	m_lstHeader.SetNumberOfLinesPerRow(CGetSetOptions::GetLinesPerRow(), false);
	m_lstHeader.SetShowTextForFirstTenHotKeys(CGetSetOptions::GetShowTextForFirstTenHotKeys());
	m_lstHeader.SetShowIfClipWasPasted(CGetSetOptions::GetShowIfClipWasPasted());

	if (bFillList)
	{
		CString search;
		m_search.GetWindowText(search);
		FillList(search);
	}
	else
	{
		MoveControls();
	}

	// always on top... for persistent showing (CGetSetOptions::m_bShowPersistent)
	// SHOWWINDOW was also integrated into this function rather than calling it separately
	if (CGetSetOptions::GetShowPersistent())
	{
		::SetWindowPos(m_hWnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE | SWP_SHOWWINDOW);
	}

	//SetKeyModiferState(true);

	Log(StrF(_T("END - ShowQPasteWindow - Fill List: %d"), bFillList));

	return TRUE;
}

bool CQPasteWnd::Add(const CString& csHeader, const CString& csText, int nID)
{
	int nNewIndex;

	if ((nNewIndex = m_lstHeader.InsertItem(m_lstHeader.GetItemCount(), csHeader)) == -1)
	{
		return false;
	}

	m_lstHeader.SetItemData(nNewIndex, nID);

	return true;
}

BOOL CQPasteWnd::OpenID(int id, CSpecialPasteOptions pasteOptions)
{
	Log(StrF(_T("Start OpenId, Id: %d, Only CF_TEXT: %s"), id, pasteOptions.ToString()));

	if (pasteOptions.m_pPasteFormats == NULL)
	{
		if (theApp.EnterGroupID(id, FALSE, FALSE))
		{
			Log(_T("Entered group"));
			return TRUE;
		}
	}

	// else, it is a clip, so paste it
	CProcessPaste paste;

	paste.m_bSendPaste = CGetSetOptions::m_bSendPasteMessageAfterSelection == TRUE ? true : false;
	paste.m_pasteOptions = pasteOptions;
	paste.m_pastedFromGroup = OrderGroupId() >= 0;

	paste.GetClipIDs().Add(id);

	if (paste.DoPaste())
	{
		theApp.OnPasteCompleted();

		if (CGetSetOptions::m_bSendPasteMessageAfterSelection == FALSE)
		{
			theApp.m_activeWnd.ActivateTarget();
		}

		if (CGetSetOptions::m_bShowPersistent && CGetSetOptions::GetAutoHide())
		{
			MinMaxWindow(FORCE_MIN);
		}
	}
	else
	{
		CString errorMessage;
		errorMessage.Format(_T("Paste Error - %s"), paste.m_lastErrorMessage);
		m_popupMsg.Show(errorMessage, CPoint(0, 0), true);
		SetTimer(TIMER_ERROR_MSG, CGetSetOptions::GetErrorMsgPopupTimeout(), NULL);
	}

	Log(StrF(_T("End OpenId, Id: %d, Only CF_TEXT: %s"), id, pasteOptions.ToString()));

	return TRUE;
}

BOOL CQPasteWnd::OpenSelection(CSpecialPasteOptions pasteOptions)
{
	Log(_T("Start Open Selection"));
	ARRAY IDs;
	if (!m_lstHeader.GetSelectionItemData(IDs, true))
		return FALSE;

	INT_PTR count = IDs.GetSize();

	if (count <= 0)
	{
		return FALSE;
	}

	if (count == 1)
	{
		return OpenID(IDs[0], pasteOptions);
	}

	CProcessPaste paste;

	paste.m_bSendPaste = CGetSetOptions::m_bSendPasteMessageAfterSelection == TRUE ? true : false;
	paste.m_pasteOptions = pasteOptions;
	paste.m_pastedFromGroup = OrderGroupId() >= 0;


	paste.GetClipIDs().Copy(IDs);
	if (paste.DoPaste())
	{
		theApp.OnPasteCompleted();

		if (CGetSetOptions::m_bSendPasteMessageAfterSelection == FALSE)
		{
			theApp.m_activeWnd.ActivateTarget();
		}

		if (CGetSetOptions::m_bShowPersistent && CGetSetOptions::GetAutoHide())
		{
			MinMaxWindow(FORCE_MIN);
		}
	}
	else
	{
		CString errorMessage;
		errorMessage.Format(_T("Paste Error - %s"), paste.m_lastErrorMessage);
		m_popupMsg.Show(errorMessage, CPoint(0, 0), true);
		SetTimer(TIMER_ERROR_MSG, CGetSetOptions::GetErrorMsgPopupTimeout(), NULL);
	}

	Log(_T("End Open Selection"));
	return TRUE;
}

BOOL CQPasteWnd::OpenIndex(int item, bool plainTextOnly)
{
	if (item < 0 || item >= m_lstHeader.GetItemCount())
	{
		return FALSE;
	}

	CSpecialPasteOptions pasteOptions;
	pasteOptions.m_pasteAsPlainText = plainTextOnly;
	const int id = static_cast<int>(m_lstHeader.GetItemData(item));
	return id > 0 ? OpenID(id, pasteOptions) : FALSE;
}

BOOL CQPasteWnd::NewGroup(bool bGroupSelection, int parentId)
{
	CGroupName Name;
	CString csName("");

	if (CGetSetOptions::m_bPrompForNewGroupName)
	{
		m_bHideWnd = false;

		CDimWnd dimmer(this);

		INT_PTR nRet = Name.DoModal();

		m_bHideWnd = true;

		if (nRet == IDOK)
		{
			csName = Name.m_csName;
		}
		else
		{
			return false;
		}
	}

	int id = NewGroupID(parentId, csName);

	if (id <= 0)
	{
		return FALSE;
	}

	if (!bGroupSelection)
	{
		theApp.m_FocusID = id; // focus on the new group
		FillList(_T(""), nullptr, id);
		return TRUE;
	}

	CClipIDs IDs;
	if (!m_lstHeader.GetSelectionItemData(IDs, true))
		return TRUE;
	IDs.MoveTo(id);
	theApp.EnterGroupID(id);
	return TRUE;
}

LRESULT CQPasteWnd::OnListSelect_DB_ID(WPARAM wParam, LPARAM lParam)
{
	CSpecialPasteOptions pasteOptions;
	OpenID((int)wParam, pasteOptions);
	return TRUE;
}

LRESULT CQPasteWnd::OnListMoveSelectionToGroup(WPARAM wParam, LPARAM lParam)
{
	int groupId = (int)wParam;
	if (groupId >= -1)
	{
		CClipIDs IDs;
		if (!m_lstHeader.GetSelectionItemData(IDs, true))
			return TRUE;

		IDs.MoveTo(groupId);
		FillList(m_strSearch, &IDs);
	}
	return TRUE;
}

LRESULT CQPasteWnd::OnCopyClip(WPARAM wParam, LPARAM lParam)
{
	DoCopySelection();
	return TRUE;
}

LRESULT CQPasteWnd::OnSearchEnterKeyPressed(WPARAM wParam, LPARAM lParam)
{
	CString csText;
	m_search.GetWindowText(csText);

	MSG msg;
	msg.lParam = 0;
	msg.wParam = VK_RETURN;
	msg.message = WM_KEYDOWN;
	if (CheckActions(&msg) == false)
	{
	}
	return TRUE;
}

LRESULT CQPasteWnd::OnListEnd(WPARAM wParam, LPARAM lParam)
{
	return 0;
}

LRESULT CQPasteWnd::OnReloadClipInUI(WPARAM wParam, LPARAM lParam)
{
	int clipId = (int)wParam;
	int updateFlags = (int)lParam;
	if (updateFlags & UPDATE_ORDER_QUERY_CHANGED)
	{
		if (theApp.m_bShowingQuickPaste)
		{
			ARRAY selectedIds;
			if (m_lstHeader.GetSelectedCount() > 0)
			{
				if (!m_lstHeader.GetSelectionItemData(selectedIds, true))
					return TRUE;
				FillList(m_strSearch, &selectedIds);
			}
			else
				FillList(m_strSearch);
		}
		return TRUE;
	}

	if (CGetSetOptions::m_maintainSearchView &&
		m_strSearch != _T("") &&
		updateFlags & UPDATE_AFTER_PASTE_SELECT_CLIP)
	{
		Log(_T("Currently searching for something and setting to maintain search view is enabled, not refreshing clip order"));
		return FALSE;
	}

	if (updateFlags & UPDATE_AFTER_PASTE_SELECT_CLIP)
	{
		ARRAY ids;
		const int selectedCount = m_lstHeader.GetSelectedCount();
		const bool resolved = m_lstHeader.GetSelectionItemData(ids, true);
		if (selectedCount == 0)
		{
			ATL::CCritSecLock csLock(m_CritSection.m_sect);
			if (!m_requests.HasPendingRestore())
				ids.Add(clipId);
		}
		else if (!resolved)
		{
			m_lstHeader.RefreshVisibleRows();
			return FALSE;
		}
		if (theApp.m_bShowingQuickPaste)
			FillList(m_strSearch, ids.GetCount() > 0 ? &ids : nullptr);
		else
		{
			InvalidateListQuery(true);
			ATL::CCritSecLock csLock(m_CritSection.m_sect);
			m_query.countReady = false;
		}
		return TRUE;
	}

	BOOL foundClip = FALSE;
	try
	{
		CppSQLite3Query row = theApp.m_db.execQueryEx(
			_T("SELECT lastPasteDate, mText FROM Main WHERE lID = %d"), clipId);
		if (!row.eof())
		{
			ATL::CCritSecLock csLock(m_CritSection.m_sect);
			for (auto& item : m_listItems)
			{
				if (item.m_lID != clipId)
					continue;
				item.m_datePasted = row.getInt64Field(_T("lastPasteDate"));
				if (updateFlags & UPDATE_CLIP_DESCRIPTION)
					item.m_Desc = row.getStringField(_T("mText"));
				foundClip = TRUE;
				break;
			}
		}
	}
	CATCH_SQLITE_EXCEPTION
	if (updateFlags & UPDATE_CLIP_DESCRIPTION)
		RemoveFromImageRtfCache(-1, clipId);
	if (foundClip)
		m_lstHeader.RefreshVisibleRows();
	return foundClip;
}

LRESULT CQPasteWnd::OnRefreshView(WPARAM wParam, LPARAM lParam)
{
	MSG msg;
	// remove all additional refresh view messages from the queue
	while (::PeekMessage(&msg, m_hWnd, WM_REFRESH_VIEW, WM_REFRESH_VIEW, PM_REMOVE)) {}

	if (theApp.m_bShowingQuickPaste)
	{
		CopyReasonEnum::CopyReason copyReason = (CopyReasonEnum::CopyReason)wParam;
		if (copyReason == CopyReasonEnum::COPY_FROM_TOOLTIP)
		{
			m_pendingRefresh = true;
			return FALSE;
		}
	}

	Log(_T("OnRefreshView - Start"));
	CString action;

	theApp.m_FocusID = -1;

	m_bHandleSearchTextChange = false;

	m_search.SetWindowText(_T(""));
	m_bHandleSearchTextChange = true;

	if (theApp.m_bShowingQuickPaste)
	{
		FillList(_T(""));
		UpdateStatus();
		action = _T("Filled List");
	}
	else
	{
		InvalidateListQuery(true);
		{
			ATL::CCritSecLock csLock(m_CritSection.m_sect);
			m_listItems.clear();
			m_query.countReady = false;
		}

		m_applyingSelectionRestore = true;
		m_lstHeader.SetItemCountEx(0);
		m_applyingSelectionRestore = false;
		UpdateStatus();

		action = _T("Cleared Items");
	}

	Log(StrF(_T("OnRefreshView - End - Action: %s"), action));

	return TRUE;
}

void CQPasteWnd::RefreshNc()
{
	if (!theApp.m_bShowingQuickPaste)
	{
		return;
	}

	InvalidateNc();
}

void CQPasteWnd::UpdateStatus(bool bRepaintImmediately)
{
	CString title = m_Title;

	if (CGetSetOptions::m_bShowPersistent)
	{
		title = (StrF(_T("%s %s"), _T(QPASTE_TITLE), theApp.m_Language.GetString("top_window", "[Always on top]")));
	}

	if (theApp.IsClipboardViewerConnected() == FALSE)
	{
		title += _T(" ");
		title += theApp.m_Language.GetString("disconnected", "[Disconnected]");
	}

	if (m_bShowStarredClips)
	{
		title += _T(" ");
		title += theApp.m_Language.GetString("starred_clips", "[Starred clips]");
	}

	CString cs;
	cs.Format(_T(" - %d/%d"), m_lstHeader.GetSelectedCount(), m_lstHeader.GetItemCount());
	title += cs;

	if (theApp.m_Status != "")
	{
		title += " [ ";
		title += theApp.m_Status;
		title += " ] - ";
	}
	else
	{
		title += " - ";
	}

	if (::IsWindow(theApp.m_activeWnd.ActiveWnd()))
	{
		title += theApp.m_activeWnd.ActiveWndName();
	}
	else
	{
		title += theApp.m_Language.GetString("No_Target", "No target");
	}

	SetToolTipText(title);

	CString windowTitle = _T(QPASTE_TITLE);

	if (CGetSetOptions::m_bShowPersistent)
	{
		windowTitle += StrF(_T(" %s"), theApp.m_Language.GetString("top_window", "[Always on top]"));
	}

	if (theApp.IsClipboardViewerConnected() == FALSE)
	{
		windowTitle += StrF(_T(" %s"), theApp.m_Language.GetString("disconnected", "[Disconnected]"));
	}

	if (m_bShowStarredClips)
	{
		windowTitle += StrF(_T(" %s"), theApp.m_Language.GetString("starred_clips", "[Starred clips]"));
	}

	SetCustomWindowTitle(windowTitle);
}

void CQPasteWnd::InvalidateListQuery(bool preservePendingRestore)
{
	ATL::CCritSecLock csLock(m_CritSection.m_sect);
	m_requests.Invalidate(preservePendingRestore);
	m_ExtraDataLoadItems.clear();
	m_query.active = false;
}

BOOL CQPasteWnd::FillList(CString csSQLSearch, const ARRAY* restoreIds, int focusId, bool focusList)
{
	const CString searchText = csSQLSearch;
	KillTimer(TIMER_DO_SEARCH);

	m_lstHeader.HidePopup(true);

	Log(StrF(_T("Start Fill List - %s"), csSQLSearch));

	m_lstHeader.SetSearchText(csSQLSearch);

	ListRequest::RestoreSnapshot pendingRestore;
	CString previousSql;
	bool userSelectionChanged = false;
	{
		ATL::CCritSecLock csLock(m_CritSection.m_sect);
		pendingRestore = m_requests.PendingRestore();
		previousSql = m_query.sql;
		userSelectionChanged = m_userSelectionChangedDuringRequest;
		m_userSelectionChangedDuringRequest = false;
		InvalidateListQuery();
	}
	const bool explicitRestore = restoreIds != nullptr || focusId > 0;
	std::vector<int> selectedIds;
	ARRAY currentSelection;
	bool liveSelectionPresent = false;
	if (restoreIds == nullptr)
	{
		// Capture only a live control selection here. The stale global focus is
		// considered after the new SQL is known, so a pending restore wins.
		liveSelectionPresent = m_lstHeader.GetSelectedCount() > 0;
		m_lstHeader.GetSelectionItemData(currentSelection);
		restoreIds = &currentSelection;
	}
	for (INT_PTR index = 0; index < restoreIds->GetCount(); ++index)
	{
		if ((*restoreIds)[index] > 0)
			selectedIds.push_back((*restoreIds)[index]);
	}
	if (focusId <= 0 && currentSelection.GetCount() > 0)
	{
		const int caret = m_lstHeader.GetCaret();
		if (caret >= 0)
		{
			const int caretId = static_cast<int>(m_lstHeader.GetItemData(caret));
			if (caretId > 0)
				focusId = caretId;
		}
	}

	CString strFilter;
	CString strParentFilter;
	CString strStarredFilter = CString(ListQuery::StarredFilterSql().c_str());
	CString csSort;

	// Starred clips use the main order, including clips stored in groups.
	if (m_bShowStarredClips)
	{
		csSort = CString(ListQuery::MainSortSql().c_str());

		strFilter = strStarredFilter;
	}
	else if (theApp.m_GroupID < 0)
	{
		//do not change this this directly relates to the views in the Main table
		csSort = CString(ListQuery::MainSortSql().c_str());

		strFilter = CString(ListQuery::TopLevelFilterSql(
			CGetSetOptions::m_bShowAllClipsInMainList != FALSE,
			CGetSetOptions::GetShowGroupsInMainList() != FALSE).c_str());
	}
	else
		// it's some other group
	{
		//do not change this this directly relates to the views in the Main table
		csSort = CString(ListQuery::GroupSortSql().c_str());

		//Main.stickyClipGroupOrder DESC, Main.clipGroupOrder DESC";//

		if (theApp.m_GroupID >= 0)
		{
			strFilter = CString(ListQuery::GroupFilterSql(theApp.m_GroupID).c_str());
			strParentFilter = strFilter;
		}

		m_stGroup.SetWindowText(theApp.m_GroupText);

	CRect crRect;
	GetClientRect(crRect);

	CString csSQL;
	CString dataJoin;
	CString IsDistinct = _T("");

	CString sqlSearch = "";

	if (csSQLSearch == "")
	{
		m_strSQLSearch = CString(ListQuery::EmptySearchStoredSql(
			m_bShowStarredClips, std::wstring((LPCTSTR)strFilter)).c_str());
		m_strSearch = "";
	}
	else
	{
		CFormatSQL descriptionFormat;
		CString descriptionSql;
		CFormatSQL quickPasteFormat;
		CString quickPasteSql;
		CFormatSQL fullTextFormat;
		CString fullTextSql;

		//If other are off then always search the description
		if (ListQuery::ShouldSearchDescription(
			CGetSetOptions::GetSearchDescription() != FALSE,
			CGetSetOptions::GetSearchFullText() != FALSE,
			CGetSetOptions::GetSearchQuickPaste() != FALSE))
		{
			descriptionFormat.SetVariable("Main.mText");

			descriptionFormat.Parse(csSQLSearch);
			descriptionSql = descriptionFormat.GetSQLString();
		}

		if (ListQuery::ShouldSearchQuickPaste(
			std::wstring((LPCTSTR)csSQLSearch),
			CGetSetOptions::GetSearchQuickPaste() != FALSE))
		{
			quickPasteFormat.SetVariable("Main.QuickPasteText");

			if (ListQuery::HasQuickPastePrefix(std::wstring((LPCTSTR)csSQLSearch)))
			{
				csSQLSearch = CString(ListQuery::StripSearchPrefix3(
					std::wstring((LPCTSTR)csSQLSearch)).c_str());
			}

			quickPasteFormat.Parse(csSQLSearch);
			quickPasteSql = quickPasteFormat.GetSQLString();
		}

		bool fullTextActive = ListQuery::ShouldSearchFullText(
			std::wstring((LPCTSTR)csSQLSearch),
			CGetSetOptions::GetSearchFullText() != FALSE);
		if (fullTextActive)
		{
			// EXISTS rewrite (src/ListQueryBuilder.h): no INNER JOIN fan-out,
			// so dataJoin stays empty and DISTINCT is never needed.
			if (ListQuery::HasFullTextPrefix(std::wstring((LPCTSTR)csSQLSearch)))
			{
				csSQLSearch = CString(ListQuery::StripSearchPrefix3(
					std::wstring((LPCTSTR)csSQLSearch)).c_str());
			}

			fullTextFormat.SetVariable("Data.ooData");
			fullTextFormat.Parse(csSQLSearch);
			fullTextSql = fullTextFormat.GetSQLString();

			fullTextSql = CString(ListQuery::ApplyFullTextFormatPrefix(
				std::wstring((LPCTSTR)fullTextSql)).c_str());
			fullTextSql = CString(ListQuery::FullTextExistsPredicate(
				std::wstring((LPCTSTR)fullTextSql)).c_str());

			// No JOIN fan-out on the EXISTS path: COUNT(Main.lID) and the
			// paged SELECT need no DISTINCT (TEMP B-TREE eliminated).
			IsDistinct = CString(ListQuery::DistinctForSearch(
				true,
				std::wstring((LPCTSTR)descriptionSql),
				std::wstring((LPCTSTR)quickPasteSql),
				false).c_str());
		}

		strFilter = CString(ListQuery::ConvergeSearchFilter(
			std::wstring((LPCTSTR)descriptionSql),
			std::wstring((LPCTSTR)quickPasteSql),
			std::wstring((LPCTSTR)fullTextSql),
			std::wstring((LPCTSTR)strParentFilter),
			m_bShowStarredClips,
			fullTextActive).c_str());

		m_strSQLSearch = strFilter;
		m_strSearch = searchText;
	}

	CString sql;
	CString countSql;

	// type filter (chips/sidebar) applies in every view, on top of the
	// group / starred / search filters built above
	if (m_typeFilter != CHIP_ALL)
	{
		strFilter = CString(ListQuery::ApplyTypeFilter(
			std::wstring((LPCTSTR)strFilter), m_typeFilter).c_str());
	}

	countSql = CString(ListQuery::BuildCountSql(
		std::wstring((LPCTSTR)IsDistinct),
		std::wstring((LPCTSTR)dataJoin),
		std::wstring((LPCTSTR)strFilter)).c_str());

	sql = CString(ListQuery::BuildPageSql(
		std::wstring((LPCTSTR)IsDistinct),
		std::wstring((LPCTSTR)dataJoin),
		std::wstring((LPCTSTR)strFilter), std::wstring((LPCTSTR)csSort)).c_str());

	if (!explicitRestore && !liveSelectionPresent && selectedIds.empty() && focusId <= 0 && previousSql == sql &&
		(!pendingRestore.ids.empty() || pendingRestore.focusId > 0))
	{
		selectedIds = pendingRestore.ids;
		focusId = pendingRestore.focusId;
		focusList = focusList || pendingRestore.focusList;
	}
	else if (!explicitRestore && !liveSelectionPresent && selectedIds.empty() && focusId <= 0 &&
		!userSelectionChanged)
	{
		// Only use the process-wide focus after pending state and live rows have
		// been ruled out.
		focusId = theApp.m_FocusID;
		if (focusId > 0)
			selectedIds.push_back(focusId);
	}

	{
		ATL::CCritSecLock csLock(m_CritSection.m_sect);
		m_listItems.clear();
		m_query.sql = sql;
		m_query.countSql = countSql;
		m_query.filter = strFilter;
		m_query.sort = csSort;
		m_query.parentId = OrderGroupId();
		m_query.active = true;
		m_query.countReady = false;
		m_query.suppressFocusFallback = userSelectionChanged;
		m_query.firstPageCount = 0;
		m_query.pageSize = m_lstHeader.GetCountPerPage() + 2;
		m_requests.QueuePage(0, m_query.pageSize, true);
		m_requests.QueueCount();
		m_requests.QueueRestore(selectedIds, focusId, focusList);
	}
	m_noSearchResults = false;
	m_applyingSelectionRestore = true;
	m_lstHeader.SetItemCount(0);
	m_applyingSelectionRestore = false;
	m_lstHeader.RefreshVisibleRows();

	m_thread.FireLoadItems();

	MoveControls();

	countSql.Replace(_T("%"), _T("%%"));
	sql.Replace(_T("%"), _T("%%"));
	Log(StrF(_T("Start Fill List - Count SQL: %s, Query SQL: %s"), countSql, sql));

	return TRUE;
}

void CQPasteWnd::ShowRightClickMenu()
{
	POINT pp;
	CMenu cmPopUp;
	CMenu* cmSubMenu = NULL;

	GetCursorPos(&pp);
	if (cmPopUp.LoadMenu(IDR_QUICK_PASTE) != 0)
	{
		cmSubMenu = cmPopUp.GetSubMenu(0);
		if (!cmSubMenu)
		{
			return;
		}

		int nItem = m_lstHeader.GetCaret();

		CRect rc;
		m_lstHeader.GetItemRect(nItem, rc, LVIR_BOUNDS);
		ClientToScreen(rc);

		if (rc.PtInRect(pp) == FALSE)
		{
			pp.x = rc.left;
			pp.y = rc.bottom;
		}


		SetFriendChecks(cmSubMenu);

		AddShowStarredClipsMenuItem(cmSubMenu);

		theApp.m_Language.UpdateRightClickMenu(cmSubMenu);

		if (m_bShowStarredClips)
		{
			cmSubMenu->CheckMenuItem(ID_MENU_SHOWSTARREDCLIPS, MF_CHECKED);
		}

		cmSubMenu->TrackPopupMenu(TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RIGHTBUTTON, pp.x, pp.y, this, NULL);
	}
}

void CQPasteWnd::AddShowStarredClipsMenuItem(CMenu* pMenu)
{
	if (pMenu == NULL ||
		pMenu->GetMenuState(ID_MENU_SHOWSTARREDCLIPS, MF_BYCOMMAND) != 0xFFFFFFFF)
	{
		return;
	}

	CString csText = theApp.m_Language.GetString(_T("ShowStarredClips"), _T("Show Starred Clips"));
	CString shortcutText = m_actions.GetCmdKeyText(ActionEnums::SHOW_STARRED_CLIPS);
	if (shortcutText != _T("") &&
		csText.Find(_T("\t")) < 0)
	{
		csText += _T("\t");
		csText += shortcutText;
	}

	CString csFilterOn(_T("Filter On Selected Clip"));
	int nPos = -1;
	CMenu* pParentMenu = CMultiLanguage::GetMenuPos(pMenu, csFilterOn, nPos);
	if (pParentMenu != NULL &&
		nPos >= 0)
	{
		pParentMenu->InsertMenu(nPos + 1, MF_BYPOSITION | MF_STRING, ID_MENU_SHOWSTARREDCLIPS, csText);
		return;
	}

	CString csSearchQuickPaste(_T("Search Quick Paste"));
	nPos = -1;
	pParentMenu = CMultiLanguage::GetMenuPos(pMenu, csSearchQuickPaste, nPos);
	if (pParentMenu != NULL &&
		nPos >= 0)
	{
		pParentMenu->InsertMenu(nPos + 1, MF_BYPOSITION | MF_STRING, ID_MENU_SHOWSTARREDCLIPS, csText);
	}
}

void CQPasteWnd::SetFriendChecks(CMenu* pMenu)
{
	SetSendToMenu(pMenu, ID_MENU_SENTTO_FRIENDONE, 0);
	SetSendToMenu(pMenu, ID_MENU_SENTTO_FRIEND_TWO, 1);
	SetSendToMenu(pMenu, ID_MENU_SENTTO_FRIEND_THREE, 2);
	SetSendToMenu(pMenu, ID_MENU_SENTTO_FRIEND_FORE, 3);
	SetSendToMenu(pMenu, ID_MENU_SENTTO_FRIEND_FIVE, 4);
	SetSendToMenu(pMenu, ID_MENU_SENTTO_FRIEND_SIX, 5);
	SetSendToMenu(pMenu, ID_MENU_SENTTO_FRIEND_SEVEN, 6);
	SetSendToMenu(pMenu, ID_MENU_SENTTO_FRIEND_EIGHT, 7);
	SetSendToMenu(pMenu, ID_MENU_SENTTO_FRIEND_NINE, 8);
	SetSendToMenu(pMenu, ID_MENU_SENTTO_FRIEND_TEN, 9);
	SetSendToMenu(pMenu, ID_MENU_SENTTO_FRIEND_ELEVEN, 10);
	SetSendToMenu(pMenu, ID_MENU_SENTTO_FRIEND_TWELVE, 11);
	SetSendToMenu(pMenu, ID_MENU_SENTTO_FRIEND_THIRTEEN, 12);
	SetSendToMenu(pMenu, ID_MENU_SENTTO_FRIEND_FORETEEN, 13);
	SetSendToMenu(pMenu, ID_MENU_SENTTO_FRIEND_FIFTEEN, 14);

	if (CGetSetOptions::GetAllowFriends() == false)
	{
		CString csText("Send To");
		int nPos = -1;
		CMultiLanguage::GetMenuPos(pMenu, csText, nPos);
		if (nPos >= 0)
		{
			pMenu->DeleteMenu(nPos, MF_BYPOSITION);
		}
	}
	else
	{
		CString csText("Send To");
		int nPos = -1;
		CMenu* sendToMenu = CMultiLanguage::GetMenuPos(pMenu, csText, nPos, TRUE);

		if (sendToMenu != NULL)
		{
			m_customFriendsHelper.Load();
			m_customFriendsHelper.AddToMenu(sendToMenu);
		}
	}
}

void CQPasteWnd::SetMenuChecks(CMenu* pMenu)
{
	//Set the transparency Check
	if (!CGetSetOptions::GetEnableTransparency())
	{
		pMenu->CheckMenuItem(ID_MENU_TRANSPARENCY_NONE, MF_CHECKED);
	}
	else
	{
		int nTrans = CGetSetOptions::GetTransparencyPercent();
		int nCheckID = -1;
		switch (nTrans)
		{
		case 5:
			nCheckID = ID_MENU_TRANSPARENCY_5;
			break;
		case 10:
			nCheckID = ID_MENU_TRANSPARENCY_10;
			break;
		case 15:
			nCheckID = ID_MENU_TRANSPARENCY_15;
			break;
		case 20:
			nCheckID = ID_MENU_TRANSPARENCY_20;
			break;
		case 25:
			nCheckID = ID_MENU_TRANSPARENCY_25;
			break;
		case 30:
			nCheckID = ID_MENU_TRANSPARENCY_30;
			break;
		case 35:
			nCheckID = ID_TRANSPARENCY_35;
			break;
		case 40:
			nCheckID = ID_MENU_TRANSPARENCY_40;
			break;
		}
		if (nCheckID >= 0)
		{
			pMenu->CheckMenuItem(nCheckID, MF_CHECKED);
		}
	}

	//Set the lines per row check
	int nLinesPerRow = CGetSetOptions::GetLinesPerRow();
	int nCheckID = -1;
	switch (nLinesPerRow)
	{
	case 1:
		nCheckID = ID_MENU_LINESPERROW_1;
		break;
	case 2:
		nCheckID = ID_MENU_LINESPERROW_2;
		break;
	case 3:
		nCheckID = ID_MENU_LINESPERROW_3;
		break;
	case 4:
		nCheckID = ID_MENU_LINESPERROW_4;
		break;
	case 5:
		nCheckID = ID_MENU_LINESPERROW_5;
		break;
	}
	if (nCheckID >= 0)
	{
		pMenu->CheckMenuItem(nCheckID, MF_CHECKED);
	}

	//Set the position check
	int nPosition = CGetSetOptions::GetQuickPastePosition();
	nCheckID = -1;
	switch (nPosition)
	{
	case POS_AT_CARET:
		nCheckID = ID_MENU_POSITIONING_ATCARET;
		break;
	case POS_AT_CURSOR:
		nCheckID = ID_MENU_POSITIONING_ATCURSOR;
		break;
	case POS_AT_PREVIOUS:
		nCheckID = ID_MENU_POSITIONING_ATPREVIOUSPOSITION;
		break;
	}
	if (nCheckID >= 0)
	{
		pMenu->CheckMenuItem(nCheckID, MF_CHECKED);
	}

	theApp.UpdateMenuConnectCV(pMenu, ID_MENU_TOGGLECONNECTCV);

	if (CGetSetOptions::GetShowTextForFirstTenHotKeys())
	{
		pMenu->CheckMenuItem(ID_MENU_FIRSTTENHOTKEYS_SHOWHOTKEYTEXT, MF_CHECKED);
	}

	if (CGetSetOptions::GetUseCtrlNumForFirstTenHotKeys())
	{
		pMenu->CheckMenuItem(ID_MENU_FIRSTTENHOTKEYS_USECTRLNUM, MF_CHECKED);
	}

	if (CGetSetOptions::m_bShowPersistent)
	{
		pMenu->CheckMenuItem(ID_MENU_ALLWAYSONTOP, MF_CHECKED);
	}

	if (CGetSetOptions::GetAutoHide())
	{
		pMenu->CheckMenuItem(ID_MENU_AUTOHIDE, MF_CHECKED);
	}

	switch (CGetSetOptions::GetCaptionPos())
	{
	case 1:
		pMenu->CheckMenuItem(ID_VIEWCAPTIONBARON_RIGHT, MF_CHECKED);
		break;
	case 2:
		pMenu->CheckMenuItem(ID_VIEWCAPTIONBARON_BOTTOM, MF_CHECKED);
		break;
	case 3:
		pMenu->CheckMenuItem(ID_VIEWCAPTIONBARON_LEFT, MF_CHECKED);
		break;
	case 4:
		pMenu->CheckMenuItem(ID_VIEWCAPTIONBARON_TOP, MF_CHECKED);
		break;
	}

	if (CGetSetOptions::GetAllwaysShowDescription())
	{
		pMenu->CheckMenuItem(ID_MENU_QUICKOPTIONS_ALLWAYSSHOWDESCRIPTION, MF_CHECKED);
	}

	switch (CGetSetOptions::GetDoubleClickingOnCaptionDoes())
	{
	case TOGGLES_ALLWAYS_ON_TOP:
		pMenu->CheckMenuItem(ID_MENU_QUICKOPTIONS_DOUBLECLICKINGONCAPTION_TOGGLESALWAYSONTOP, MF_CHECKED);
		break;
	case TOGGLES_ALLWAYS_SHOW_DESCRIPTION:
		pMenu->CheckMenuItem(ID_MENU_QUICKOPTIONS_DOUBLECLICKINGONCAPTION_TOGGLESALWAYSSHOWDESCRIPTION, MF_CHECKED);
		break;
	case ROLLES_UP_WINDOW:
		pMenu->CheckMenuItem(ID_MENU_QUICKOPTIONS_DOUBLECLICKINGONCAPTION_ROLLUPWINDOW, MF_CHECKED);
		break;
	}

	if (CGetSetOptions::m_bPrompForNewGroupName)
	{
		pMenu->CheckMenuItem(ID_MENU_QUICKOPTIONS_PROMPTFORNEWGROUPNAMES, MF_CHECKED);
	}

	if (CGetSetOptions::m_bDrawThumbnail)
	{
		pMenu->CheckMenuItem(ID_MENU_QUICKOPTIONS_SHOWTHUMBNAILS, MF_CHECKED);
	}

	if (CGetSetOptions::m_bDrawRTF)
	{
		pMenu->CheckMenuItem(ID_MENU_QUICKOPTIONS_DRAWRTFTEXT, MF_CHECKED);
	}

	if (CGetSetOptions::m_bSendPasteMessageAfterSelection)
	{
		pMenu->CheckMenuItem(ID_MENU_QUICKOPTIONS_PASTECLIPAFTERSELECTION, MF_CHECKED);
	}

	if (CGetSetOptions::m_bFindAsYouType)
	{
		pMenu->CheckMenuItem(ID_MENU_QUICKOPTIONS_FINDASYOUTYPE, MF_CHECKED);
	}

	if (CGetSetOptions::m_bEnsureEntireWindowCanBeSeen)
	{
		pMenu->CheckMenuItem(ID_MENU_QUICKOPTIONS_ENSUREENTIREWINDOWISVISIBLE, MF_CHECKED);
	}

	if (CGetSetOptions::m_bShowAllClipsInMainList)
	{
		pMenu->CheckMenuItem(ID_MENU_QUICKOPTIONS_SHOWCLIPSTHATAREINGROUPSINMAINLIST, MF_CHECKED);
	}

	if (CGetSetOptions::GetPromptWhenDeletingClips())
	{
		pMenu->CheckMenuItem(ID_QUICKOPTIONS_PROMPTTODELETECLIP, MF_CHECKED);
	}

	if (CGetSetOptions::GetPasteAsAdmin())
	{
		pMenu->CheckMenuItem(ID_QUICKOPTIONS_ELEVATEPREVILEGESTOPASTEINTOELEVATEDAPPS, MF_CHECKED);
	}

	if (CGetSetOptions::GetShowInTaskBar())
	{
		pMenu->CheckMenuItem(ID_QUICKOPTIONS_SHOWINTASKBAR, MF_CHECKED);
	}

	if (CGetSetOptions::GetShowTextForFirstTenHotKeys())
	{
		pMenu->CheckMenuItem(ID_QUICKOPTIONS_SHOWTEXTFORFIRSTTENCOPYHOTKEYS, MF_CHECKED);
	}

	if (CGetSetOptions::GetShowIfClipWasPasted())
	{
		pMenu->CheckMenuItem(ID_QUICKOPTIONS_SHOWINDICATORACLIPHASBEENPASTED, MF_CHECKED);
	}

	if (CGetSetOptions::GetSearchDescription())
		pMenu->CheckMenuItem(ID_MENU_SEARCHDESCRIPTION, MF_CHECKED);

	if (CGetSetOptions::GetSearchFullText())
		pMenu->CheckMenuItem(ID_MENU_SEARCHFULLTEXT, MF_CHECKED);

	if (CGetSetOptions::GetSearchQuickPaste())
		pMenu->CheckMenuItem(ID_MENU_SEARCHQUICKPASTE, MF_CHECKED);

	if (m_bShowStarredClips)
		pMenu->CheckMenuItem(ID_MENU_SHOWSTARREDCLIPS, MF_CHECKED);

	if (CGetSetOptions::GetSimpleTextSearch())
		pMenu->CheckMenuItem(ID_MENU_CONTAINSTEXTSEARCHONLY, MF_CHECKED);

	if (CGetSetOptions::GetRegExTextSearch())
		pMenu->CheckMenuItem(ID_MENU_REGULAREXPRESSIONSEARCH, MF_CHECKED);

	if (CGetSetOptions::GetSimpleTextSearch() == FALSE &&
		CGetSetOptions::GetRegExTextSearch() == FALSE)
	{
		pMenu->CheckMenuItem(ID_MENU_WILDCARDSEARCH, MF_CHECKED);
	}
}

void CQPasteWnd::SetSendToMenu(CMenu* pMenu, int nMenuID, int nArrayPos)
{
	if (CGetSetOptions::m_SendClients[nArrayPos].csIP.GetLength() > 0)
	{
		CString cs;
		if (CGetSetOptions::m_SendClients[nArrayPos].csDescription != _T(""))
		{
			cs.Format(_T("(%s) - %s"), CGetSetOptions::m_SendClients[nArrayPos].csIP, CGetSetOptions::m_SendClients[nArrayPos].csDescription);
		}
		else
		{
			cs.Format(_T("%s"), CGetSetOptions::m_SendClients[nArrayPos].csIP);
		}
		pMenu->ModifyMenu(nMenuID, MF_BYCOMMAND, nMenuID, cs);
	}
	else
	{
		pMenu->DeleteMenu(nMenuID, MF_BYCOMMAND);
	}
}

LRESULT CQPasteWnd::OnSearch(WPARAM wParam, LPARAM lParam)
{
	CString csText;
	m_search.GetWindowText(csText);

	FillList(csText);

	m_lstHeader.SetFocus();

	MoveControls();

	m_search.SetSel(-1, 0);

	return TRUE;
}


///////////////////////////////////////////////////////////////////////
//Menu Stuff
///////////////////////////////////////////////////////////////////////
void CQPasteWnd::OnMenuLinesperrow1()
{
	SetLinesPerRow(1, false, true);
}

void CQPasteWnd::OnMenuLinesperrow2()
{
	SetLinesPerRow(2, false, true);
}

void CQPasteWnd::OnMenuLinesperrow3()
{
	SetLinesPerRow(3, false, true);
}

void CQPasteWnd::OnMenuLinesperrow4()
{
	SetLinesPerRow(4, false, true);
}

void CQPasteWnd::OnMenuLinesperrow5()
{
	SetLinesPerRow(5, false, true);
}

void CQPasteWnd::SetLinesPerRow(int lines, bool force, bool resetListCount)
{
	ARRAY Indexs;
	int listCount = 0;

	if (resetListCount)
	{
		//save and restore state, list box seems to pain funny (gap at header) if items are not reset
		m_lstHeader.GetSelectionIndexes(Indexs);
		if (Indexs.GetCount() <= 0)
		{
			Indexs.Add(0);
		}
		listCount = m_lstHeader.GetItemCount();
		m_applyingSelectionRestore = true;
		m_lstHeader.SetItemCountEx(0);
	}

	CGetSetOptions::SetLinesPerRow(lines);
	m_lstHeader.SetNumberOfLinesPerRow(lines, force);

	ATL::CCritSecLock csLock(m_CritSection.m_sect);

	m_cf_dibCache.clear();
	m_cf_NO_dibCache.clear();
	m_cf_rtfCache.clear();
	m_cf_NO_rtfCache.clear();

	if (resetListCount)
	{
		m_lstHeader.SetItemCountEx(listCount);
		m_lstHeader.SetListPos(Indexs[0]);
		m_lstHeader.RefreshVisibleRows();
		m_applyingSelectionRestore = false;
	}
}

void CQPasteWnd::OnMenuDelete()
{
	DeleteSelectedRows();
}

void CQPasteWnd::OnMenuPositioningAtcaret()
{
	CGetSetOptions::SetQuickPastePosition(POS_AT_CARET);
}

void CQPasteWnd::OnMenuPositioningAtcursor()
{
	CGetSetOptions::SetQuickPastePosition(POS_AT_CURSOR);
}

void CQPasteWnd::OnMenuPositioningAtpreviousposition()
{
	CGetSetOptions::SetQuickPastePosition(POS_AT_PREVIOUS);
}

void CQPasteWnd::OnMenuOptions()
{
	theApp.m_pMainFrame->SendMessage(WM_SHOW_OPTIONS, 0, 0);
}

void CQPasteWnd::OnMenuExitprogram()
{
	::SendMessage(theApp.m_MainhWnd, WM_CLOSE, 0, 0);
}

void CQPasteWnd::OnMenuToggleConnectCV()
{
	this->DoAction(ActionEnums::TOGGLE_CLIPBOARD_CONNECTION);
}

void CQPasteWnd::OnUpdate32775(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::TOGGLE_CLIPBOARD_CONNECTION);
}

void CQPasteWnd::OnMenuProperties()
{
	this->DoAction(ActionEnums::CLIP_PROPERTIES);
}

void CQPasteWnd::UpdateFont()
{
	LOGFONT lf;
	CGetSetOptions::GetFont(lf);
	lf.lfHeight = m_DittoWindow.m_dpi.Scale(lf.lfHeight);
	m_lstHeader.SetLogFont(lf);
	UpdateThemeFonts();
}

void CQPasteWnd::UpdateThemeFonts()
{
	const UINT dpi = m_DittoWindow.m_dpi.GetDPI();
	CFont* body = AppFonts::Inst().Get(Font_Body, dpi);
	CFont* caption = AppFonts::Inst().Get(Font_Caption, dpi);
	m_search.SetFont(body);
	if (body != NULL)
		m_search.SetPromptFont(*body);
	m_GroupTree.SetFont(body);
	m_stGroup.SetFont(caption);
	m_alwaysOnToWarningStatic.SetFont(caption);
	const auto& tokens = CGetSetOptions::m_Theme.GetTokenSnapshot();
	m_alwaysOnToWarningStatic.SetBkColor(tokens.accentSubtle);
	m_alwaysOnToWarningStatic.SetTextColor(tokens.textPrimary);
	m_stGroup.SetBkColor(tokens.surfaceBase);
	m_stGroup.SetTextColor(tokens.textSecondary);

	m_noSearchResultsStatic.SetBkColor(tokens.surfaceBase);
	m_noSearchResultsStatic.SetTextColor(tokens.textSecondary);
	m_noSearchResultsStatic.SetFont(body);

	m_lstHeader.CreateSmallFont();
}

void CQPasteWnd::OnMenuFirsttenhotkeysUsectrlnum()
{
	CGetSetOptions::SetUseCtrlNumForFirstTenHotKeys(!CGetSetOptions::GetUseCtrlNumForFirstTenHotKeys());
	m_lstHeader.RefreshVisibleRows();
}

void CQPasteWnd::OnMenuFirsttenhotkeysShowhotkeytext()
{
	CGetSetOptions::SetShowTextForFirstTenHotKeys(!CGetSetOptions::GetShowTextForFirstTenHotKeys());
	m_lstHeader.SetShowTextForFirstTenHotKeys(CGetSetOptions::GetShowTextForFirstTenHotKeys());

	m_lstHeader.RefreshVisibleRows();
}

void CQPasteWnd::OnViewcaptionbaronRight()
{
	SetCaptionOn(CAPTION_RIGHT, false, CGetSetOptions::m_Theme.GetCaptionSize(), CGetSetOptions::m_Theme.GetCaptionFontSize());
	CGetSetOptions::SetCaptionPos(CAPTION_RIGHT);
}

void CQPasteWnd::OnViewcaptionbaronBottom()
{
	SetCaptionOn(CAPTION_BOTTOM, false, CGetSetOptions::m_Theme.GetCaptionSize(), CGetSetOptions::m_Theme.GetCaptionFontSize());
	CGetSetOptions::SetCaptionPos(CAPTION_BOTTOM);
}

void CQPasteWnd::OnViewcaptionbaronLeft()
{
	SetCaptionOn(CAPTION_LEFT, false, CGetSetOptions::m_Theme.GetCaptionSize(), CGetSetOptions::m_Theme.GetCaptionFontSize());
	CGetSetOptions::SetCaptionPos(CAPTION_LEFT);
}

void CQPasteWnd::OnViewcaptionbaronTop()
{
	SetCaptionOn(CAPTION_TOP, false, CGetSetOptions::m_Theme.GetCaptionSize(), CGetSetOptions::m_Theme.GetCaptionFontSize());
	CGetSetOptions::SetCaptionPos(CAPTION_TOP);
}

void CQPasteWnd::OnMenuAutohide()
{
	bool bAutoHide = !CGetSetOptions::GetAutoHide();
	CGetSetOptions::SetAutoHide(bAutoHide);
}

void CQPasteWnd::OnMenuViewfulldescription()
{
	this->DoAction(ActionEnums::SHOWDESCRIPTION);
}

void CQPasteWnd::OnMenuAllwaysontop()
{
	this->DoAction(ActionEnums::TOGGLESHOWPERSISTANT);
}

void CQPasteWnd::OnMenuNewGroup()
{
	this->DoAction(ActionEnums::NEWGROUP);
}

void CQPasteWnd::OnMenuNewGroupSelection()
{
	this->DoAction(ActionEnums::NEWGROUPSELECTION);
}

void CQPasteWnd::OnMenuQuickoptionsAllwaysshowdescription()
{
	CGetSetOptions::SetAllwaysShowDescription(!CGetSetOptions::m_bAllwaysShowDescription);

}

void CQPasteWnd::OnMenuQuickoptionsDoubleclickingoncaptionTogglesalwaysontop()
{
	CGetSetOptions::SetDoubleClickingOnCaptionDoes(TOGGLES_ALLWAYS_ON_TOP);

}

void CQPasteWnd::OnMenuQuickoptionsDoubleclickingoncaptionRollupwindow()
{
	CGetSetOptions::SetDoubleClickingOnCaptionDoes(ROLLES_UP_WINDOW);

}

void CQPasteWnd::OnMenuQuickoptionsDoubleclickingoncaptionTogglesshowdescription()
{
	CGetSetOptions::SetDoubleClickingOnCaptionDoes(TOGGLES_ALLWAYS_SHOW_DESCRIPTION);
}

void CQPasteWnd::OnMenuQuickoptionsPromptfornewgroupnames()
{
	CGetSetOptions::SetPrompForNewGroupName(!CGetSetOptions::m_bPrompForNewGroupName);
}

void CQPasteWnd::OnMenuViewgroups()
{
	this->DoAction(ActionEnums::SHOWGROUPS);
}

void CQPasteWnd::OnMenuQuickpropertiesSettoneverautodelete()
{
	CWaitCursor wait;
	ARRAY IDs;
	if (!m_lstHeader.GetSelectionItemData(IDs, true))
	{
		m_lstHeader.RefreshVisibleRows();
		return;
	}

	INT_PTR count = IDs.GetSize();

	for (int i = 0; i < count; i++)
	{
		try
		{
			theApp.m_db.execDMLEx(_T("UPDATE Main SET lDontAutoDelete = %d where lID = %d;"), (int)CTime::GetCurrentTime().GetTime(), IDs[i]);
		}
		CATCH_SQLITE_EXCEPTION
	}

	FillList(m_strSearch, &IDs);
}

void CQPasteWnd::OnMenuQuickpropertiesAutodelete()
{
	CWaitCursor wait;
	ARRAY IDs;
	if (!m_lstHeader.GetSelectionItemData(IDs, true))
	{
		m_lstHeader.RefreshVisibleRows();
		return;
	}

	INT_PTR count = IDs.GetSize();

	for (int i = 0; i < count; i++)
	{
		try
		{
			theApp.m_db.execDMLEx(_T("UPDATE Main SET lDontAutoDelete = 0 where lID = %d;"), IDs[i]);
		}
		CATCH_SQLITE_EXCEPTION
	}

	FillList(m_strSearch, &IDs);
}

void CQPasteWnd::OnMenuQuickpropertiesRemovehotkey()
{
	CWaitCursor wait;
	ARRAY IDs;
	if (!m_lstHeader.GetSelectionItemData(IDs, true))
	{
		m_lstHeader.RefreshVisibleRows();
		return;
	}

	INT_PTR count = IDs.GetSize();

	for (int i = 0; i < count; i++)
	{
		try
		{
			theApp.m_db.execDMLEx(_T("UPDATE Main SET lShortCut = 0, globalShortCut = 0 where lID = %d;"), IDs[i]);
			g_HotKeys.Remove(IDs[i], CHotKey::PASTE_OPEN_CLIP);
			theApp.m_db.execDMLEx(_T("UPDATE Main SET MoveToGroupShortCut = 0, GlobalMoveToGroupShortCut = 0 where lID = %d;"), IDs[i]);
			g_HotKeys.Remove(IDs[i], CHotKey::MOVE_TO_GROUP);
		}
		CATCH_SQLITE_EXCEPTION
	}

	FillList(m_strSearch, &IDs);
}

void CQPasteWnd::OnQuickpropertiesRemovequickpaste()
{
	CWaitCursor wait;
	ARRAY IDs;
	if (!m_lstHeader.GetSelectionItemData(IDs, true))
	{
		m_lstHeader.RefreshVisibleRows();
		return;
	}

	INT_PTR count = IDs.GetSize();

	for (int i = 0; i < count; i++)
	{
		try
		{
			theApp.m_db.execDMLEx(_T("UPDATE Main SET QuickPasteText = '' where lID = %d;"), IDs[i]);
		}
		CATCH_SQLITE_EXCEPTION
	}

	FillList(m_strSearch, &IDs);
}

void CQPasteWnd::OnMenuSenttoFriendFifteen()
{
	SendToFriendbyPos(14, _T(""));
}

void CQPasteWnd::OnMenuSenttoFriendForeteen()
{
	SendToFriendbyPos(13, _T(""));
}

void CQPasteWnd::OnMenuSenttoFriendThirteen()
{
	SendToFriendbyPos(12, _T(""));
}

void CQPasteWnd::OnMenuSenttoFriendTwelve()
{
	SendToFriendbyPos(11, _T(""));
}

void CQPasteWnd::OnMenuSenttoFriendEleven()
{
	SendToFriendbyPos(10, _T(""));
}

void CQPasteWnd::OnMenuSenttoFriendTen()
{
	SendToFriendbyPos(9, _T(""));
}

void CQPasteWnd::OnMenuSenttoFriendNine()
{
	SendToFriendbyPos(8, _T(""));
}

void CQPasteWnd::OnMenuSenttoFriendEight()
{
	SendToFriendbyPos(7, _T(""));
}

void CQPasteWnd::OnMenuSenttoFriendSeven()
{
	SendToFriendbyPos(6, _T(""));
}

void CQPasteWnd::OnMenuSenttoFriendSix()
{
	SendToFriendbyPos(5, _T(""));
}

void CQPasteWnd::OnMenuSenttoFriendFive()
{
	SendToFriendbyPos(4, _T(""));
}

void CQPasteWnd::OnMenuSenttoFriendFore()
{
	SendToFriendbyPos(3, _T(""));
}

void CQPasteWnd::OnMenuSenttoFriendThree()
{
	SendToFriendbyPos(2, _T(""));
}

void CQPasteWnd::OnMenuSenttoFriendTwo()
{
	SendToFriendbyPos(1, _T(""));
}

void CQPasteWnd::OnMenuSenttoFriendone()
{
	SendToFriendbyPos(0, _T(""));
}

void CQPasteWnd::OnMenuGroupsMovetogroup()
{
	this->DoAction(ActionEnums::MOVE_CLIP_TO_GROUP);
}

void CQPasteWnd::OnMenuPasteplaintextonly()
{
	this->DoAction(ActionEnums::PASTE_SELECTED_PLAIN_TEXT);
}

void CQPasteWnd::OnPromptToDeleteClip()
{
	CGetSetOptions::SetPromptWhenDeletingClips(!CGetSetOptions::GetPromptWhenDeletingClips());
}

void CQPasteWnd::OnMakeTopStickyClip()
{
	this->DoAction(ActionEnums::MAKE_TOP_STICKY);
}

void CQPasteWnd::OnMakeLastStickyClip()
{
	this->DoAction(ActionEnums::MAKE_LAST_STICKY);
}

void CQPasteWnd::OnRemoveSticky()
{
	this->DoAction(ActionEnums::REMOVE_STICKY);
}

void CQPasteWnd::OnUpdateStickyclipsMaketopstickyclip(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::MAKE_TOP_STICKY);
}

void CQPasteWnd::OnUpdateStickyclipsMakelaststickyclip(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::MAKE_LAST_STICKY);
}

void CQPasteWnd::OnUpdateStickyclipsRemovestickysetting(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::REMOVE_STICKY);
}

void CQPasteWnd::OnElevateAppToPasteIntoElevatedApp()
{
	this->DoAction(ActionEnums::ELEVATE_PRIVlEGES);
}

void CQPasteWnd::OnMenuExport()
{
	CClipIDs IDs;
	INT_PTR lCount = m_lstHeader.GetSelectedCount();
	if (lCount <= 0)
	{
		return;
	}

	if (!m_lstHeader.GetSelectionItemData(IDs, true))
	{
		m_lstHeader.RefreshVisibleRows();
		return;
	}
	lCount = IDs.GetSize();
	if (lCount <= 0)
	{
		return;
	}

	OPENFILENAME ofn;
	TCHAR szFile[400];
	TCHAR szDir[400];

	memset(&szFile, 0, sizeof(szFile));
	memset(szDir, 0, sizeof(szDir));
	memset(&ofn, 0, sizeof(ofn));

	CString csInitialDir = CGetSetOptions::GetLastImportDir();
	STRCPY(szDir, csInitialDir);

	ofn.lStructSize = sizeof(OPENFILENAME);
	ofn.hwndOwner = m_hWnd;
	ofn.lpstrFile = szFile;
	ofn.nMaxFile = sizeof(szFile);
	ofn.lpstrFilter = _T("Exported Ditto Clips (.dto)\0*.dto\0\0");
	ofn.nFilterIndex = 1;
	ofn.lpstrFileTitle = NULL;
	ofn.nMaxFileTitle = 0;
	ofn.lpstrInitialDir = szDir;
	ofn.lpstrDefExt = _T("dto");
	ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;

	m_bHideWnd = false;

	if (GetSaveFileName(&ofn))
	{
		using namespace nsPath;
		CPath path(ofn.lpstrFile);
		CString csPath = path.GetPath();
		CGetSetOptions::SetLastExportDir(csPath);

		CString csFile(ofn.lpstrFile);
		IDs.Export(csFile);
	}

	m_bHideWnd = true;
}

void CQPasteWnd::OnMenuImport()
{
	m_bHideWnd = false;
	theApp.ImportClips(m_hWnd);
	m_bHideWnd = true;
}

void CQPasteWnd::OnMenuHelp()
{
	CHyperLink::GotoURL(_T("https://github.com/sabrogden/Ditto/wiki"), SW_SHOW);
}

void CQPasteWnd::OnMenuQuickoptionsFont()
{
	m_bHideWnd = false;

	CDimWnd dimmer(this);

	CFont* pFont = m_lstHeader.GetFont();
	LOGFONT lf;
	pFont->GetLogFont(&lf);

	lf.lfHeight = m_DittoWindow.m_dpi.UnScale(lf.lfHeight);

	CFontDialog dlg(&lf);
	if (dlg.DoModal() == IDOK)
	{
		CGetSetOptions::SetFont(*dlg.m_cf.lpLogFont);
		(*dlg.m_cf.lpLogFont).lfHeight = m_DittoWindow.m_dpi.Scale((*dlg.m_cf.lpLogFont).lfHeight);
		m_lstHeader.SetLogFont(*dlg.m_cf.lpLogFont);
		this->SetLinesPerRow(CGetSetOptions::GetLinesPerRow(), true, true);
	}

	m_bHideWnd = true;
}

void CQPasteWnd::OnMenuQuickoptionsShowthumbnails()
{
	CGetSetOptions::SetDrawThumbnail(!CGetSetOptions::m_bDrawThumbnail);
	m_lstHeader.RefreshVisibleRows();
}

void CQPasteWnd::OnMenuQuickoptionsDrawrtftext()
{
	CGetSetOptions::SetDrawRTF(!CGetSetOptions::m_bDrawRTF);
	m_lstHeader.RefreshVisibleRows();
}

void CQPasteWnd::OnMenuQuickoptionsPasteclipafterselection()
{
	CGetSetOptions::SetSendPasteAfterSelection(!CGetSetOptions::m_bSendPasteMessageAfterSelection);
}

void CQPasteWnd::OnMenuQuickoptionsFindasyoutype()
{
	CGetSetOptions::SetFindAsYouType(!CGetSetOptions::m_bFindAsYouType);
}

void CQPasteWnd::OnMenuQuickoptionsEnsureentirewindowisvisible()
{
	CGetSetOptions::SetEnsureEntireWindowCanBeSeen(!CGetSetOptions::m_bEnsureEntireWindowCanBeSeen);
}

void CQPasteWnd::OnMenuQuickoptionsShowclipsthatareingroupsinmainlist()
{
	CGetSetOptions::SetShowAllClipsInMainList(!CGetSetOptions::m_bShowAllClipsInMainList);

	CString csText;
	m_search.GetWindowText(csText);
	FillList(csText);
}

void CQPasteWnd::OnMenuEdititem()
{
	this->DoAction(ActionEnums::EDITCLIP);
}

void CQPasteWnd::OnMenuNewclip()
{
	this->DoAction(ActionEnums::NEWCLIP);
}


///////////////////////////////////////////////////////////////////////
//END END Menu Stuff
///////////////////////////////////////////////////////////////////////


BOOL CQPasteWnd::SendToFriendbyPos(int nPos, CString override_IP_Host)
{
	if (CGetSetOptions::GetAllowFriends() == false)
	{
		return FALSE;
	}

	CWaitCursor wait;

	m_bHideWnd = false;

	CClipIDs IDs;
	INT_PTR count = m_lstHeader.GetSelectedCount();
	if (count <= 0)
	{
		return FALSE;
	}

	if (!m_lstHeader.GetSelectionItemData(IDs, true))
	{
		m_lstHeader.RefreshVisibleRows();
		m_bHideWnd = true;
		return FALSE;
	}
	count = IDs.GetSize();
	if (count <= 0)
	{
		return FALSE;
	}

	CSendToFriendInfo Info;

	BOOL bRet = FALSE;

	try
	{
		Info.m_manualSend = true;
		Info.m_csIP = override_IP_Host;
		if (Info.m_csIP == _T(""))
		{
			Info.m_csIP = CGetSetOptions::m_SendClients[nPos].csIP;
		}

		if (Info.m_csIP != _T(""))
		{
			CPopup Popup(0, 0, m_hWnd);
			Popup.Show(StrF(_T("Sending clip to %s"), Info.m_csIP));

			Info.m_pPopup = &Popup;

			Info.m_pClipList = new CClipList;

			// One Main IN-list query + one Data IN-list range query replace the
			// old N x (SELECT mText ... + LoadFormats) per-ID loop. The ID list
			// below is iterated in selection order, IDs missing from Main are
			// skipped as the old eof check did, and each clip's formats keep
			// LoadFormats' lID-desc order via (lParentID, Data.lID desc).
			std::vector<int> batchIds;
			for (int i = 0; i < count; i++)
			{
				batchIds.push_back(IDs[i]);
			}

			// Plain rows, not CClipFormats: ~CClipFormat frees its HGLOBAL,
			// so owning wrappers must only exist inside the destination
			// CClips (built with the same single-reused-cf + trailing
			// m_hgData = 0 pattern CClip::LoadFormats uses).
			struct BatchClipFormat
			{
				int dataId;
				int parentId;
				CLIPFORMAT cfType;
				HGLOBAL hgData;
			};

			std::map<int, CString> batchDescs;
			std::map<int, std::vector<BatchClipFormat>> batchFormats;

			CppSQLite3Query batchMainQ = theApp.m_db.execQuery(
				CString(ListQuery::BuildMainBatchSql(batchIds).c_str()));
			while (batchMainQ.eof() == false)
			{
				batchDescs[batchMainQ.getIntField(_T("lID"))] =
					batchMainQ.getStringField(_T("mText"));
				batchMainQ.nextRow();
			}

			CppSQLite3Query batchDataQ = theApp.m_db.execQuery(
				CString(ListQuery::BuildDataBatchSql(batchIds).c_str()));
			while (batchDataQ.eof() == false)
			{
				BatchClipFormat f;
				f.dataId = batchDataQ.getIntField(_T("lID"));
				f.parentId = batchDataQ.getIntField(_T("lParentID"));
				f.cfType = GetFormatID(batchDataQ.getStringField(_T("strClipBoardFormat")));
				f.hgData = 0;

				int nDataLen = 0;
				const unsigned char* cData = batchDataQ.getBlobField(_T("ooData"), nDataLen);
				if (cData != NULL)
				{
					f.hgData = NewGlobalP((LPVOID)cData, nDataLen);
				}

				batchFormats[f.parentId].push_back(f);
				batchDataQ.nextRow();
			}

			CClipFormat cf;
			for (int i = 0; i < count; i++)
			{
				std::map<int, CString>::iterator descIt = batchDescs.find(IDs[i]);
				if (descIt == batchDescs.end())
				{
					continue;
				}

				CClip* pClip = new CClip;
				if (pClip)
				{
					std::map<int, std::vector<BatchClipFormat>>::iterator fmtIt = batchFormats.find(IDs[i]);
					if (fmtIt != batchFormats.end())
					{
						std::vector<BatchClipFormat>::iterator fmt = fmtIt->second.begin();
						while (fmt != fmtIt->second.end())
						{
							cf.m_dataId = fmt->dataId;
							cf.m_parentId = fmt->parentId;
							cf.m_cfType = fmt->cfType;
							cf.m_hgData = fmt->hgData;
							pClip->m_Formats.Add(cf);
							fmt++;
						}
					}

					pClip->m_Desc = descIt->second;
					pClip->m_id = IDs[i];
					Info.m_pClipList->AddTail(pClip);
				}
			}
			// Destination CClips own every handle now; keep this one from
			// freeing the last handle it carried (LoadFormats does the same).
			cf.m_hgData = 0;

			if (SendToFriend(Info) == FALSE)
			{
				MessageBox(StrF(_T("Error Sending data to %s\n\n%s"), Info.m_csIP, Info.m_csErrorText), _T("Ditto"), MB_OK | MB_TOPMOST);
			}
			else
			{
				bRet = TRUE;
			}
		}
	}
	CATCH_SQLITE_EXCEPTION

		m_bHideWnd = true;

	return bRet;
}

LRESULT CQPasteWnd::OnDelete(WPARAM wParam, LPARAM lParam)
{
	DeleteSelectedRows();
	return TRUE;
}

void CQPasteWnd::DeleteSelectedRows()
{
	if (CGetSetOptions::GetPromptWhenDeletingClips())
	{
		bool bStartValue = m_bHideWnd;
		m_bHideWnd = false;

		int nRet = MessageBox(theApp.m_Language.GetString("Delete_Clip", "Delete Selected Clips?"), _T("Ditto"), MB_OKCANCEL | MB_TOPMOST);

		m_bHideWnd = bStartValue;

		if (nRet != IDOK)
		{
			return;
		}
	}

	CClipIDs IDs;
	ARRAY Indexs;

	if (m_lstHeader.GetSelectedCount() == 0)
	{
		return;
	}


	if (!m_lstHeader.GetSelectionItemData(IDs, true))
	{
		// Owner-data rows can be selected before their IDs arrive. Keep the
		// selection intact and let the visible rows finish loading.
		m_lstHeader.RefreshVisibleRows();
		return;
	}
	m_lstHeader.GetSelectionIndexes(Indexs);

	DeleteClips(IDs, Indexs);
}

bool CQPasteWnd::DeleteClips(CClipIDs& IDs, ARRAY& Indexs)
{
	if (Indexs.GetCount() > 0 && IDs.GetCount() < Indexs.GetCount())
	{
		m_lstHeader.RefreshVisibleRows();
		return false;
	}
	std::vector<int> deletedIds;
	std::unordered_set<int> deletedIdSet;
	for (INT_PTR index = 0; index < IDs.GetCount(); ++index)
	{
		deletedIds.push_back(IDs[index]);
		deletedIdSet.insert(IDs[index]);
	}
	ARRAY selection;
	if (!m_lstHeader.GetSelectionItemData(selection, true))
	{
		// The selection changed while IDs were being collected or contains an
		// owner-data row that has not loaded. Leave the query and selection alone
		// so the user can retry after the row is available.
		m_lstHeader.RefreshVisibleRows();
		return false;
	}
	ARRAY remaining;
	for (INT_PTR index = 0; index < selection.GetCount(); ++index)
	{
		if (deletedIdSet.count(selection[index]) == 0)
			remaining.Add(selection[index]);
	}
	{
		ATL::CCritSecLock csLock(m_CritSection.m_sect);
		if (remaining.GetCount() == 0 && Indexs.GetCount() > 0)
		{
			const int first = Indexs[0];
			int fallbackId = -1;
			for (int row = 0; row < static_cast<int>(m_listItems.size()); ++row)
			{
				const int id = m_listItems[row].m_lID;
				if (id <= 0 || deletedIdSet.count(id) != 0)
					continue;
				fallbackId = id;
				if (row >= first)
					break;
			}
			if (fallbackId > 0)
				remaining.Add(fallbackId);
		}
	}
	InvalidateListQuery();
	IDs.DeleteIDs(true, theApp.m_db);
	for (int id : deletedIds)
	{
		RemoveFromImageRtfCache(-1, id);
		g_HotKeys.Remove(id, CHotKey::PASTE_OPEN_CLIP);
	}
	CClip::m_LastAddedCRC = 0;
	m_extraDataThread.FireLoadAccelerators();
	FillList(m_strSearch, &remaining);
	return true;
}

void CQPasteWnd::RemoveFromImageRtfCache(int row, int id)
{
	ATL::CCritSecLock csLock(m_CritSection.m_sect);

	if (id < 0)
	{
		id = m_lstHeader.GetItemData(row);
	}

	CF_DibTypeMap::iterator iterDib = m_cf_dibCache.find(id);
	if (iterDib != m_cf_dibCache.end())
	{
		m_cf_dibCache.erase(iterDib);
	}

	CF_NoDibTypeMap::iterator iterNoDib = m_cf_NO_dibCache.find(id);
	if (iterNoDib != m_cf_NO_dibCache.end())
	{
		m_cf_NO_dibCache.erase(iterNoDib);
	}

	CF_DibTypeMap::iterator iterRtf = m_cf_rtfCache.find(id);
	if (iterRtf != m_cf_rtfCache.end())
	{
		m_cf_rtfCache.erase(iterRtf);
	}

	CF_NoDibTypeMap::iterator iterNoRtf = m_cf_NO_rtfCache.find(id);
	if (iterNoRtf != m_cf_NO_rtfCache.end())
	{
		m_cf_NO_rtfCache.erase(iterNoRtf);
	}
}

CString CQPasteWnd::LoadDescription(int nItem)
{
	if (nItem < 0 || nItem >= m_lstHeader.GetItemCount())
	{
		return "";
	}

	CString cs;
	try
	{
		int id = m_lstHeader.GetItemData(nItem);

		CppSQLite3Query q = theApp.m_db.execQueryEx(_T("SELECT mText FROM Main WHERE lID = %d"), id);
		if (q.eof() == false)
		{
			cs = q.getStringField(0);
		}
	}
	CATCH_SQLITE_EXCEPTION

		return cs;
}

void CQPasteWnd::MoveSelection(bool down, bool requireModifersActive)
{
	if (m_bModifersMoveActive || requireModifersActive == false)
	{
		ARRAY arr;
		m_lstHeader.GetSelectionIndexes(arr);
		if (arr.GetCount() > 0)
		{
			int index = arr[0];

			if (down)
			{
				if (index < m_lstHeader.GetItemCount() - 1)
				{
					m_lstHeader.SetListPos(index + 1);
				}
			}
			else
			{
				if (index > 0)
				{
					m_lstHeader.SetListPos(index - 1);
				}
			}
		}
		else
		{
			if (m_lstHeader.GetItemCount() > 0)
			{
				m_lstHeader.SetListPos(0);
			}
		}
	}
}

void CQPasteWnd::OnKeyStateUp()
{
	if (CGetSetOptions::m_moveSelectionOnOpenHotkey)
	{
		if (m_bModifersMoveActive)
		{
			Log(_T("OnKeyStateUp"));
			SetTimer(TIMER_PASTE_FROM_MODIFER, CGetSetOptions::GetKeyStatePasteDelay(), NULL);
		}
		else
		{
			Log(_T("OnKeyStateUp - Modifers not active"));
		}
	}
}

void CQPasteWnd::SetKeyModiferState(bool bActive)
{
	if (CGetSetOptions::m_moveSelectionOnOpenHotkey)
	{
		Log(StrF(_T("SetKeyModiferState %d"), bActive));
		m_bModifersMoveActive = bActive;
	}
}

BOOL CQPasteWnd::PreTranslateMessage(MSG* pMsg)
{
	switch (pMsg->message)
	{
	case WM_MBUTTONUP:
	{
		MSG msg;
		msg.lParam = 0;
		msg.wParam = VK_MOUSE_MIDDLE_CLICK;
		msg.message = WM_KEYDOWN;
		if (CheckActions(&msg) == false)
		{
		}
	}
	break;
	case WM_NCMOUSEMOVE:
	case WM_MOUSEMOVE:
	{
		if (CGetSetOptions::m_bShowPersistent)
		{
			bool hasFocus = ::GetForegroundWindow() == m_hWnd;
			if (hasFocus == false)
			{
				DWORD tick = GetTickCount();
				if ((tick - m_lastNonActiveMouseMove) > 1000)
				{
					theApp.m_activeWnd.TrackActiveWnd(true);
					m_lastNonActiveMouseMove = GetTickCount();
				}
			}
			else
			{
				m_lastNonActiveMouseMove = 0;
			}
		}
	}
	break;
	default:
		if (CheckActions(pMsg))
		{
			return TRUE;
		}
		else if (pMsg->message == WM_CHAR)
		{
			const bool fromTypeToSearchWindow =
				pMsg->hwnd == m_lstHeader.m_hWnd || pMsg->hwnd == m_sidebar.m_hWnd;
			if (fromTypeToSearchWindow)
			{
				const BYTE modifiers = CAccels::GetKeyStateModifiers();
				const bool hasControlAltOrWin = (modifiers & (HOTKEYF_CONTROL | HOTKEYF_ALT | HOTKEYF_EXT)) != 0;
				if (ditto::ui::ShouldTypeToSearch(static_cast<unsigned int>(pMsg->wParam), hasControlAltOrWin))
				{
					bool bStartNewSearch = (IsSearchFocused() == false);
					TCHAR ch = (TCHAR)pMsg->wParam;
					m_search.SetFocus();
					CString csSearch;
					if (bStartNewSearch == false)
					{
						m_search.GetWindowText(csSearch);
					}
					csSearch += ch;
					m_search.SetWindowText(csSearch);
					int nLen = csSearch.GetLength();
					m_search.SetSel(nLen, nLen);

					OnSearchEditChange();

					return TRUE;
				}
			}
		}
		break;
	}
	return CWndEx::PreTranslateMessage(pMsg);
}

bool CQPasteWnd::CheckActions(MSG* pMsg)
{
	bool ret = false;
	CAccel a;

	if (m_bModifersMoveActive)
	{
		if (m_modifierKeyActions.OnMsg(pMsg, a))
		{
			ret = DoAction(a);
		}
	}

	if (ret == false)
	{
		if (m_actions.OnMsg(pMsg, a))
		{
			KillTimer(TIMER_DO_ACTION);
			ret = DoAction(a);
		}
		else if (a.Cmd > 0)
		{
			m_timerAction = a;
			SetTimer(TIMER_DO_ACTION, CGetSetOptions::m_doubleKeyStrokeTimeout, NULL);

			ret = true;
		}
	}

	return ret;
}

bool CQPasteWnd::DoAction(DWORD cmd)
{
	CAccel a(0, cmd);
	return DoAction(a);
}

bool CQPasteWnd::DoAction(CAccel a)
{
	bool ret = false;

	switch (a.Cmd)
	{
	case ActionEnums::SHOWDESCRIPTION:
		ret = DoActionShowDescription();
		break;
	case ActionEnums::NEXTDESCRIPTION:
		ret = DoActionNextDescription();
		break;
	case ActionEnums::PREVDESCRIPTION:
		ret = DoActionPrevDescription();
		break;
	case ActionEnums::SHOWMENU:
		ret = DoActionShowMenu();
		break;
	case ActionEnums::SYSTEM_MENU:
		ret = DoActionShowSystemMenu();
		break;
	case ActionEnums::NEWGROUP:
		ret = DoActionNewGroup();
		break;
	case ActionEnums::NEWGROUPSELECTION:
		ret = DoActionNewGroupSelection();
		break;
	case ActionEnums::TOGGLEFILELOGGING:
		ret = DoActionToggleFileLogging();
		break;
	case ActionEnums::TOGGLEOUTPUTDEBUGSTRING:
		ret = DoActionToggleOutputDebugString();
		break;
	case ActionEnums::CLOSEWINDOW:
		ret = DoActionCloseWindow();
		break;
	case ActionEnums::FORCE_CLOSE_WINDOW:
		ret = DoActionForceCloseWindow();
		break;
	case ActionEnums::NEXTTABCONTROL:
		ret = DoActionNextTabControl();
		break;
	case ActionEnums::PREVTABCONTROL:
		ret = DoActionPrevTabControl();
		break;
	case ActionEnums::SHOWGROUPS:
		ret = DoActionShowGroups();
		break;
	case ActionEnums::NEWCLIP:
		ret = DoActionNewClip();
		break;
	case ActionEnums::EDITCLIP:
		ret = DoActionEditClip();
		break;
	case ActionEnums::MODIFIER_ACTVE_SELECTIONUP:
		ret = DoModifierActiveActionSelectionUp();
		break;
	case ActionEnums::MODIFIER_ACTVE_SELECTIONDOWN:
		ret = DoModifierActiveActionSelectionDown();
		break;
	case ActionEnums::MODIFIER_ACTVE_MOVEFIRST:
		ret = DoModifierActiveActionMoveFirst();
		break;
	case ActionEnums::MODIFIER_ACTVE_MOVELAST:
		ret = DoModifierActiveActionMoveLast();
		break;
	case ActionEnums::CANCELFILTER:
		ret = DoActionCancelFilter();
		break;
	case ActionEnums::HOMELIST:
		ret = DoActionHomeList();
		break;
	case ActionEnums::BACKGRROUP:
		ret = DoActionBackGroup();
		break;
	case ActionEnums::TOGGLESHOWPERSISTANT:
		ret = DoActionToggleShowPersistant();
		break;
	case ActionEnums::PASTE_SELECTED:
		ret = DoActionPasteSelected();
		break;
	case ActionEnums::DELETE_SELECTED:
		ret = DoActionDeleteSelected();
		break;
	case ActionEnums::CLIP_PROPERTIES:
		ret = DoActionClipProperties();
		break;
	case ActionEnums::PASTE_SELECTED_PLAIN_TEXT:
		ret = DoActionPasteSelectedPlainText();
		break;
	case ActionEnums::MOVE_CLIP_TO_GROUP:
		ret = DoActionMoveClipToGroup();
		break;
	case ActionEnums::ELEVATE_PRIVlEGES:
		ret = DoActionElevatePrivleges();
		break;
	case ActionEnums::SHOW_IN_TASKBAR:
		ret = DoShowInTaskBar();
		break;
	case ActionEnums::COMPARE_SELECTED_CLIPS:
		ret = DoClipCompare();
		break;
	case ActionEnums::SELECT_LEFT_SIDE_COMPARE:
		ret = DoSelectLeftSideCompare();
		break;
	case ActionEnums::SELECT_RIGHT_SITE_AND_DO_COMPARE:
		ret = DoSelectRightSideAndDoCompare();
		break;
	case ActionEnums::EXPORT_TO_TEXT_FILE:
		ret = DoExportToTextFile();
		break;
	case ActionEnums::EXPORT_TO_GOOGLE_TRANSLATE:
		ret = DoExportToGoogleTranslate();
		break;
	case ActionEnums::EXPORT_TO_BITMAP_FILE:
		ret = DoExportToBitMapFile();
		break;
	case ActionEnums::SAVE_CURRENT_CLIPBOARD:
		ret = DoSaveCurrentClipboard();
		break;
	case ActionEnums::MOVE_CLIP_DOWN:
		ret = DoMoveClip(false);
		break;
	case ActionEnums::MOVE_CLIP_UP:
		ret = DoMoveClip(true);
		break;
	case ActionEnums::MOVE_CLIP_TOP:
		ret = DoMoveClip(true, true);
		break;
	case ActionEnums::MOVE_CLIP_LAST:
		ret = DoMoveClip(false, true);
		break;
	case ActionEnums::FILTER_ON_SELECTED_CLIP:
		ret = DoFilterOnSelectedClip();
		break;
	case ActionEnums::PASTE_UPPER_CASE:
		ret = DoPasteUpperCase();
		break;
	case ActionEnums::PASTE_LOWER_CASE:
		ret = DoPasteLowerCase();
		break;
	case ActionEnums::PASTE_CAPITALiZE:
		ret = DoPasteCapitalize();
		break;
	case ActionEnums::PASTE_SENTENCE_CASE:
		ret = DoPasteSentenceCase();
		break;
	case ActionEnums::INVERT_CASE:
		ret = DoInvertCase();
		break;
	case ActionEnums::PASTE_REMOVE_LINE_FEEDS:
		ret = DoPasteRemoveLineFeeds();
		break;
	case ActionEnums::PASTE_ADD_ONE_LINE_FEED:
		ret = DoPastePlusAddLineFeed();
		break;
	case ActionEnums::PASTE_ADD_TWO_LINE_FEEDS:
		ret = DoPasteAddTwoLineFeeds();
		break;
	case ActionEnums::PASTE_TYPOGLYCEMIA:
		ret = DoPasteTypoglycemia();
		break;
	case ActionEnums::PASTE_ADD_CURRENT_TIME:
		ret = DoPasteAddCurrentTime();
		break;
	case ActionEnums::SEND_TO_FRIEND_1:
		ret = SendToFriendbyPos(0, _T(""));
		break;
	case ActionEnums::SEND_TO_FRIEND_2:
		ret = SendToFriendbyPos(1, _T(""));
		break;
	case ActionEnums::SEND_TO_FRIEND_3:
		ret = SendToFriendbyPos(2, _T(""));
		break;
	case ActionEnums::SEND_TO_FRIEND_4:
		ret = SendToFriendbyPos(3, _T(""));
		break;
	case ActionEnums::SEND_TO_FRIEND_5:
		ret = SendToFriendbyPos(4, _T(""));
		break;
	case ActionEnums::SEND_TO_FRIEND_6:
		ret = SendToFriendbyPos(5, _T(""));
		break;
	case ActionEnums::SEND_TO_FRIEND_7:
		ret = SendToFriendbyPos(6, _T(""));
		break;
	case ActionEnums::SEND_TO_FRIEND_8:
		ret = SendToFriendbyPos(7, _T(""));
		break;
	case ActionEnums::SEND_TO_FRIEND_9:
		ret = SendToFriendbyPos(8, _T(""));
		break;
	case ActionEnums::SEND_TO_FRIEND_10:
		ret = SendToFriendbyPos(9, _T(""));
		break;
	case ActionEnums::SEND_TO_FRIEND_11:
		ret = SendToFriendbyPos(10, _T(""));
		break;
	case ActionEnums::SEND_TO_FRIEND_12:
		ret = SendToFriendbyPos(11, _T(""));
		break;
	case ActionEnums::SEND_TO_FRIEND_13:
		ret = SendToFriendbyPos(12, _T(""));
		break;
	case ActionEnums::SEND_TO_FRIEND_14:
		ret = SendToFriendbyPos(13, _T(""));
		break;
	case ActionEnums::SEND_TO_FRIEND_15:
		ret = SendToFriendbyPos(14, _T(""));
		break;
	case ActionEnums::PASTE_POSITION_1:
		ret = OpenIndex(0);
		break;
	case ActionEnums::PASTE_POSITION_2:
		ret = OpenIndex(1);
		break;
	case ActionEnums::PASTE_POSITION_3:
		ret = OpenIndex(2);
		break;
	case ActionEnums::PASTE_POSITION_4:
		ret = OpenIndex(3);
		break;
	case ActionEnums::PASTE_POSITION_5:
		ret = OpenIndex(4);
		break;
	case ActionEnums::PASTE_POSITION_6:
		ret = OpenIndex(5);
		break;
	case ActionEnums::PASTE_POSITION_7:
		ret = OpenIndex(6);
		break;
	case ActionEnums::PASTE_POSITION_8:
		ret = OpenIndex(7);
		break;
	case ActionEnums::PASTE_POSITION_9:
		ret = OpenIndex(8);
		break;
	case ActionEnums::PASTE_POSITION_10:
		ret = OpenIndex(9);
		break;
	case ActionEnums::PASTE_POSITION_1_PLAIN_TEXT:
		ret = OpenIndex(0, true);
		break;
	case ActionEnums::PASTE_POSITION_2_PLAIN_TEXT:
		ret = OpenIndex(1, true);
		break;
	case ActionEnums::PASTE_POSITION_3_PLAIN_TEXT:
		ret = OpenIndex(2, true);
		break;
	case ActionEnums::PASTE_POSITION_4_PLAIN_TEXT:
		ret = OpenIndex(3, true);
		break;
	case ActionEnums::PASTE_POSITION_5_PLAIN_TEXT:
		ret = OpenIndex(4, true);
		break;
	case ActionEnums::PASTE_POSITION_6_PLAIN_TEXT:
		ret = OpenIndex(5, true);
		break;
	case ActionEnums::PASTE_POSITION_7_PLAIN_TEXT:
		ret = OpenIndex(6, true);
		break;
	case ActionEnums::PASTE_POSITION_8_PLAIN_TEXT:
		ret = OpenIndex(7, true);
		break;
	case ActionEnums::PASTE_POSITION_9_PLAIN_TEXT:
		ret = OpenIndex(8, true);
		break;
	case ActionEnums::PASTE_POSITION_10_PLAIN_TEXT:
		ret = OpenIndex(9, true);
		break;
	case ActionEnums::CONFIG_SHOW_FIRST_TEN_TEXT:
		ret = OnShowFirstTenText();
		break;
	case ActionEnums::CONFIG_SHOW_CLIP_WAS_PASTED:
		ret = OnShowClipWasPasted();
		break;
	case ActionEnums::TOGGLE_LAST_GROUP_TOGGLE:
		ret = OnToggleLastGroupToggle();
		break;
	case ActionEnums::MAKE_TOP_STICKY:
		ret = OnMakeTopSticky(false);
		break;
	case ActionEnums::MAKE_LAST_STICKY:
		ret = OnMakeLastSticky();
		break;
	case ActionEnums::REMOVE_STICKY:
		ret = OnRemoveStickySetting();
		break;
	case ActionEnums::GLOBAl_HOTKEYS:
		ret = OnGlobalHotkyes();
		break;
	case ActionEnums::DELETE_CLIP_DATA:
		ret = OnDeleteClipData();
		break;
	case ActionEnums::IMPORT_CLIP:
		ret = OnImportClip();
		break;
	case ActionEnums::REPLACE_TOP_STICKY_CLIP:
		ret = DoActionReplaceTopStickyClip();
		break;
	case ActionEnums::PROMPT_SEND_TO_FRIEND:
		ret = DoActionPromptSendToFriend();
		break;
	case ActionEnums::SAVE_CF_HDROP_FIlE_DATA:
		ret = DoActionSaveCF_HDROP_FileData();
		break;
	case ActionEnums::TOGGLE_CLIPBOARD_CONNECTION:
		ret = DoActionToggleClipboardConnection();
		break;
	case ActionEnums::MOVE_SELECTION_UP:
		ret = DoActionMoveSelectionUp();
		break;
	case ActionEnums::MOVE_SELECTION_DOWN:
		ret = DoActionMoveSelectionDown();
		break;
	case ActionEnums::TOGGLE_DESCRIPTION_WORD_WRAP:
		ret = DoActionToggleDescriptionWordWrap();
		break;
	case ActionEnums::APPLY_LAST_SEARCH:
		ret = DoActionApplyLastSearch();
		break;
	case ActionEnums::TOGGLE_SEARCH_METHOD:
		ret = DoActionToggleSearchMethod();
		break;
	case ActionEnums::PASTE_DONT_MOVE_CLIP:
		ret = DoActionPasteDontMoveClip();
		break;
	case ActionEnums::PASTE_TRIM_WHITE_SPACE:
		ret = DoActionPasteTrimWhiteSpace();
		break;
	case ActionEnums::PASTE_POSIXIFY_PATHS:
		ret = DoActionPastePosixifyPaths();
		break;
	case ActionEnums::TRANSPARENCY_NONE:
		SetTransparency(0);
		break;
	case ActionEnums::TRANSPARENCY_5:
		SetTransparency(5);
		break;
	case ActionEnums::TRANSPARENCY_10:
		SetTransparency(10);
		break;
	case ActionEnums::TRANSPARENCY_15:
		SetTransparency(15);
		break;
	case ActionEnums::TRANSPARENCY_20:
		SetTransparency(20);
		break;
	case ActionEnums::TRANSPARENCY_25:
		SetTransparency(25);
		break;
	case ActionEnums::TRANSPARENCY_30:
		SetTransparency(30);
		break;
	case ActionEnums::TRANSPARENCY_35:
		SetTransparency(35);
		break;
	case ActionEnums::TRANSPARENCY_40:
		SetTransparency(40);
		break;
	case ActionEnums::TRANSPARENCY_TOGGLE:
		DoActionToggleTransparency();
		break;
	case ActionEnums::TRANSPARENCY_INCREASE:
		DoActionIncreaseTransparency();
		break;
	case ActionEnums::TRANSPARENCY_DECREASE:
		DoActionDecreaseTransparency();
		break;
	case ActionEnums::EMAILTO_BODY:
		DoActionEmailTo();
		break;
	case ActionEnums::GMAIL:
		DoActionGmail();
		break;
	case ActionEnums::EMAILTO_ATTACH_EXPORT:
		DoActionEmailToAttachExport();
		break;
	case ActionEnums::EMAILTO_ATTACH_CONTENT:
		DoActionEmailToAttachContent();
		break;
	case ActionEnums::SLUGIFY:
		DoActionSlugify();
		break;
	case ActionEnums::COPY_SELECTION:
		ret = DoCopySelection();
		break;
	case ActionEnums::REFRESH_LIST:
		ret = DoRefreshList();
		break;
	case ActionEnums::DELETE_ALL_NON_USED_CLIPS:
		ret = DoDeleteAllNonUsedClips();
		break;
	case ActionEnums::SET_DRAG_FILE_NAME:
		ret = DoSetDragFileName();
		break;
	case ActionEnums::PASTE_CAMEL_CASE:
		ret = DoPasteCamelCase();
		break;
	case ActionEnums::PASTE_MULTI_IMAGE_HORIZONTAL:
		ret = DoPasteImagesHorz();
		break;
	case ActionEnums::PASTE_MULTI_IMAGE_VERTICAL:
		ret = DoPasteImagesVert();
		break;
	case ActionEnums::ASCII_TEXT_ONLY:
		ret = DoPasteAsciiOnly();
		break;
	case ActionEnums::EXPORT_TO_WEB_SEARCH:
		ret = DoExportToWebSearch();
		break;
	case ActionEnums::GENERATE_GUID:
		ret = DoActionGenerateGuid();
		break;
	case ActionEnums::PASTE_AS_IMAGE:
		ret = DoPasteAsImage();
		break;
	case ActionEnums::SHOW_STARRED_CLIPS:
		OnMenuShowStarredClips();
		ret = true;
		break;
	}

	return ret;
}

bool CQPasteWnd::DoSetDragFileName()
{
	m_bHideWnd = false;

	CGroupName Name;

	CDimWnd dimmer(this);

	INT_PTR nRet = Name.DoModal();

	if (nRet == IDOK)
	{
		CString csName = Name.m_csName;
		CGetSetOptions::SetTempDragFileName(csName);
	}

	m_bHideWnd = true;

	return true;
}

bool CQPasteWnd::DoActionPasteDontMoveClip()
{
	CSpecialPasteOptions pasteOptions;
	pasteOptions.m_updateClipOrder = false;
	OpenSelection(pasteOptions);

	return true;
}

bool CQPasteWnd::DoActionPasteTrimWhiteSpace()
{
	CSpecialPasteOptions pasteOptions;
	pasteOptions.m_trimWhiteSpace = true;
	OpenSelection(pasteOptions);

	return true;
}

bool CQPasteWnd::DoActionPastePosixifyPaths()
{
	CSpecialPasteOptions pasteOptions;
	pasteOptions.m_PosixifyPaths = true;
	OpenSelection(pasteOptions);

	return true;
}

bool CQPasteWnd::DoActionToggleSearchMethod()
{
	if (CGetSetOptions::GetRegExTextSearch())
	{
		//if regex go back to wildcard
		CGetSetOptions::SetSimpleTextSearch(FALSE);
		CGetSetOptions::SetRegExTextSearch(FALSE);
	}
	else if (CGetSetOptions::GetSimpleTextSearch())
	{
		//if contains search go to regex
		CGetSetOptions::SetSimpleTextSearch(FALSE);
		CGetSetOptions::SetRegExTextSearch(TRUE);
	}
	else
	{
		//if wildcard to to contains
		CGetSetOptions::SetSimpleTextSearch(TRUE);
		CGetSetOptions::SetRegExTextSearch(FALSE);
	}
	return true;
}

bool CQPasteWnd::DoActionApplyLastSearch()
{
	return m_search.ApplyLastSearch();
}

bool CQPasteWnd::DoActionToggleDescriptionWordWrap()
{
	if (m_lstHeader.IsToolTipWindowVisible() == FALSE)
		return false;

	bool ret = m_lstHeader.ToggleToolTipWordWrap();
	return (ret == true);
}

bool CQPasteWnd::DoActionShowDescription()
{
	bool ret = false;

	m_actions.m_handleRepeatKeys = true;

	CString csText;
	m_search.GetWindowText(csText);
	if (csText != _T(""))
	{
		m_search.AddToSearchHistory();
	}

	if (m_lstHeader.IsToolTipWindowVisible() == false)
	{
		ret = m_lstHeader.ShowFullDescription(false, false);
	}
	else
	{
		if (csText != _T(""))
		{
			m_lstHeader.DoToolTipSearch();
			ret = true;
		}
		else
		{
			m_lstHeader.HideToolTip();
			ret = true;
		}
	}

	return (ret == true);
}

bool CQPasteWnd::DoActionNextDescription()
{
	if (m_lstHeader.IsToolTipWindowVisible() == FALSE)
		return false;

	if (CGetSetOptions::m_bAllwaysShowDescription)
		return false;

	m_actions.m_handleRepeatKeys = true;

	ARRAY Indexes;
	m_lstHeader.GetSelectionIndexes(Indexes);

	long caret = m_lstHeader.GetCaret();

	if (Indexes.GetCount() > 1)
	{
		for (int i = 0; i < Indexes.GetCount(); i++)
		{
			int index = Indexes[i];
			if (index == caret)
			{
				if (i < Indexes.GetCount() - 1)
				{
					caret = Indexes[i + 1];
					break;
				}
				else
				{
					caret = Indexes[0];
				}
			}
		}

		m_lstHeader.SetCaret(caret);
	}
	else
	{
		caret++;
		m_lstHeader.SetListPos(caret);
	}

	m_lstHeader.ShowFullDescription(false, true);

	return true;
}

bool CQPasteWnd::DoActionPrevDescription()
{
	if (m_lstHeader.IsToolTipWindowVisible() == FALSE)
		return false;

	if (CGetSetOptions::m_bAllwaysShowDescription)
		return false;

	m_actions.m_handleRepeatKeys = true;

	ARRAY Indexes;
	m_lstHeader.GetSelectionIndexes(Indexes);

	long caret = m_lstHeader.GetCaret();

	if (Indexes.GetCount() > 1)
	{
		for (int i = ((int)Indexes.GetCount()) - 1; i >= 0; i--)
		{
			int index = Indexes[i];
			if (index == caret)
			{
				if (i > 0)
				{
					caret = Indexes[i - 1];
					break;
				}
				else
				{
					caret = Indexes[((int)Indexes.GetCount()) - 1];
				}
			}
		}

		m_lstHeader.SetCaret(caret);
	}
	else
	{
		caret--;
		m_lstHeader.SetListPos(caret);
	}

	m_lstHeader.ShowFullDescription(false, true);

	return true;
}

bool CQPasteWnd::DoActionShowMenu()
{
	ShowRightClickMenu();
	return true;
}

bool CQPasteWnd::DoActionShowSystemMenu()
{
	OnSystemButton();
	return true;
}

bool CQPasteWnd::DoActionNewGroup()
{
	NewGroup(false, theApp.GetValidGroupID());

	return true;
}

bool CQPasteWnd::DoActionNewGroupSelection()
{
	NewGroup(true, theApp.GetValidGroupID());

	return true;
}

bool CQPasteWnd::DoActionToggleFileLogging()
{
	if (CGetSetOptions::m_bEnableDebugLogging)
	{
		Log(_T("turning file logging OFF"));
	}

	CGetSetOptions::m_bEnableDebugLogging = !CGetSetOptions::m_bEnableDebugLogging;

	if (CGetSetOptions::m_bEnableDebugLogging)
	{
		Log(_T("turning file logging ON"));
	}

	return true;
}

bool CQPasteWnd::DoActionToggleOutputDebugString()
{
	if (CGetSetOptions::m_bEnableDebugLogging)
	{
		Log(_T("turning DebugString logging OFF"));
	}

	CGetSetOptions::m_outputDebugStringLogging = !CGetSetOptions::m_outputDebugStringLogging;

	if (CGetSetOptions::m_bEnableDebugLogging)
	{
		Log(_T("turning DebugString logging ON"));
	}

	return true;
}

bool CQPasteWnd::DoActionForceCloseWindow()
{
	Log(_T("Force closing window from hot keys"));
	HideQPasteWindow(true);

	return true;
}

bool CQPasteWnd::DoActionCloseWindow()
{
	bool ret = false;
	if (m_bModifersMoveActive)
	{
		Log(_T("Escape key hit setting modifers to NOT active"));
		m_bModifersMoveActive = false;
		ret = true;
	}
	else
	{
		Log(_T("close 1"));

		if (m_lstHeader.IsToolTipShowPersistant() == false &&
			m_lstHeader.IsToolTipWindowVisible())
		{
			m_lstHeader.HidePopup(true);
			Log(_T("close 2"));
			ret = true;
		}
		else if (m_strSQLSearch.IsEmpty() == FALSE)
		{
			OnCancelFilter(0, 0);
			Log(_T("close 3"));
			ret = true;
		}
		else
		{
			if (CGetSetOptions::GetShowPersistent() && this->GetMinimized() == false)
			{
				MinMaxWindow(FORCE_MIN);
				theApp.m_activeWnd.ReleaseFocus();

				Log(_T("close 4"));

				ret = true;
			}
			else
			{
				if (m_GroupTree.IsWindowVisible() == FALSE)
				{
					HideQPasteWindow(true);
					ret = true;
					Log(_T("close 5"));
				}
			}
		}
	}

	Log(_T("close 6"));

	return ret;
}

bool CQPasteWnd::DoActionNextTabControl()
{
	BOOL bPrev = FALSE;

	CWnd* pFocus = GetFocus();
	if (pFocus)
	{
		CWnd* pNextWnd = GetNextDlgTabItem(pFocus, bPrev);
		if (pNextWnd)
		{
			pNextWnd->SetFocus();
		}
	}
	return true;
}

bool CQPasteWnd::DoActionPrevTabControl()
{
	BOOL bPrev = TRUE;

	CWnd* pFocus = GetFocus();
	if (pFocus)
	{
		CWnd* pNextWnd = GetNextDlgTabItem(pFocus, bPrev);
		if (pNextWnd)
		{
			pNextWnd->SetFocus();
		}
	}
	return true;
}

bool CQPasteWnd::DoActionShowGroups()
{
	OnShowGroupsTop();

	return true;
}

bool CQPasteWnd::DoActionNewClip()
{
	CClipIDs IDs;
	IDs.Add(-1);
	theApp.EditItems(IDs, true, true);

	return true;
}

bool CQPasteWnd::DoActionEditClip()
{
	if (m_lstHeader.GetSelectedCount() == 0)
	{
		return false;
	}

	CClipIDs IDs;
	if (!m_lstHeader.GetSelectionItemData(IDs, true))
		return false;

	bool textOnly = false;
	if (GetKeyState(VK_SHIFT) & 0x8000)
	{
		textOnly = true;
	}

	theApp.EditItems(IDs, true, textOnly);

	return true;
}

bool CQPasteWnd::DoActionMoveSelectionUp()
{
	MoveSelection(false, false);
	m_actions.m_handleRepeatKeys = true;
	return true;
}

bool CQPasteWnd::DoActionMoveSelectionDown()
{
	MoveSelection(true, false);
	m_actions.m_handleRepeatKeys = true;
	return true;
}

bool CQPasteWnd::DoModifierActiveActionSelectionUp()
{
	if (m_bModifersMoveActive)
	{
		MoveSelection(false, true);
		m_modifierKeyActions.m_handleRepeatKeys = true;
		return true;
	}

	return false;
}

bool CQPasteWnd::DoModifierActiveActionSelectionDown()
{
	if (m_bModifersMoveActive)
	{
		MoveSelection(true, true);
		m_modifierKeyActions.m_handleRepeatKeys = true;
		return true;
	}

	return false;
}

bool CQPasteWnd::DoModifierActiveActionMoveFirst()
{
	if (m_bModifersMoveActive)
	{
		m_lstHeader.SetListPos(0);
		return true;
	}

	return false;
}

bool CQPasteWnd::DoModifierActiveActionMoveLast()
{
	if (m_bModifersMoveActive)
	{
		if (m_lstHeader.GetItemCount() > 0)
		{
			m_lstHeader.SetListPos(m_lstHeader.GetItemCount() - 1);
		}
		return true;
	}

	return false;
}

bool CQPasteWnd::DoActionCancelFilter()
{
	m_bShowStarredClips = false;
	ApplyTypeFilter();

	FillList();

	m_bHandleSearchTextChange = false;
	m_search.SetWindowText(_T(""));
	m_bHandleSearchTextChange = true;

	MoveControls();

	m_lstHeader.SetFocus();

	return true;
}

bool CQPasteWnd::DoActionHomeList()
{
	if (::GetFocus() == m_lstHeader.GetSafeHwnd())
	{
		theApp.EnterGroupID(-1); // History
		return true;
	}

	return false;
}

bool CQPasteWnd::DoActionBackGroup()
{
	if (::GetFocus() == m_lstHeader.GetSafeHwnd())
	{
		theApp.EnterGroupID(theApp.m_GroupParentID);
		return true;
	}

	return false;
}

bool CQPasteWnd::DoActionToggleShowPersistant()
{
	if (m_lstHeader.IsToolTipWindowVisible())
	{
		m_lstHeader.ToggleToolTipShowPersistant();
	}
	else
	{
		theApp.ShowPersistent(!CGetSetOptions::m_bShowPersistent);
		if (CGetSetOptions::m_bShowPersistent)
		{
			::SetWindowPos(m_hWnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE | SWP_SHOWWINDOW);
		}

		MoveControls();

		UpdateStatus();
	}
	return true;
}

bool CQPasteWnd::DoActionPasteSelected()
{
	CSpecialPasteOptions pasteOptions;
	OpenSelection(pasteOptions);
	return true;
}

bool CQPasteWnd::DoActionDeleteSelected()
{
	if (::GetFocus() == m_lstHeader.GetSafeHwnd())
	{
		m_actions.m_handleRepeatKeys = true;
		DeleteSelectedRows();
		return true;
	}

	return false;
}

bool CQPasteWnd::DoActionClipProperties()
{
	bool ret = false;

	if (::GetFocus() == m_lstHeader.GetSafeHwnd())
	{
		m_bHideWnd = false;

		int id = 0;
		if (!m_lstHeader.GetFirstSelectionItemData(id))
		{
			return ret;
		}
		POSITION selected = m_lstHeader.GetFirstSelectedItemPosition();
		if (!selected)
		{
			return ret;
		}
		int row = m_lstHeader.GetNextSelectedItem(selected);

		m_lstHeader.RemoveAllSelection();
		m_lstHeader.SetSelection(row);

		ret = ShowProperties(id);

	}

	return false;
}

bool CQPasteWnd::ShowProperties(int id)
{
	if (id < 0)
	{
		return false;
	}

	m_bHideWnd = false;

	CDimWnd dimmer(this);

	CCopyProperties props(id, this);
	INT_PTR doModalRet = props.DoModal();

	if (doModalRet == IDOK)
	{
		RemoveFromImageRtfCache(-1, id);
		m_extraDataThread.FireLoadAccelerators();
		if (props.m_lGroupChangedTo >= 0)
		{
			CSpecialPasteOptions pasteOptions;
			OpenID(props.m_lGroupChangedTo, pasteOptions);
		}
		else
		{
			ARRAY ids;
			ids.Add(id);
			FillList(m_strSearch, &ids, id);
		}

		m_lstHeader.SetFocus();
	}

	m_bHideWnd = true;
	return true;
}

bool CQPasteWnd::DoActionPasteSelectedPlainText()
{
	CSpecialPasteOptions pasteOptions;
	pasteOptions.m_pasteAsPlainText = true;
	OpenSelection(pasteOptions);
	return true;
}

bool CQPasteWnd::DoActionMoveClipToGroup()
{
	if (::GetFocus() == m_lstHeader.GetSafeHwnd())
	{
		m_bHideWnd = false;

		CDimWnd dimmer(this);

		CMoveToGroupDlg dlg;

		INT_PTR nRet = dlg.DoModal();
		if (nRet == IDOK)
		{
			int nGroup = dlg.GetSelectedGroup();

			Log(StrF(_T("Move to Group, GroupId: %d"), nGroup));

			if (nGroup >= -1)
			{
				CClipIDs IDs;
				if (!m_lstHeader.GetSelectionItemData(IDs, true))
					return true;

				IDs.MoveTo(nGroup);
				FillList(m_strSearch, &IDs);
			}
		}

		m_bHideWnd = true;
		return true;
	}

	return false;
}

bool CQPasteWnd::DoActionElevatePrivleges()
{
	CGetSetOptions::SetPasteAsAdmin(!CGetSetOptions::GetPasteAsAdmin());

	return true;
}

bool CQPasteWnd::DoShowInTaskBar()
{
	CGetSetOptions::SetShowInTaskBar(!CGetSetOptions::GetShowInTaskBar());

	theApp.RefreshShowInTaskBar();

	return true;
}

bool CQPasteWnd::DoClipCompare()
{
	ARRAY IDs;
	if (!m_lstHeader.GetSelectionItemData(IDs, true))
	{
		m_lstHeader.RefreshVisibleRows();
		return false;
	}

	if (IDs.GetCount() > 1)
	{
		if (!CGetSetOptions::m_bShowPersistent)
		{
			HideQPasteWindow(false, false);
		}
		else if (CGetSetOptions::GetAutoHide())
		{
			MinMaxWindow(FORCE_MIN);
		}

		CClipCompare compare;
		compare.Compare(IDs[0], IDs[1]);

		return true;
	}
	else
	{
		Log(StrF(_T("DoClipCompare, at least 2 clips need to be selected, count: %d"), IDs.GetCount()));
	}

	return false;
}

bool CQPasteWnd::DoSelectLeftSideCompare()
{
	int id = 0;
	if (m_lstHeader.GetFirstSelectionItemData(id))
	{
		m_leftSelectedCompareId = id;

		return true;
	}
	else
	{
		Log(StrF(_T("DoSelectLeftSideCompare, no selected clip, not assigning left side")));
	}

	return false;
}

bool CQPasteWnd::DoSelectRightSideAndDoCompare()
{
	if (m_leftSelectedCompareId > 0)
	{
		int rightId = 0;
		if (m_lstHeader.GetFirstSelectionItemData(rightId))
		{
			if (!CGetSetOptions::m_bShowPersistent)
			{
				HideQPasteWindow(false, false);
			}
			else if (CGetSetOptions::GetAutoHide())
			{
				MinMaxWindow(FORCE_MIN);
			}

			CClipCompare compare;
			compare.Compare(m_leftSelectedCompareId, rightId);

			return true;
		}
		else
		{
			Log(StrF(_T("DoSelectRightSideAndDoCompare, no selected clips")));
		}
	}
	else
	{
		Log(StrF(_T("DoSelectRightSideAndDoCompare, no left side selected, select left side first")));
	}

	return false;
}

bool CQPasteWnd::DoExportToTextFile()
{
	bool ret = false;

	CClipIDs IDs;
	INT_PTR lCount = m_lstHeader.GetSelectedCount();
	if (lCount <= 0)
	{
		return ret;
	}

	if (!m_lstHeader.GetSelectionItemData(IDs, true))
	{
		m_lstHeader.RefreshVisibleRows();
		return ret;
	}
	lCount = IDs.GetSize();
	if (lCount <= 0)
	{
		return ret;
	}

	OPENFILENAME ofn;
	TCHAR szFile[400];
	TCHAR szDir[400];

	memset(&szFile, 0, sizeof(szFile));
	memset(szDir, 0, sizeof(szDir));
	memset(&ofn, 0, sizeof(ofn));

	CString csInitialDir = CGetSetOptions::GetLastImportDir();
	STRCPY(szDir, csInitialDir);

	ofn.lStructSize = sizeof(OPENFILENAME);
	ofn.hwndOwner = m_hWnd;
	ofn.lpstrFile = szFile;
	ofn.nMaxFile = sizeof(szFile);
	ofn.lpstrFilter = _T("Exported Ditto Clips (.txt)\0*.txt\0\0");
	ofn.nFilterIndex = 1;
	ofn.lpstrFileTitle = NULL;
	ofn.nMaxFileTitle = 0;
	ofn.lpstrInitialDir = szDir;
	ofn.lpstrDefExt = _T("txt");
	ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;

	m_bHideWnd = false;

	if (GetSaveFileName(&ofn))
	{
		using namespace nsPath;
		CString startingFilePath = ofn.lpstrFile;
		CPath path(ofn.lpstrFile);
		CString csPath = path.GetPath();
		CString csExt = path.GetExtension();
		path.RemoveExtension();
		CString csFileName = path.GetName();

		CGetSetOptions::SetLastExportDir(csPath);
		int lastFileCheckId = 1;

		for (int i = 0; i < IDs.GetCount(); i++)
		{
			int id = IDs[i];

			CClip clip;
			if (clip.LoadFormats(id, true))
			{
				CString savePath = startingFilePath;
				if (IDs.GetCount() > 1 ||
					FileExists(startingFilePath))
				{
					savePath = _T("");

					for (int y = lastFileCheckId; y < 1000000; y++)
					{
						CString testFilePath;
						testFilePath.Format(_T("%s%s_%d.%s"), csPath, csFileName, y, csExt);
						if (FileExists(testFilePath) == FALSE)
						{
							savePath = testFilePath;
							lastFileCheckId = y + 1;
							break;
						}
					}
				}

				if (savePath != _T(""))
				{
					clip.WriteTextToFile(savePath, true, true, false);

					ret = true;
				}
				else
				{
					Log(StrF(_T("Failed to find a valid file name for starting path: %s"), startingFilePath));
				}
			}
		}
	}

	m_bHideWnd = true;

	return ret;
}

bool CQPasteWnd::DoExportToGoogleTranslate()
{
	bool ret = false;

	int firstSelectedId = 0;
	const bool hasFirstSelectedId = m_lstHeader.GetFirstSelectionItemData(firstSelectedId);
	if (hasFirstSelectedId)
	{
		int id = firstSelectedId;
		CClip clip;
		if (clip.LoadMainTable(id))
		{
			if (clip.LoadFormats(id, true))
			{
				CString clipText = clip.GetUnicodeTextFormat();
				if (clipText == _T(""))
				{
					CStringA aText = clip.GetCFTextTextFormat();
					if (aText != _T(""))
					{
						clipText = CTextConvert::AnsiToUnicode(aText);
					}
				}

				if (clipText != _T(""))
				{
					CString clipTextUrlEncoded = InternetEncode(clipText);

					CString url;
					url.Format(CGetSetOptions::GetTranslateUrl(), clipTextUrlEncoded);

					if (!CGetSetOptions::m_bShowPersistent)
					{
						HideQPasteWindow(false, false);
					}
					else if (CGetSetOptions::GetAutoHide())
					{
						MinMaxWindow(FORCE_MIN);
					}

					CHyperLink::GotoURL(url, SW_SHOW);

					ret = true;
				}
			}
		}
	}

	return true;
}

bool CQPasteWnd::DoExportToWebSearch()
{
	bool ret = false;

	int firstSelectedId = 0;
	const bool hasFirstSelectedId = m_lstHeader.GetFirstSelectionItemData(firstSelectedId);
	if (hasFirstSelectedId)
	{
		int id = firstSelectedId;
		CClip clip;
		if (clip.LoadMainTable(id))
		{
			if (clip.LoadFormats(id, true))
			{
				CString clipText = clip.GetUnicodeTextFormat();
				if (clipText == _T(""))
				{
					CStringA aText = clip.GetCFTextTextFormat();
					if (aText != _T(""))
					{
						clipText = CTextConvert::AnsiToUnicode(aText);
					}
				}

				if (clipText != _T(""))
				{
					CString clipTextUrlEncoded = InternetEncode(clipText);

					CString url;

					url.Format(CGetSetOptions::GetWebSearchUrl(), clipTextUrlEncoded);

					if (!CGetSetOptions::m_bShowPersistent)
					{
						HideQPasteWindow(false, false);
					}
					else if (CGetSetOptions::GetAutoHide())
					{
						MinMaxWindow(FORCE_MIN);
					}

					CHyperLink::GotoURL(url, SW_SHOW);

					ret = true;
				}
			}
		}
	}

	return true;
}

bool CQPasteWnd::DoActionGenerateGuid()
{
	if (::GetFocus() == m_lstHeader.GetSafeHwnd())
	{
		CSpecialPasteOptions pasteOptions;
		pasteOptions.m_pasteGuid = true;
		OpenSelection(pasteOptions);
		return true;
	}

	return false;
}

bool CQPasteWnd::DoPasteAsImage()
{
	if (::GetFocus() == m_lstHeader.GetSafeHwnd())
	{
		CSpecialPasteOptions pasteOptions;
		pasteOptions.m_pasteAsImage = true;
		OpenSelection(pasteOptions);
		return true;
	}

	return false;
}

bool CQPasteWnd::DoSaveCurrentClipboard()
{
	theApp.m_pMainFrame->PostMessage(WM_SAVE_CLIPBOARD, 0, 0);

	return true;
}

int CQPasteWnd::OrderGroupId() const
{
	return m_bShowStarredClips ? -1 : theApp.m_GroupID;
}

void CQPasteWnd::SortCachedClips(ARRAY& ids, bool reload)
{
	// A partial virtual-list cache cannot be sorted safely by row. Reload from
	// the database and restore selection by clip ID for every order change.
	UNREFERENCED_PARAMETER(reload);
	CString search;
	m_search.GetWindowText(search);
	FillList(search, &ids);
}

bool CQPasteWnd::DoMoveClip(bool up, bool toEdge)
{
	ARRAY ids;
	if (!m_lstHeader.GetSelectionItemData(ids, true))
	{
		m_lstHeader.RefreshVisibleRows();
		return true;
	}
	if (ids.GetCount() == 0)
		return true;

	m_actions.m_handleRepeatKeys = !toEdge;
	CListQueryContext query;
	{
		ATL::CCritSecLock csLock(m_CritSection.m_sect);
		query = m_query;
	}
	if (!query.active)
		return true;

	if (!toEdge)
	{
		if (CClip::MoveSelection(ids, query.parentId, query.filter, up))
			SortCachedClips(ids, true);
		return true;
	}

	bool moved = false;
	bool renumbered = false;
	int previousId = -1;
	const bool forward = !up;
	for (INT_PTR i = 0; i < ids.GetCount(); ++i)
	{
		const int index = forward ? static_cast<int>(i) : static_cast<int>(ids.GetCount() - 1 - i);
		const int id = ids[index];
		CClip clip;
		if (clip.LoadMainTable(id) &&
			clip.MoveInList(query.parentId, std::wstring(query.filter), up, true, previousId, renumbered))
			moved = true;
		previousId = id;
	}
	if (moved)
		SortCachedClips(ids, renumbered);
	return true;
}

bool CQPasteWnd::DoFilterOnSelectedClip()
{
	bool ret = false;
	int id = 0;
	if (m_lstHeader.GetFirstSelectionItemData(id))
	{

		ATL::CCritSecLock csLock(m_CritSection.m_sect);
		std::vector<CMainTable>::iterator iter = m_listItems.begin();
		while (iter != m_listItems.end())
		{
			if (iter->m_lID == id)
			{
				m_bHandleSearchTextChange = false;
				m_search.SetWindowText(iter->m_Desc);
				m_bHandleSearchTextChange = true;
				OnSearch(0, 0);
				ret = true;
				break;
			}
			iter++;
		}
	}

	return ret;
}

bool CQPasteWnd::DoPasteUpperCase()
{
	if (::GetFocus() == m_lstHeader.GetSafeHwnd())
	{
		CSpecialPasteOptions pasteOptions;
		pasteOptions.m_pasteUpperCase = true;
		OpenSelection(pasteOptions);
		return true;
	}

	return false;
}

bool CQPasteWnd::DoPasteCamelCase()
{
	if (::GetFocus() == m_lstHeader.GetSafeHwnd())
	{
		CSpecialPasteOptions pasteOptions;
		pasteOptions.m_pasteCamelCase = true;
		OpenSelection(pasteOptions);
		return true;
	}

	return false;
}

bool CQPasteWnd::DoPasteImagesHorz()
{
	if (::GetFocus() == m_lstHeader.GetSafeHwnd())
	{
		CSpecialPasteOptions pasteOptions;
		pasteOptions.m_pasteImagesHorizontal = true;
		OpenSelection(pasteOptions);
		return true;
	}

	return false;
}

bool CQPasteWnd::DoPasteImagesVert()
{
	if (::GetFocus() == m_lstHeader.GetSafeHwnd())
	{
		CSpecialPasteOptions pasteOptions;
		pasteOptions.m_pasteImagesVertically = true;
		OpenSelection(pasteOptions);
		return true;
	}

	return false;
}

bool CQPasteWnd::DoPasteAsciiOnly()
{
	if (::GetFocus() == m_lstHeader.GetSafeHwnd())
	{
		CSpecialPasteOptions pasteOptions;
		pasteOptions.m_pasteAsciiOnly = true;
		OpenSelection(pasteOptions);
		return true;
	}

	return false;
}

bool CQPasteWnd::DoPasteLowerCase()
{
	if (::GetFocus() == m_lstHeader.GetSafeHwnd())
	{
		CSpecialPasteOptions pasteOptions;
		pasteOptions.m_pasteLowerCase = true;
		OpenSelection(pasteOptions);
		return true;
	}

	return false;
}

bool CQPasteWnd::DoPasteCapitalize()
{
	if (::GetFocus() == m_lstHeader.GetSafeHwnd())
	{
		CSpecialPasteOptions pasteOptions;
		pasteOptions.m_pasteCapitalize = true;
		OpenSelection(pasteOptions);
		return true;
	}

	return false;
}

bool CQPasteWnd::DoPasteSentenceCase()
{
	if (::GetFocus() == m_lstHeader.GetSafeHwnd())
	{
		CSpecialPasteOptions pasteOptions;
		pasteOptions.m_pasteSentenceCase = true;
		OpenSelection(pasteOptions);
		return true;
	}

	return false;
}

bool CQPasteWnd::DoInvertCase()
{
	if (::GetFocus() == m_lstHeader.GetSafeHwnd())
	{
		CSpecialPasteOptions pasteOptions;
		pasteOptions.m_invertCase = true;
		OpenSelection(pasteOptions);
		return true;
	}

	return false;
}

bool CQPasteWnd::DoPasteRemoveLineFeeds()
{
	if (::GetFocus() == m_lstHeader.GetSafeHwnd())
	{
		CSpecialPasteOptions pasteOptions;
		pasteOptions.m_pasteRemoveLineFeeds = true;
		OpenSelection(pasteOptions);
		return true;
	}

	return false;
}

bool CQPasteWnd::DoPastePlusAddLineFeed()
{
	if (::GetFocus() == m_lstHeader.GetSafeHwnd())
	{
		CSpecialPasteOptions pasteOptions;
		pasteOptions.m_pasteAddOneLineFeed = true;
		OpenSelection(pasteOptions);
		return true;
	}

	return false;
}

bool CQPasteWnd::DoPasteAddTwoLineFeeds()
{
	if (::GetFocus() == m_lstHeader.GetSafeHwnd())
	{
		CSpecialPasteOptions pasteOptions;
		pasteOptions.m_pasteAddTwoLineFeeds = true;
		OpenSelection(pasteOptions);
		return true;
	}

	return false;
}

bool CQPasteWnd::DoPasteTypoglycemia()
{
	if (::GetFocus() == m_lstHeader.GetSafeHwnd())
	{
		CSpecialPasteOptions pasteOptions;
		pasteOptions.m_pasteTypoglycemia = true;
		OpenSelection(pasteOptions);
		return true;
	}

	return false;
}

bool CQPasteWnd::DoPasteAddCurrentTime()
{
	if (::GetFocus() == m_lstHeader.GetSafeHwnd())
	{
		CSpecialPasteOptions pasteOptions;
		pasteOptions.m_pasteAddingDateTime = true;
		OpenSelection(pasteOptions);
		return true;
	}

	return false;
}

bool CQPasteWnd::OnShowFirstTenText()
{
	CGetSetOptions::SetShowTextForFirstTenHotKeys(!CGetSetOptions::GetShowTextForFirstTenHotKeys());
	m_lstHeader.SetShowTextForFirstTenHotKeys(CGetSetOptions::GetShowTextForFirstTenHotKeys());

	m_lstHeader.RefreshVisibleRows();
	m_lstHeader.RedrawWindow();
	return true;
}

bool CQPasteWnd::OnShowClipWasPasted()
{
	CGetSetOptions::SetShowIfClipWasPasted(!CGetSetOptions::GetShowIfClipWasPasted());
	m_lstHeader.SetShowIfClipWasPasted(CGetSetOptions::GetShowIfClipWasPasted());

	m_lstHeader.RefreshVisibleRows();
	m_lstHeader.RedrawWindow();
	return true;
}

bool CQPasteWnd::OnToggleLastGroupToggle()
{
	int newGroupId = -2;
	if (theApp.m_GroupID > 0)
	{
		CGetSetOptions::SetLastGroupToggle(theApp.m_GroupID);
		newGroupId = -1;
	}
	else
	{
		newGroupId = CGetSetOptions::GetLastGroupToggle();
	}

	if (newGroupId >= -1)
	{
		theApp.EnterGroupID(newGroupId);
	}

	return true;
}

bool CQPasteWnd::OnMakeTopSticky(bool forceSort)
{
	ARRAY IDs;
	if (!m_lstHeader.GetSelectionItemData(IDs, true))
	{
		m_lstHeader.RefreshVisibleRows();
		return false;
	}

	if (IDs.GetCount() > 0)
	{
		bool changed = forceSort;
		for (int i = ((int)IDs.GetCount()) - 1; i >= 0; i--)
		{
			int id = IDs[i];
			CClip clip;
			if (clip.LoadMainTable(id))
			{
				clip.MakeStickyTop(m_bShowStarredClips ? -1 : theApp.m_GroupID);
				changed = clip.ModifyMainTable() || changed;
			}
		}

		if (changed)
			FillList(m_strSearch, &IDs);
	}

	return true;
}

bool CQPasteWnd::OnMakeLastSticky()
{
	ARRAY IDs;
	if (!m_lstHeader.GetSelectionItemData(IDs, true))
	{
		m_lstHeader.RefreshVisibleRows();
		return false;
	}

	if (IDs.GetCount() > 0)
	{
		bool changed = false;
		for (INT_PTR i = 0; i < IDs.GetCount(); ++i)
		{
			int id = IDs[i];
			CClip clip;
			if (clip.LoadMainTable(id))
			{
				clip.MakeStickyLast(m_bShowStarredClips ? -1 : theApp.m_GroupID);
				changed = clip.ModifyMainTable() || changed;
			}
		}

		if (changed)
			FillList(m_strSearch, &IDs);
	}

	return true;
}

bool CQPasteWnd::OnRemoveStickySetting()
{
	ARRAY IDs;
	if (!m_lstHeader.GetSelectionItemData(IDs, true))
	{
		m_lstHeader.RefreshVisibleRows();
		return false;
	}

	if (IDs.GetCount() > 0)
	{
		bool changed = false;
		for (int i = ((int)IDs.GetCount()) - 1; i >= 0; i--)
		{
			RemoveStickyInternal(IDs[i], changed);
		}

		if (changed)
			FillList(m_strSearch, &IDs);
	}

	return true;
}

void CQPasteWnd::RemoveStickyInternal(int id, bool& changed)
{
	CClip clip;
	if (clip.LoadMainTable(id))
	{
		if (clip.RemoveStickySetting(m_bShowStarredClips ? -1 : theApp.m_GroupID))
		{
			changed = clip.ModifyMainTable() || changed;
		}
	}
}

bool CQPasteWnd::OnNewClip()
{
	CWnd* pWnd = AfxGetMainWnd();
	if (pWnd != NULL)
	{
		pWnd->SendMessage(WM_COMMAND, ID_FIRST_NEWCLIP, 0);
	}

	return true;
}

bool CQPasteWnd::OnImportClip()
{
	CWnd* pWnd = AfxGetMainWnd();
	if (pWnd != NULL)
	{
		pWnd->SendMessage(WM_COMMAND, ID_FIRST_IMPORT, 0);
	}

	return true;
}

bool CQPasteWnd::DoActionReplaceTopStickyClip()
{
	const int domain = OrderGroupId();
	ARRAY ids;
	if (!m_lstHeader.GetSelectionItemData(ids, true) || ids.GetCount() == 0)
		return false;
	const int topId = CClip::GetExistingTopStickyClipId(domain);
	if (topId > 0)
	{
		bool changed = false;
		RemoveStickyInternal(topId, changed);
	}
	OnMakeTopSticky(true);

	return true;
}

bool CQPasteWnd::DoActionSaveCF_HDROP_FileData()
{
	if (m_lstHeader.GetSelectedCount() == 0)
	{
		return false;
	}

	CWaitCursor wait;

	CString errorMessage;

	CClipIDs IDs;
	if (!m_lstHeader.GetSelectionItemData(IDs, true))
		return false;
	ARRAY Indexs;
	m_lstHeader.GetSelectionIndexes(Indexs);

	if (IDs.GetCount() > 0)
	{
		for (int i = 0; i < min(Indexs.GetCount(), IDs.GetCount()); i++)
		{
			int row = Indexs[i];
			int id = IDs[i];
			CClip clip;
			if (clip.LoadMainTable(id))
			{
				if (clip.LoadFormats(id))
				{
					CString localErrorMessage;
					if (clip.AddFileDataToData(localErrorMessage))
					{
						ATL::CCritSecLock csLock(m_CritSection.m_sect);
						if (row >= 0 && row < static_cast<int>(m_listItems.size()) && m_listItems[row].m_lID == id)
						{
							m_listItems[row].m_Desc = clip.m_Desc;
							m_listItems[row].m_Desc.Replace(_T("''"), _T("'"));
						}
					}

					errorMessage += localErrorMessage;
				}
			}
		}
	}

	if (errorMessage.GetLength() > 0)
	{
		m_popupMsg.Show(errorMessage, CPoint(0, 0), true);
		SetTimer(TIMER_ERROR_MSG, CGetSetOptions::GetErrorMsgPopupTimeout(), NULL);
	}

	m_lstHeader.RefreshVisibleRows();

	return true;
}

bool CQPasteWnd::DoActionPromptSendToFriend()
{
	m_bHideWnd = false;

	CDimWnd dimmer(this);

	CFriendPromptDlg dlg(this);
	if (dlg.DoModal() == IDOK)
	{
		if (dlg.GetClearList())
		{
			m_customFriendsHelper.ClearList();
		}
		else
		{
			CString name = dlg.GetName();
			if (name != _T(""))
			{
				if (dlg.GetSave())
				{
					m_customFriendsHelper.Add(name, dlg.GetDesc());
				}
				SendToFriendbyPos(0, name);
			}
		}
	}

	m_bHideWnd = true;

	return true;
}

bool CQPasteWnd::DoActionToggleClipboardConnection()
{
	theApp.ToggleConnectCV();
	UpdateStatus();

	return true;
}

bool CQPasteWnd::OnDeleteClipData()
{
	CWnd* pWnd = AfxGetMainWnd();
	if (pWnd != NULL)
	{
		pWnd->SendMessage(WM_COMMAND, ID_FIRST_DELETECLIPDATA, 0);
	}

	return true;
}

bool CQPasteWnd::OnGlobalHotkyes()
{
	CWnd* pWnd = AfxGetMainWnd();
	if (pWnd != NULL)
	{
		pWnd->SendMessage(WM_COMMAND, ID_FIRST_GLOBALHOTKEYS, 0);
	}

	return true;
}

bool CQPasteWnd::DoExportToBitMapFile()
{
	bool ret = false;

	CClipIDs IDs;
	INT_PTR lCount = m_lstHeader.GetSelectedCount();
	if (lCount <= 0)
	{
		return ret;
	}

	if (!m_lstHeader.GetSelectionItemData(IDs, true))
	{
		m_lstHeader.RefreshVisibleRows();
		return ret;
	}
	lCount = IDs.GetSize();
	if (lCount <= 0)
	{
		return ret;
	}

	OPENFILENAME ofn;
	TCHAR szFile[400];
	TCHAR szDir[400];

	memset(&szFile, 0, sizeof(szFile));
	memset(szDir, 0, sizeof(szDir));
	memset(&ofn, 0, sizeof(ofn));

	CString csInitialDir = CGetSetOptions::GetLastImportDir();
	STRCPY(szDir, csInitialDir);

	ofn.lStructSize = sizeof(OPENFILENAME);
	ofn.hwndOwner = m_hWnd;
	ofn.lpstrFile = szFile;
	ofn.nMaxFile = sizeof(szFile);
	ofn.lpstrFilter = _T("PNG (*.png)\0*.png\0BMP (*.bmp)\0*.bmp\0JPEG (*.jpeg)\0*.jpeg");
	ofn.nFilterIndex = 1;
	ofn.lpstrFileTitle = NULL;
	ofn.nMaxFileTitle = 0;
	ofn.lpstrInitialDir = szDir;
	ofn.lpstrDefExt = _T("png");
	ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR | OFN_NOCHANGEDIR;

	m_bHideWnd = false;

	if (GetSaveFileName(&ofn))
	{
		CWaitCursor wait;

		using namespace nsPath;
		CString startingFilePath = ofn.lpstrFile;
		CPath path(ofn.lpstrFile);
		CString csPath = path.GetPath();
		CString csExt = path.GetExtension();
		path.RemoveExtension();
		CString csFileName = path.GetName();

		CGetSetOptions::SetLastExportDir(csPath);

		int lastFileCheckId = 1;

		for (int i = 0; i < IDs.GetCount(); i++)
		{
			int id = IDs[i];

			CClip toSave;
			toSave.LoadFormats(id);

			CClipFormat* png = NULL;
			CClipFormat* bitmap = toSave.m_Formats.FindFormat(CF_DIB);
			if (bitmap == NULL)
			{
				png = toSave.m_Formats.FindFormat(theApp.m_PNG_Format);
			}

			if (bitmap == NULL && png == NULL)
				continue;

			CString savePath = startingFilePath;
			if (IDs.GetCount() > 1 ||
				FileExists(startingFilePath))
			{
				savePath = _T("");

				for (int y = lastFileCheckId; y < 1000000; y++)
				{
					CString testFilePath;
					testFilePath.Format(_T("%s%s_%d.%s"), csPath, csFileName, y, csExt);
					if (FileExists(testFilePath) == FALSE)
					{
						savePath = testFilePath;
						lastFileCheckId = y + 1;
						break;
					}
				}
			}

			if (savePath != _T(""))
			{
				toSave.WriteImageToFile(savePath);

				ret = true;
			}
			else
			{
				Log(StrF(_T("Failed to find a valid file name for starting path: %s"), startingFilePath));
			}
		}
	}

	m_bHideWnd = true;

	return ret;
}

LRESULT CQPasteWnd::OnCancelFilter(WPARAM wParam, LPARAM lParam)
{
	this->DoAction(ActionEnums::CANCELFILTER);
	return 1;
}

LRESULT CQPasteWnd::OnPostOptions(WPARAM wParam, LPARAM lParam)
{
	UpdateFont();
	LoadShortcuts();

	m_lstHeader.SetShowTextForFirstTenHotKeys(CGetSetOptions::GetShowTextForFirstTenHotKeys());
	m_lstHeader.SetShowIfClipWasPasted(CGetSetOptions::GetShowIfClipWasPasted());
	m_lstHeader.SetNumberOfLinesPerRow(CGetSetOptions::GetLinesPerRow(), true);

	SetCurrentTransparency();

	if (CGetSetOptions::m_tooltipTimeout > 0 ||
		CGetSetOptions::m_tooltipTimeout == -1)
	{
		m_lstHeader.EnableToolTips();
	}
	else
	{
		m_lstHeader.EnableToolTips(FALSE);
	}

	return 1;
}

void CQPasteWnd::OnClose()
{
	HideQPasteWindow(true);
}

void CQPasteWnd::OnBegindrag(NMHDR* pNMHDR, LRESULT* pResult)
{
	CProcessPaste paste;
	paste.m_pastedFromGroup = OrderGroupId() >= 0;

	if (CONTROL_PRESSED)
	{
		paste.m_pasteOptions.m_dragDropFilesOnly = true;
	}
	else
	{
		paste.m_pasteOptions.m_placeCF_HDROP_OnDrag = CGetSetOptions::GetAddCFHDROP_OnDrag();
	}

	CClipIDs& clips = paste.GetClipIDs();

	if (!m_lstHeader.GetSelectionItemData(clips, true))
	{
		m_lstHeader.RefreshVisibleRows();
		*pResult = 0;
		return;
	}

	if (clips.GetSize() <= 0)
	{
		*pResult = 0;
		return;
	}

	this->SetTimer(TIMER_DRAG_HIDE_WINDOW, 500, NULL);

	paste.DoDrag();

	KillTimer(TIMER_DRAG_HIDE_WINDOW);


	if (CGetSetOptions::m_bShowPersistent)
	{
		ShowQPasteWindow(0);
	}

	*pResult = 0;
}

DROPEFFECT CQPasteWnd::OnDragEnter(COleDataObject* pDataObject, DWORD dwKeyState, CPoint point)
{
	int k = 0;

	return DROPEFFECT_COPY;
}

DROPEFFECT CQPasteWnd::OnDragOver(COleDataObject* pDataObject, DWORD dwKeyState, CPoint point)
{
	return DROPEFFECT_COPY;
}

BOOL CQPasteWnd::OnDrop(COleDataObject* pDataObject, DROPEFFECT dropEffect, CPoint point)
{
	return TRUE;
}

void CQPasteWnd::OnDragLeave()
{

}

void CQPasteWnd::OnSysKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags)
{
	CWndEx::OnSysKeyDown(nChar, nRepCnt, nFlags);
}

void CQPasteWnd::GetDispInfo(NMHDR* pNMHDR, LRESULT* pResult)
{
	LV_DISPINFO* pDispInfo = (LV_DISPINFO*)pNMHDR;
	LV_ITEM* pItem = &(pDispInfo)->item;

	if (pItem->mask & LVIF_TEXT)
	{
		switch (pItem->iSubItem)
		{
		case 0:
			try
			{
				ATL::CCritSecLock csLock(m_CritSection.m_sect);

				int c = m_lstHeader.GetItemCount();
				if (pItem->iItem >= 0 && (int)m_listItems.size() > pItem->iItem &&
					m_listItems[pItem->iItem].m_lID > 0)
				{
					CString cs;
					if (m_listItems[pItem->iItem].m_bDontAutoDelete)
					{
						cs += _T("<noautodelete>");
					}

					if (m_listItems[pItem->iItem].m_bHasShortCut)
					{
						cs += _T("<shortcut>");
					}

					if (m_listItems[pItem->iItem].m_bIsGroup)
					{
						cs += _T("<group>");
					}

					if (m_query.parentId >= 0)
					{
						if (m_listItems[pItem->iItem].m_stickyClipGroupOrder != INVALID_STICKY)
						{
							cs += _T("<sticky>");
						}
					}
					else
					{
						if (m_listItems[pItem->iItem].m_stickyClipOrder != INVALID_STICKY)
						{
							cs += _T("<sticky>");
						}
					}

					// attached to a group
					if (m_listItems[pItem->iItem].m_bHasParent)
					{
						cs += _T("<ingroup>");
					}

					if (m_listItems[pItem->iItem].m_QuickPaste.IsEmpty() == FALSE)
					{
						cs += _T("<qpastetext>");
					}

					if (m_listItems[pItem->iItem].m_dateCopied != m_listItems[pItem->iItem].m_datePasted)
					{
						cs += "<pasted>";
					}

					// pipe is the "end of symbols" marker
					cs += "|" + CMainTableFunctions::GetDisplayText(CGetSetOptions::m_nLinesPerRow, m_listItems[pItem->iItem].m_Desc);

					lstrcpyn(pItem->pszText, cs, pItem->cchTextMax);
					pItem->pszText[pItem->cchTextMax - 1] = '\0';

					//						Log(StrF(_T("DrawItem index %d - "), pItem->iItem));//, pItem->pszText));
				}
				else
				{

					if (m_query.active)
					{
						m_requests.QueuePage(pItem->iItem, m_lstHeader.GetCountPerPage() * 2);
						m_thread.FireLoadItems();
					}
				}
			}
			CATCH_SQLITE_EXCEPTION

				break;
		}
	}

	if (pItem->mask & LVIF_PARAM)
	{
		switch (pItem->iSubItem)
		{
		case 0:
		{
			ATL::CCritSecLock csLock(m_CritSection.m_sect);

			pItem->lParam = -1;
			if (pItem->iItem >= 0 && (int)m_listItems.size() > pItem->iItem)
			{
				pItem->lParam = m_listItems[pItem->iItem].m_lID;
			}
		}

		break;
		}
	}

	if (pItem->mask & LVIF_CF_DIB && CGetSetOptions::m_bDrawThumbnail)
	{
		ATL::CCritSecLock csLock(m_CritSection.m_sect);

		if (m_query.active && pItem->iItem >= 0 && (int)m_listItems.size() > pItem->iItem &&
			m_listItems[pItem->iItem].m_lID > 0)
		{
			CF_NoDibTypeMap::iterator iterNoDib = m_cf_NO_dibCache.find(m_listItems[pItem->iItem].m_lID);
			if (iterNoDib == m_cf_NO_dibCache.end())
			{
				CF_DibTypeMap::iterator iterDib = m_cf_dibCache.find(m_listItems[pItem->iItem].m_lID);
				if (iterDib == m_cf_dibCache.end())
				{
					bool exists = false;
					for (auto it = m_ExtraDataLoadItems.begin(); it != m_ExtraDataLoadItems.end(); it++)
					{
						if (it->format.m_cfType == CF_DIB && it->format.m_parentId == m_listItems[pItem->iItem].m_lID)
						{
							exists = true;
							break;
						}
					}

					if (exists == false)
					{
						CListExtraDataRequest request;
						CClipFormatQListCtrl& format = request.format;
						format.m_cfType = CF_DIB;
						format.m_parentId = m_listItems[pItem->iItem].m_lID;
						format.m_clipRow = pItem->iItem;
						format.m_autoDeleteData = true;
						format.m_counter = m_extraDataCounter++;
						request.generation = m_requests.Current();
						request.rowHeight = m_lstHeader.GetRowHeight();
						m_ExtraDataLoadItems.push_back(request);

						m_extraDataThread.FireLoadExtraData();
					}
				}
				else
				{
					if (iterDib->second.m_hgData != NULL)
					{
						pItem->lParam = (LPARAM) & (iterDib->second);
					}
				}
			}
		}
	}

	if (pItem->mask & LVIF_CF_RICHTEXT && CGetSetOptions::m_bDrawRTF)
	{
		ATL::CCritSecLock csLock(m_CritSection.m_sect);

		if (m_query.active && pItem->iItem >= 0 && (int)m_listItems.size() > pItem->iItem &&
			m_listItems[pItem->iItem].m_lID > 0)
		{
			CF_NoDibTypeMap::iterator iterNoRtf = m_cf_NO_rtfCache.find(m_listItems[pItem->iItem].m_lID);
			if (iterNoRtf == m_cf_NO_rtfCache.end())
			{
				CF_DibTypeMap::iterator iterRTF = m_cf_rtfCache.find(m_listItems[pItem->iItem].m_lID);
				if (iterRTF == m_cf_rtfCache.end())
				{
					bool exists = false;
					for (auto it = m_ExtraDataLoadItems.begin(); it != m_ExtraDataLoadItems.end(); it++)
					{
						if (it->format.m_cfType == theApp.m_RTFFormat && it->format.m_parentId == m_listItems[pItem->iItem].m_lID)
						{
							exists = true;
							break;
						}
					}

					if (exists == false)
					{
						CListExtraDataRequest request;
						CClipFormatQListCtrl& format = request.format;
						format.m_cfType = theApp.m_RTFFormat;
						format.m_parentId = m_listItems[pItem->iItem].m_lID;
						format.m_clipRow = pItem->iItem;
						format.m_autoDeleteData = true;
						format.m_counter = m_extraDataCounter++;
						request.generation = m_requests.Current();
						request.rowHeight = m_lstHeader.GetRowHeight();
						m_ExtraDataLoadItems.push_back(request);

						m_extraDataThread.FireLoadExtraData();
					}
				}
				else
				{
					if (iterRTF->second.m_hgData != NULL)
					{
						pItem->lParam = (LPARAM) & (iterRTF->second);
					}
				}
			}
		}
	}
}

CString CQPasteWnd::GetDisplayText(int dontAutoDelete, int shortCut, bool isGroup, int parentID, CString text)
{
	CString cs;
	if (dontAutoDelete)
	{
		cs += "*";
	}

	if (shortCut > 0)
	{
		cs += "s";
	}

	if (isGroup)
	{
		cs += "G";
	}

	// attached to a group
	if (parentID > 0)
	{
		cs += "!";
	}

	// pipe is the "end of symbols" marker
	cs += "|" + CMainTableFunctions::GetDisplayText(CGetSetOptions::m_nLinesPerRow, text);

	return cs;
}

void CQPasteWnd::OnGetToolTipText(NMHDR* pNMHDR, LRESULT* pResult)
{
	CQListToolTipText* pInfo = (CQListToolTipText*)pNMHDR;
	if (!pInfo)
	{
		return;
	}

	if (pInfo->lItem < 0)
	{
		CString cs("no item selected");

		lstrcpyn(pInfo->pszText, cs, pInfo->cchTextMax);
		if (cs.GetLength() > pInfo->cchTextMax)
		{
			pInfo->pszText[pInfo->cchTextMax - 1] = 0;
		}

		return;
	}

	try
	{
		CString cs;
		CString clipData = _T("");

		int id = m_lstHeader.GetItemData(pInfo->lItem);
		// Kept as a DB read: the tooltip needs lShortCut/globalShortCut and
		// the lParentID value for the folder path, which the FillMainTable
		// cache (CMainTable) does not carry, and the row may not be loaded in
		// the thread window yet. Serving this from cache needs new cache
		// fields, so it stays a refetch until that extension lands.
		CppSQLite3Query q = theApp.m_db.execQueryEx(_T("SELECT lID, mText, lDate, lShortCut, clipOrder, clipGroupOrder, stickyClipOrder, stickyClipGroupOrder, lDontAutoDelete, QuickPasteText, lastPasteDate, globalShortCut, lParentID FROM Main WHERE lID = %d"), id);
		if (q.eof() == false)
		{
			CString clipText = q.getStringField(1);

			int lines = 0;
			int maxLines = CGetSetOptions::GetMaxToolTipLines();
			CTokenizer tokenizer(clipText, "\r\n");
			CString token;
			while (tokenizer.Next(token))
			{
				cs += token + "\r\n";
				if (lines > maxLines)
					break;
				lines++;
			}


#ifdef _DEBUG
			clipData += StrF(_T("(Index = %d) (Seq = %f) (Group Seq = %f) (Sticky Seq = %f) (Sticky Group Seq = %f)\n"),
				pInfo->lItem,
				q.getFloatField(_T("clipOrder")), q.getFloatField(_T("clipGroupOrder")),
				q.getFloatField(_T("stickyClipOrder")), q.getFloatField(_T("stickyClipGroupOrder")));
#endif 

			clipData += StrF(_T("\r\nDatabase ID: %d"), q.getIntField(_T("lID")));

			COleDateTime time((time_t)q.getInt64Field(_T("lDate")));
			clipData += "\r\nAdded: " + time.Format();

			COleDateTime modified((time_t)q.getInt64Field(_T("lastPasteDate")));
			clipData += "\r\nLast Used: " + modified.Format();

			if (q.getIntField(_T("lDontAutoDelete")) > 0)
			{
				clipData += "\r\nNever Auto Delete";
			}

			CString csQuickPaste = q.getStringField(_T("QuickPasteText"));

			if (csQuickPaste.IsEmpty() == FALSE)
			{
				clipData += "\nQuick Paste = ";
				clipData += csQuickPaste;
			}

			int shortCut = q.getIntField(_T("lShortCut"));
			if (shortCut > 0)
			{
				clipData += "\r\n";
				clipData += CHotKey::GetHotKeyDisplayStatic(shortCut);

				BOOL globalShortCut = q.getIntField(_T("globalShortCut"));
				if (globalShortCut)
				{
					clipData += " - Global Shortcut Key";
				}
			}

			if (OrderGroupId() >= 0)
			{
				double sticky = q.getFloatField(_T("stickyClipGroupOrder"));
				if (sticky != INVALID_STICKY)
				{
					clipData += "\r\n";
					clipData += _T(" - Sticky In Group");
				}
			}
			else
			{
				double sticky = q.getFloatField(_T("stickyClipOrder"));
				if (sticky != INVALID_STICKY)
				{
					clipData += "\r\n";
					clipData += _T(" - Sticky");
				}
			}

			int parentId = q.getIntField(_T("lParentID"));
			if (parentId > 0)
			{
				clipData += "\r\n";
				clipData += FolderPath(parentId);
			}
		}

		cs = cs.Left(pInfo->cchTextMax - clipData.GetLength());

		cs += "\r\n\r\n";
		cs += clipData;

		lstrcpyn(pInfo->pszText, cs, pInfo->cchTextMax);
		pInfo->pszText[pInfo->cchTextMax - 1] = '\0';
	}
	CATCH_SQLITE_EXCEPTION
}

void CQPasteWnd::OnFindItem(NMHDR* pNMHDR, LRESULT* pResult)
{

	*pResult = -1; // Default action.
}

void CQPasteWnd::OnNcLButtonDblClk(UINT nHitTest, CPoint point)
{
	// toggle ShowPersistent when we double click the caption
	if (nHitTest == HTCAPTION)
	{
		switch (CGetSetOptions::m_bDoubleClickingOnCaptionDoes)
		{
		case TOGGLES_ALLWAYS_ON_TOP:
		{
			theApp.ShowPersistent(!CGetSetOptions::m_bShowPersistent);
			if (CGetSetOptions::m_bShowPersistent)
			{
				::SetWindowPos(m_hWnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE | SWP_SHOWWINDOW);
			}

			MoveControls();

			UpdateStatus();
		}
		break;
		case TOGGLES_ALLWAYS_SHOW_DESCRIPTION:
			DoAction(ActionEnums::SHOWDESCRIPTION);
			break;
		case ROLLES_UP_WINDOW:
			MinMaxWindow();
			break;
		}
	}

	CWndEx::OnNcLButtonDblClk(nHitTest, point);
}

void CQPasteWnd::OnShowGroupsTop()
{
	m_lstHeader.HidePopup(true);

	OnShowGroupsBottom();
	return;
	m_GroupTree.m_bHide = false;
	m_bHideWnd = false;

	CRect crList;
	m_lstHeader.GetWindowRect(crList);

	CRect cr(crList.left, crList.top, crList.left + crList.Width(), crList.top + 200);

	m_GroupTree.MoveWindow(cr);
	m_GroupTree.m_selectedFolderID = theApp.m_GroupID;
	m_GroupTree.FillTree();
	m_GroupTree.ShowWindow(SW_SHOW);


	m_GroupTree.m_bHide = true;
	m_bHideWnd = true;
}

void CQPasteWnd::OnShowGroupsBottom()
{
	m_lstHeader.HidePopup(true);

	// the folder button cycles: popup tree -> docked sidebar -> off
	if (m_GroupTree.IsWindowVisible() && m_showSidebar == false)
	{
		m_GroupTree.ShowWindow(SW_HIDE);
		return;
	}

	m_showSidebar = !m_showSidebar;
	CGetSetOptions::SetShowSidebar(m_showSidebar);
	UpdateSidebarTreeDock();

	if (m_showSidebar)
	{
		m_GroupTree.m_selectedFolderID = theApp.m_GroupID;
		m_GroupTree.FillTree();
		m_GroupTree.ShowWindow(SW_SHOW);
	}

	MoveControls();
	return;
}

// 星标与类型可以叠加，侧栏只高亮当前优先显示的一个视图。
void CQPasteWnd::ApplyTypeFilter()
{
	m_chipBar.SetActive(m_typeFilter);
	m_sidebar.SetActiveView(ditto::ui::ActiveSidebarView(m_typeFilter, m_bShowStarredClips));
}

LRESULT CQPasteWnd::OnChipClicked(WPARAM wParam, LPARAM lParam)
{
	int chip = (int)wParam;
	if (chip < 0 || chip >= CHIP_COUNT)
		return 0;

	if (chip != CHIP_ALL)
		m_bShowStarredClips = false;

	m_typeFilter = chip;
	ApplyTypeFilter();
	FillList(m_strSearch);

	return 0;
}

LRESULT CQPasteWnd::OnSidebarViewClicked(WPARAM wParam, LPARAM lParam)
{
	int view = (int)wParam;
	if (view < 0 || view >= VIEW_COUNT)
		return 0;

	if (view == VIEW_STARRED)
	{
		LeaveGroupForGlobalView();
		m_typeFilter = CHIP_ALL;
		m_bShowStarredClips = true;
		ApplyTypeFilter();
		m_sidebar.SetActiveView(VIEW_STARRED);
		FillList(m_strSearch);
		return 0;
	}

	if (view == VIEW_ALL && theApp.m_GroupID > 0)
	{
		// "all" also leaves the current group, back to the history root
		LeaveGroupForGlobalView();
	}

	m_bShowStarredClips = view == VIEW_STARRED;
	m_typeFilter = m_bShowStarredClips ? CHIP_ALL : view;
	ApplyTypeFilter();
	FillList(m_strSearch);

	return 0;
}

void CQPasteWnd::UpdateSidebarTreeDock()
{
	if (m_showSidebar)
	{
		if (m_GroupTree.GetParent() == NULL ||
			m_GroupTree.GetParent()->GetSafeHwnd() != m_sidebar.GetSafeHwnd())
		{
			m_GroupTree.SetParent(&m_sidebar);
		}

		m_GroupTree.ModifyStyle(TVS_HASLINES | TVS_LINESATROOT | TVS_HASBUTTONS, TVS_TRACKSELECT | TVS_FULLROWSELECT);
		m_GroupTree.RefreshThemeColors();

		if (m_DittoWindow.m_dpi.GetDPI() > 0)
			m_GroupTree.SetItemHeight(m_DittoWindow.m_dpi.Scale(22));

		// Place it straight away: the parent is now the sidebar, so GetGroupsArea
		// (sidebar client coordinates) is already the right space. Without this the
		// tree keeps whatever rect it had and only snaps into place on the next
		// MoveControls().
		CRect rcGroups;
		m_sidebar.GetGroupsArea(rcGroups);
		m_GroupTree.MoveWindow(rcGroups);
	}
	else
	{
		if (m_GroupTree.GetParent() != NULL &&
			m_GroupTree.GetParent()->GetSafeHwnd() == m_sidebar.GetSafeHwnd())
		{
			m_GroupTree.SetParent(this);
			m_GroupTree.ShowWindow(SW_HIDE);
		}

		m_GroupTree.ModifyStyle(TVS_TRACKSELECT | TVS_FULLROWSELECT, TVS_HASLINES | TVS_LINESATROOT | TVS_HASBUTTONS);
	}
}

LRESULT CQPasteWnd::OnGroupTreeMessage(WPARAM wParam, LPARAM lParam)
{
	m_bHideWnd = false;

	int id = (int)wParam;

	// the docked sidebar tree stays visible; only the old popup closes here
	if (m_showSidebar == false)
	{
		m_GroupTree.ShowWindow(SW_HIDE);
	}

	m_bHandleSearchTextChange = false;
	m_search.SetWindowText(_T(""));
	m_bHandleSearchTextChange = true;

	MoveControls();

	if (id == -1)
	{
		//go back to the main list
		theApp.EnterGroupID(-1);
	}
	else if (id >= 0)
	{
		//Set the app flag so it does a send message to refresh the list
		//We need to do this because we set the list pos to 0 and with Post
		//the list is not filled up yet
		bool bItWas = theApp.m_bAsynchronousRefreshView;
		theApp.m_bAsynchronousRefreshView = false;

		CSpecialPasteOptions pasteOptions;
		OpenID(id, pasteOptions);

		theApp.m_bAsynchronousRefreshView = bItWas;

		m_lstHeader.SetListPos(0);
		m_lstHeader.SetFocus();
	}

	CWnd* p = GetFocus();
	if (p == NULL)
	{
		HideQPasteWindow(false);
	}

	m_bHideWnd = true;

	return TRUE;
}

void CQPasteWnd::OnBackButton()
{
	theApp.EnterGroupID(theApp.m_GroupParentID);
}

void CQPasteWnd::OnMenuSearchDescription()
{
	CGetSetOptions::SetSearchDescription(!CGetSetOptions::GetSearchDescription());

	CString csText;
	m_search.GetWindowText(csText);

	if (csText != _T(""))
	{
		FillList(csText);
	}
}

void CQPasteWnd::OnMenuSearchFullText()
{
	CGetSetOptions::SetSearchFullText(!CGetSetOptions::GetSearchFullText());

	CString csText;
	m_search.GetWindowText(csText);

	if (csText != _T(""))
	{
		FillList(csText);
	}
}

void CQPasteWnd::OnMenuSearchQuickPaste()
{
	CGetSetOptions::SetSearchQuickPaste(!CGetSetOptions::GetSearchQuickPaste());

	CString csText;
	m_search.GetWindowText(csText);

	if (csText != _T(""))
	{
		FillList(csText);
	}
}

void CQPasteWnd::OnMenuShowStarredClips()
{
	m_bShowStarredClips = !m_bShowStarredClips;
	if (m_bShowStarredClips)
		LeaveGroupForGlobalView();

	CString csText;
	m_search.GetWindowText(csText);

	FillList(csText);
}

void CQPasteWnd::LeaveGroupForGlobalView()
{
	theApp.ClearOldGroupState();
	theApp.m_GroupID = -1;
	theApp.m_GroupParentID = -1;
	theApp.m_GroupText = _T("History");
	theApp.m_FocusID = -1;
	m_GroupTree.m_selectedFolderID = -1;
}

void CQPasteWnd::OnSearchEditChange()
{
	m_search.Invalidate();
	if (CGetSetOptions::m_bFindAsYouType == FALSE)
	{
		return;
	}

	if (m_bHandleSearchTextChange == false)
	{
		//Log(_T("Handle text change is NOT set"));
		return;
	}

	KillTimer(TIMER_DO_SEARCH);
	SetTimer(TIMER_DO_SEARCH, 250, NULL);

	return;
}

LRESULT CQPasteWnd::OnUpDown(WPARAM wParam, LPARAM lParam)
{
	MSG msg;
	//Workaround for allow holding down arrow keys while in the search control
	msg.lParam = lParam & (~0x40000000);
	msg.wParam = wParam;
	msg.message = WM_KEYDOWN;
	if (CheckActions(&msg) == false)
	{
		if (m_lstHeader.HandleKeyDown(wParam, lParam) == FALSE)
		{
			LRESULT res = m_lstHeader.SendMessage(WM_KEYDOWN, wParam, lParam);
		}
	}

	return TRUE;
}

LRESULT CQPasteWnd::OnToolTipWndInactive(WPARAM wParam, LPARAM lParam)
{
	if (!CGetSetOptions::m_bShowPersistent)
	{
		CWnd* p = GetFocus();
		if (p == NULL)
		{
			HideQPasteWindow(false);
			m_lstHeader.HidePopup(true);
		}
	}
	else
	{
		CWnd* p = GetFocus();
		if (p == NULL)
		{
			m_lstHeader.HidePopup(true);
		}
	}

	return TRUE;
}

void CQPasteWnd::OnUpdateMenuNewgroup(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::NEWGROUP);
}

void CQPasteWnd::OnUpdateMenuNewgroupselection(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::NEWGROUPSELECTION);
}

void CQPasteWnd::OnUpdateMenuAllwaysontop(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::TOGGLESHOWPERSISTANT);
}

void CQPasteWnd::OnUpdateMenuViewfulldescription(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::SHOWDESCRIPTION);
}

void CQPasteWnd::OnUpdateMenuViewgroups(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::SHOWGROUPS);
}

void CQPasteWnd::OnUpdateMenuPasteplaintextonly(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::PASTE_SELECTED_PLAIN_TEXT);
}

void CQPasteWnd::OnUpdateMenuDelete(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::DELETE_SELECTED);
}

void CQPasteWnd::OnUpdateMenuProperties(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::CLIP_PROPERTIES);
}

void CQPasteWnd::OnUpdateMenuEdititem(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::EDITCLIP);
}

void CQPasteWnd::OnUpdateMenuNewclip(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::NEWCLIP);
}

LRESULT CQPasteWnd::OnSetListCount(WPARAM wParam, LPARAM lParam)
{
	{
		ATL::CCritSecLock csLock(m_CritSection.m_sect);
		if (!m_requests.Accepts(wParam))
			return FALSE;
		m_query.countReady = true;
	}
	m_noSearchResults = false;

	int x = m_lstHeader.GetScrollPos(SB_HORZ);
	int y = m_lstHeader.GetScrollPos(SB_VERT);
	m_lstHeader.Scroll(CSize(-x, -y));

	m_applyingSelectionRestore = true;
	m_lstHeader.SetItemCountEx((int)lParam);
	m_applyingSelectionRestore = false;

	if ((int)lParam == 0 &&
		(m_strSearch != _T("") || m_bShowStarredClips))
	{
		m_noSearchResults = true;
		if (m_bShowStarredClips && m_strSearch == _T(""))
		{
			CString text = theApp.m_Language.GetString("NoStarredClips", "There are no starred clips");
			m_noSearchResultsStatic.SetWindowText(text);
		}
		else
		{
			CString text = theApp.m_Language.GetString("NoSearchResults", "There are no results for");
			m_noSearchResultsStatic.SetWindowText(StrF(_T("%s \"%s\""), text, m_strSearch));
		}
	}

	{
		ATL::CCritSecLock csLock(m_CritSection.m_sect);
		if (!m_requests.HasRestore() && !m_query.suppressFocusFallback &&
			!m_userSelectionChangedDuringRequest)
			SelectFocusID();
	}
	UpdateStatus(false);

	MoveControls();

	return TRUE;
}

LRESULT CQPasteWnd::OnItemDeleted(WPARAM wParam, LPARAM lParam)
{
	m_lstHeader.OnItemDeleted((int)wParam);
	return TRUE;
}

LRESULT CQPasteWnd::OnRefeshRow(WPARAM wParam, LPARAM lParam)
{
	int listPos = (int)lParam;
	{
		ATL::CCritSecLock csLock(m_CritSection.m_sect);
		if (!m_requests.Accepts(wParam))
			return FALSE;
	}
	if (listPos == CQPasteWndThread::SelectionReady)
	{
		RestoreSelection(wParam);
		return TRUE;
	}
	if (listPos == CQPasteWndThread::ReloadAccelerators || listPos == CQPasteWndThread::ClearAccelerators)
	{
		std::vector<CAccel> records;
		if (listPos == CQPasteWndThread::ReloadAccelerators)
		{
			ATL::CCritSecLock csLock(m_CritSection.m_sect);
			records = std::move(m_pendingAcceleratorRecords);
		}
		RefreshListAccelerators(listPos == CQPasteWndThread::ReloadAccelerators,
			listPos == CQPasteWndThread::ReloadAccelerators ? &records : nullptr);
		return TRUE;
	}

	int topIndex = m_lstHeader.GetTopIndex();
	int lastIndex = topIndex + m_lstHeader.GetCountPerPage();

	if (listPos >= topIndex && listPos <= lastIndex)
	{
		m_lstHeader.RefreshRow(listPos);
		m_lstHeader.PostEventLoadedCheckDescription(listPos);
	}

	if (listPos == CQPasteWndThread::FirstPageLoaded)
	{
		int loaded = 0;
		{
			ATL::CCritSecLock csLock(m_CritSection.m_sect);
			loaded = m_query.firstPageCount;
		}
		if (loaded > m_lstHeader.GetItemCount())
		{
			m_applyingSelectionRestore = true;
			m_lstHeader.SetItemCountEx(loaded, 0);
			m_applyingSelectionRestore = false;
		}
		m_lstHeader.Invalidate();
		m_lstHeader.RedrawWindow();

	}
	else if (listPos == CQPasteWndThread::RowsLoaded)
	{
		m_lstHeader.RefreshVisibleRows();
		for (int row = topIndex; row <= lastIndex && row < m_lstHeader.GetItemCount(); ++row)
			m_lstHeader.PostEventLoadedCheckDescription(row);
	}

	return true;
}

void CQPasteWnd::OnListItemChanged(NMHDR* pNMHDR, LRESULT* pResult)
{
	*pResult = 0;
	if (m_applyingSelectionRestore)
		return;

	const NMLISTVIEW* change = reinterpret_cast<const NMLISTVIEW*>(pNMHDR);
	if ((change->uChanged & LVIF_STATE) == 0 ||
		((change->uOldState ^ change->uNewState) & (LVIS_SELECTED | LVIS_FOCUSED)) == 0)
		return;

	ATL::CCritSecLock csLock(m_CritSection.m_sect);
	const bool restorePending = m_requests.HasPendingRestore();
	if (restorePending || (m_query.active && !m_query.countReady))
		m_userSelectionChangedDuringRequest = true;
	if (restorePending)
	{
		m_requests.CancelRestore(m_requests.Current());
	}
}

void CQPasteWnd::RestoreSelection(ListRequest::Generation generation)
{
	// A selection made while the restore query was running belongs to the user.
	// Compare it before taking the queued snapshot so stale results cannot erase it.
	ARRAY liveSelection;
	const bool allIdsResolved = m_lstHeader.GetSelectionItemData(liveSelection, true);
	ListRequest::RestoreSnapshot pending;
	{
		ATL::CCritSecLock csLock(m_CritSection.m_sect);
		pending = m_requests.PendingRestore();
	}
	if (m_lstHeader.GetSelectedCount() > 0 && !allIdsResolved)
	{
		ATL::CCritSecLock csLock(m_CritSection.m_sect);
		m_requests.CancelRestore(generation);
		return;
	}
	std::vector<int> liveIds;
	for (INT_PTR index = 0; index < liveSelection.GetCount(); ++index)
		liveIds.push_back(liveSelection[index]);
	int liveFocusId = -1;
	const int liveCaret = m_lstHeader.GetCaret();
	if (liveCaret >= 0)
		liveFocusId = static_cast<int>(m_lstHeader.GetItemData(liveCaret));
	const bool focusChanged = !liveIds.empty() && pending.focusId > 0 && liveFocusId > 0 &&
		liveFocusId != pending.focusId;
	if (!liveIds.empty() && (liveIds != pending.ids || focusChanged))
	{
		ATL::CCritSecLock csLock(m_CritSection.m_sect);
		m_requests.CancelRestore(generation);
		return;
	}

	std::vector<ListRequest::Position> positions;
	int focusId = -1;
	bool focusList = false;
	{
		ATL::CCritSecLock csLock(m_CritSection.m_sect);
		if (!m_requests.TakeRestore(generation, positions, focusId, focusList))
			return;
	}
	int focusIndex = -1;
	m_applyingSelectionRestore = true;
	m_lstHeader.RemoveAllSelection();
	for (const auto& position : positions)
	{
		if (position.index < 0 || position.index >= m_lstHeader.GetItemCount())
			continue;
		bool rowMatches = false;
		{
			ATL::CCritSecLock csLock(m_CritSection.m_sect);
			rowMatches = position.index < static_cast<int>(m_listItems.size()) &&
				m_listItems[position.index].m_lID == position.id;
		}
		if (!rowMatches)
			continue;
		if (std::find(pending.ids.begin(), pending.ids.end(), position.id) != pending.ids.end())
			m_lstHeader.SetSelection(position.index);
		if (focusIndex < 0 || position.id == focusId)
			focusIndex = position.index;
	}
	int availableRows = m_lstHeader.GetItemCount();
	bool countReady = false;
	{
		ATL::CCritSecLock csLock(m_CritSection.m_sect);
		countReady = m_query.countReady;
		availableRows = max(availableRows, static_cast<int>(m_listItems.size()));
	}
	if (countReady && m_lstHeader.GetItemCount() == 0)
		availableRows = 0;
	if (focusIndex < 0 && !focusList && !m_strSearch.IsEmpty() && availableRows > 0)
	{
		// Ordinary searches get a predictable default when no saved ID survived.
		if (m_lstHeader.GetItemCount() == 0)
			m_lstHeader.SetItemCountEx(availableRows, 0);
		m_lstHeader.SetListPos(0);
		focusIndex = 0;
	}
	if (focusIndex >= 0)
	{
		m_lstHeader.SetCaret(focusIndex);
		m_lstHeader.SetSelectionMark(focusIndex);
		m_lstHeader.EnsureVisible(focusIndex, FALSE);
	}
	if (focusList)
		m_lstHeader.SetFocus();
	m_applyingSelectionRestore = false;
	m_lstHeader.RefreshVisibleRows();
	UpdateStatus();
}
void CQPasteWnd::SelectFocusID()
{
	ATL::CCritSecLock csLock(m_CritSection.m_sect);

	bool selectedItem = false;
	int index = 0;
	std::vector<CMainTable>::iterator iter = m_listItems.begin();
	while (iter != m_listItems.end())
	{
		if (theApp.m_FocusID > 0 && iter->m_lID == theApp.m_FocusID)
		{
			m_lstHeader.SetListPos(index);
			selectedItem = true;
			break;
		}
		iter++;
		index++;
	}

	if (!selectedItem && theApp.m_FocusID <= 0 && m_lstHeader.GetItemCount() > 0)
	{
		m_lstHeader.EnsureVisible(0, FALSE);
		m_lstHeader.SetListPos(CGetSetOptions::SelectedIndex());
	}
}

static void LoadPastSearchesInto(CSymbolEdit& edit, const CString& values)
{
	CStringArray searches;

	tinyxml2::XMLDocument doc;
	CStringA xmlA = CTextConvert::UnicodeToUTF8(values);
	doc.Parse(xmlA);

	tinyxml2::XMLElement* ItemHeader = doc.FirstChildElement("PastSearches");
	if (ItemHeader != NULL)
	{
		tinyxml2::XMLElement* ItemElement = ItemHeader->FirstChildElement();

		int count = 0;
		while (ItemElement)
		{
			if (count < CSymbolEdit::kMaxSavedSearches)
			{
				CString item = AttrOrNull(ItemElement, "text");

				CString toAdd = item.Left(CSymbolEdit::kMaxSavedSearchLength);
				if (toAdd != _T(""))
				{
					searches.Add(toAdd);
				}

				ItemElement = ItemElement->NextSiblingElement();
			}
			else
			{
				break;
			}

			count++;
		}
	}

	edit.SetSearches(searches);
}

static CString SavePastSearchesFrom(const CSymbolEdit& edit)
{
	tinyxml2::XMLDocument doc;

	tinyxml2::XMLElement* outer = doc.NewElement("PastSearches");
	doc.InsertEndChild(outer);

	const CStringArray& searches = edit.GetSearches();
	INT_PTR count = searches.GetSize();
	for (INT_PTR i = 0; i < count; i++)
	{
		tinyxml2::XMLElement* searchElement = doc.NewElement("Search");

		CStringA t = CTextConvert::UnicodeToUTF8(searches[i]);
		searchElement->SetAttribute("text", t);

		outer->InsertEndChild(searchElement);
	}

	tinyxml2::XMLPrinter printer(nullptr, true);
	doc.Accept(&printer);

	return CString(printer.CStr());
}

void CQPasteWnd::FillMainTable(CMainTable& table, CppSQLite3Query& q)
{
	table.m_lID = q.getIntField(_T("lID"));
	table.m_Desc = q.fieldValue(_T("mText"));
	table.m_bHasParent = q.getIntField(_T("lParentID")) >= 0;
	table.m_bDontAutoDelete = q.getIntField(_T("lDontAutoDelete")) > 0;
	table.m_bHasShortCut = q.getIntField(_T("lShortCut")) > 0;
	table.m_bIsGroup = q.getIntField(_T("bIsGroup")) > 0;
	table.m_QuickPaste = q.fieldValue(_T("QuickPasteText"));
	table.m_clipOrder = q.getFloatField(_T("clipOrder"), ListQuery::NullOrder);
	table.m_clipGroupOrder = q.getFloatField(_T("clipGroupOrder"), ListQuery::NullOrder);
	table.m_stickyClipOrder = q.getFloatField(_T("stickyClipOrder"), ListQuery::NullOrder);
	table.m_stickyClipGroupOrder = q.getFloatField(_T("stickyClipGroupOrder"), ListQuery::NullOrder);
	table.m_dateCopied = q.getInt64Field(_T("lDate"));
	table.m_datePasted = q.getInt64Field(_T("lastPasteDate"));
}

void CQPasteWnd::OnDestroy()
{
	InvalidateListQuery();
	m_thread.StopAndWait();
	m_extraDataThread.StopAndWait();
	CGetSetOptions::SetPastSearchXml(SavePastSearchesFrom(m_search));

	m_search.DetachDpi();
	m_sidebar.DetachDpi();
	m_chipBar.DetachDpi();

	CWndEx::OnDestroy();
}

void CQPasteWnd::OnTimer(UINT_PTR nIDEvent)
{
	if (nIDEvent == TIMER_DO_SEARCH)
	{
		Log(_T("TIMER_DO_SEARCH timer\n"));

		KillTimer(TIMER_DO_SEARCH);

		CString csText;
		m_search.GetWindowText(csText);

		int nCaretPos = m_lstHeader.GetCaret();
		if (nCaretPos >= 0)
		{
			theApp.m_FocusID = m_lstHeader.GetItemData(nCaretPos);
		}

		FillList(csText);
	}
	if (nIDEvent == TIMER_PASTE_FROM_MODIFER)
	{
		Log(_T("TIMER_PASTE_FROM_MODIFER timer\n"));
		KillTimer(TIMER_PASTE_FROM_MODIFER);
		if (m_bModifersMoveActive)
		{
			Log(_T("Open Selection\n"));
			CSpecialPasteOptions pasteOptions;
			OpenSelection(pasteOptions);
		}
		else
		{
			Log(_T("m_bModifersMoveActive set to false\n"));
		}
	}
	else if (nIDEvent == TIMER_ERROR_MSG)
	{
		KillTimer(TIMER_ERROR_MSG);
		m_popupMsg.Hide();
	}
	else if (nIDEvent == TIMER_DRAG_HIDE_WINDOW)
	{
		OutputDebugString(_T("drag timer\n"));

		CPoint mouse;
		GetCursorPos(&mouse);

		CRect windowRect;
		this->GetWindowRect(&windowRect);

		if (PtInRect(&windowRect, mouse) == FALSE)
		{
			HideQPasteWindow(false, false);
			KillTimer(TIMER_DRAG_HIDE_WINDOW);
		}
	}
	else if (nIDEvent == TIMER_DO_ACTION)
	{
		KillTimer(TIMER_DO_ACTION);

		OutputDebugString(StrF(_T("DoActionTimer, cmd: %d"), m_timerAction.Cmd));

		if (m_timerAction.Cmd > 0)
		{
			DoAction(m_timerAction);
		}
		m_timerAction = CAccel();
	}

	CWndEx::OnTimer(nIDEvent);
}

LRESULT CQPasteWnd::OnSelectAll(WPARAM wParam, LPARAM lParam)
{
	BOOL ret = FALSE;
	ATL::CCritSecLock csLock(m_CritSection.m_sect);

	const int itemCount = m_lstHeader.GetItemCount();
	const bool loaded = static_cast<int>(m_listItems.size()) >= itemCount &&
		std::all_of(m_listItems.begin(), m_listItems.begin() + itemCount,
			[](const CMainTable& item) { return item.m_lID > 0; });
	if (m_query.active && !loaded)
	{
		Log(_T("All items selected loading all items from the db"));

		m_requests.QueuePage(0, itemCount);
		m_thread.FireLoadItems();

		ret = TRUE;

		UpdateStatus(false);
	}

	return ret;
}

LRESULT CQPasteWnd::OnShowHideScrollBar(WPARAM wParam, LPARAM lParam)
{
	if (wParam == 1)
	{
		Log(_T("OnShowHideScrollBar Showing ScrollBars"));
		m_showScrollBars = true;
		MoveControls();
	}
	else
	{
		Log(_T("OnShowHideScrollBar Hiding ScrollBars"));

		m_showScrollBars = false;
		MoveControls();
	}

	return 1;
}

LRESULT CQPasteWnd::OnUpdateScrollBar(WPARAM wParam, LPARAM lParam)
{
	// Update modern scrollbar position when list scrolls (only if enabled)
	if (CGetSetOptions::m_useModernScrollBar)
	{
		if (wParam == TRUE)
		{
			m_modernScrollBar.Show(false);
			m_modernScrollBarHorz.Show(false);
		}
		else
		{
			m_modernScrollBar.UpdateScrollBar();
			m_modernScrollBarHorz.UpdateScrollBar();
		}
	}
	return 0;
}


BOOL CQPasteWnd::OnEraseBkgnd(CDC* pDC)
{
	CRect rect;
	GetClientRect(&rect);
	CBrush myBrush(CGetSetOptions::m_Theme.GetTokenSnapshot().surfaceBase);    // dialog background color
	CBrush* pOld = pDC->SelectObject(&myBrush);
	BOOL bRes = pDC->PatBlt(0, 0, rect.Width(), rect.Height(), PATCOPY);
	pDC->SelectObject(pOld);    // restore old brush
	return bRes;                       // CDialog::OnEraseBkgnd(pDC);

}

void CQPasteWnd::OnQuickoptionsShowintaskbar()
{
	DoAction(ActionEnums::SHOW_IN_TASKBAR);
}


void CQPasteWnd::OnExportExporttotextfile()
{
	DoAction(ActionEnums::EXPORT_TO_TEXT_FILE);
}

void CQPasteWnd::OnCompareCompare()
{
	DoAction(ActionEnums::COMPARE_SELECTED_CLIPS);
}

void CQPasteWnd::OnCompareSelectleftcompare()
{
	DoAction(ActionEnums::SELECT_LEFT_SIDE_COMPARE);
}

void CQPasteWnd::OnCompareCompareagainst()
{
	DoAction(ActionEnums::SELECT_RIGHT_SITE_AND_DO_COMPARE);
}

void CQPasteWnd::OnUpdateCompareCompare(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::COMPARE_SELECTED_CLIPS);
}

void CQPasteWnd::UpdateMenuShortCut(CCmdUI* pCmdUI, DWORD action)
{
	if (pCmdUI == NULL ||
		pCmdUI->m_pMenu == NULL)
	{
		return;
	}

	CString cs;
	pCmdUI->m_pMenu->GetMenuString(pCmdUI->m_nID, cs, MF_BYCOMMAND);
	CString shortcutText = m_actions.GetCmdKeyText(action);
	if (shortcutText != _T("") &&
		cs.Find("\t" + shortcutText) < 0)
	{
		cs += "\t";
		cs += shortcutText;
		pCmdUI->SetText(cs);
	}
}

LRESULT CQPasteWnd::OnShowProperties(WPARAM wParam, LPARAM lParam)
{
	return ShowProperties((int)wParam);
}

LRESULT CQPasteWnd::OnNewGroup(WPARAM wParam, LPARAM lParam)
{
	NewGroup(false, (int)wParam);

	return TRUE;
}

LRESULT CQPasteWnd::OnDeleteId(WPARAM wParam, LPARAM lParam)
{
	if (CGetSetOptions::GetPromptWhenDeletingClips())
	{
		bool bStartValue = m_bHideWnd;
		m_bHideWnd = false;

		int nRet = MessageBox(theApp.m_Language.GetString("Delete_Clip_Groups", "Delete Group?"), _T("Ditto"), MB_OKCANCEL | MB_TOPMOST);

		m_bHideWnd = bStartValue;

		if (nRet != IDOK)
		{
			return FALSE;
		}
	}

	CClipIDs IDs;
	ARRAY Indexs;

	IDs.Add((int)wParam);

	bool selectedItem = false;
	int index = 0;
	{
		ATL::CCritSecLock csLock(m_CritSection.m_sect);
		std::vector<CMainTable>::iterator iter = m_listItems.begin();
		while (iter != m_listItems.end())
		{
			if (iter->m_lID == wParam)
			{
				Indexs.Add(index);
				break;
			}
			iter++;
			index++;
		}
	}

	DeleteClips(IDs, Indexs);

	return TRUE;
}

void CQPasteWnd::OnMenuSimpleTextSearch()
{
	CGetSetOptions::SetSimpleTextSearch(!CGetSetOptions::GetSimpleTextSearch());
	CGetSetOptions::SetRegExTextSearch(FALSE);
}

void CQPasteWnd::OnMenuRegularexpressionsearch()
{
	CGetSetOptions::SetSimpleTextSearch(FALSE);
	CGetSetOptions::SetRegExTextSearch(!CGetSetOptions::GetRegExTextSearch());
}


void CQPasteWnd::OnImportExporttogoogletranslate()
{
	DoAction(ActionEnums::EXPORT_TO_GOOGLE_TRANSLATE);
}

void CQPasteWnd::OnUpdateImportExporttogoogletranslate(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::EXPORT_TO_GOOGLE_TRANSLATE);
}


void CQPasteWnd::OnImportExportclipBitmap()
{
	DoAction(ActionEnums::EXPORT_TO_BITMAP_FILE);
}


void CQPasteWnd::OnUpdateImportExportclipBitmap(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::EXPORT_TO_BITMAP_FILE);
}

void CQPasteWnd::OnMenuWildcardsearch()
{
	CGetSetOptions::SetSimpleTextSearch(FALSE);
	CGetSetOptions::SetRegExTextSearch(FALSE);
}

void CQPasteWnd::OnMenuSavecurrentclipboard()
{
	DoAction(ActionEnums::SAVE_CURRENT_CLIPBOARD);
}


void CQPasteWnd::OnUpdateMenuSavecurrentclipboard(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::SAVE_CURRENT_CLIPBOARD);
}


void CQPasteWnd::OnCliporderMoveup()
{
	DoAction(ActionEnums::MOVE_CLIP_UP);
}

void CQPasteWnd::OnUpdateCliporderMoveup(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::MOVE_CLIP_UP);
}

void CQPasteWnd::OnCliporderMovedown()
{
	DoAction(ActionEnums::MOVE_CLIP_DOWN);
}

void CQPasteWnd::OnUpdateCliporderMovedown(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::MOVE_CLIP_DOWN);
}

void CQPasteWnd::OnCliporderMovetotop()
{
	DoAction(ActionEnums::MOVE_CLIP_TOP);
}

void CQPasteWnd::OnUpdateCliporderMovetotop(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::MOVE_CLIP_TOP);
}

void CQPasteWnd::OnMenuFilteron()
{
	DoAction(ActionEnums::FILTER_ON_SELECTED_CLIP);
}

void CQPasteWnd::OnUpdateMenuFilteron(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::FILTER_ON_SELECTED_CLIP);
}

void CQPasteWnd::OnMenuGoToEntry()
{
	int firstSelectedId = 0;
	const bool hasFirstSelectedId = m_lstHeader.GetFirstSelectionItemData(firstSelectedId);
	if (!hasFirstSelectedId)
	{
		return;
	}

	long targetID = firstSelectedId;

	long targetParent = -1;
	bool found = false;
	try
	{
		CppSQLite3Query q = theApp.m_db.execQueryEx(
			_T("SELECT lParentID FROM Main WHERE lID = %d"),
			targetID);
		if (!q.eof())
		{
			targetParent = q.getIntField(_T("lParentID"));
			found = true;
		}
	}
	catch (CppSQLite3Exception&)
	{
	}

	if (!found)
	{
		return;
	}
	theApp.m_FocusID = static_cast<int>(targetID);
	if (m_bShowStarredClips)
		LeaveGroupForGlobalView();

	if (!m_bShowStarredClips && theApp.m_GroupID != targetParent)
	{
		if (targetParent >= 0)
		{
			CClip group;
			if (!group.LoadMainTable(targetParent) || !group.m_bIsGroup)
				return;
			theApp.ClearOldGroupState();
			theApp.m_GroupID = targetParent;
			theApp.m_GroupParentID = group.m_parentId;
			theApp.m_GroupText = group.m_Desc;
		}
		else
			LeaveGroupForGlobalView();
	}

	m_bHandleSearchTextChange = false;
	m_search.SetWindowText(_T(""));
	m_bHandleSearchTextChange = true;

	ARRAY target;
	target.Add(targetID);
	FillList(_T(""), &target, targetID, true);
}

void CQPasteWnd::OnUpdateMenuGoToEntry(CCmdUI* pCmdUI)
{
	CString csSearch;
	m_search.GetWindowText(csSearch);
	pCmdUI->Enable(!csSearch.IsEmpty());
}

void CQPasteWnd::OnAlwaysOnTopClicked()
{
	DoAction(ActionEnums::TOGGLESHOWPERSISTANT);
}


void CQPasteWnd::OnSpecialpasteUppercase()
{
	DoAction(ActionEnums::PASTE_UPPER_CASE);
}


void CQPasteWnd::OnUpdateSpecialpasteUppercase(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::PASTE_UPPER_CASE);
}


void CQPasteWnd::OnSpecialpasteLowercase()
{
	DoAction(ActionEnums::PASTE_LOWER_CASE);
}


void CQPasteWnd::OnUpdateSpecialpasteLowercase(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::PASTE_LOWER_CASE);
}


void CQPasteWnd::OnSpecialpasteCapitalize()
{
	DoAction(ActionEnums::PASTE_CAPITALiZE);
}

void CQPasteWnd::OnUpdateSpecialpasteCapitalize(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::PASTE_CAPITALiZE);
}


void CQPasteWnd::OnSpecialpasteSentence()
{
	DoAction(ActionEnums::PASTE_SENTENCE_CASE);
}


void CQPasteWnd::OnUpdateSpecialpasteSentence(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::PASTE_SENTENCE_CASE);
}

void CQPasteWnd::OnSystemButton()
{
	m_lstHeader.HidePopup(true);

	POINT pp;
	CMenu cmPopUp;
	CMenu* cmSubMenu = NULL;

	GetCursorPos(&pp);
	if (cmPopUp.LoadMenu(IDR_QUICK_PASTE_SYSTEM_MENU) != 0)
	{
		cmSubMenu = cmPopUp.GetSubMenu(0);
		if (!cmSubMenu)
		{
			return;
		}

		if (CGetSetOptions::GetShowStartupMessage())
		{
			cmSubMenu->CheckMenuItem(ID_FIRST_SHOWSTARTUPMESSAGE, MF_CHECKED);
		}

		AddShowStarredClipsMenuItem(cmSubMenu);

		theApp.m_Language.UpdateRightClickMenu(cmSubMenu);

		SetMenuChecks(cmSubMenu);

		cmSubMenu->TrackPopupMenu(TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RIGHTBUTTON, pp.x, pp.y, this, NULL);
	}
}

void CQPasteWnd::OnSpecialpasteRemovelinefeeds()
{
	DoAction(ActionEnums::PASTE_REMOVE_LINE_FEEDS);
}


void CQPasteWnd::OnUpdateSpecialpasteRemovelinefeeds(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::PASTE_REMOVE_LINE_FEEDS);
}


void CQPasteWnd::OnSpecialpastePaste()
{
	DoAction(ActionEnums::PASTE_ADD_ONE_LINE_FEED);
}


void CQPasteWnd::OnUpdateSpecialpastePaste(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::PASTE_ADD_ONE_LINE_FEED);
}


void CQPasteWnd::OnSpecialpastePaste32919()
{
	DoAction(ActionEnums::PASTE_ADD_TWO_LINE_FEEDS);
}

void CQPasteWnd::OnUpdateSpecialpastePaste32919(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::PASTE_ADD_TWO_LINE_FEEDS);
}


void CQPasteWnd::OnSpecialpasteTypoglycemia()
{
	DoAction(ActionEnums::PASTE_TYPOGLYCEMIA);
}

void CQPasteWnd::OnUpdateSpecialpasteTypoglycemia(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::PASTE_TYPOGLYCEMIA);
}

void CQPasteWnd::OnNMClickList1(NMHDR* pNMHDR, LRESULT* pResult)
{
	CString csText;
	m_search.GetWindowText(csText);
	if (csText == _T("crash"))
	{
		if (CONTROL_PRESSED)
		{
			if (GetKeyState(VK_SHIFT) & 0x8000)
			{
				raise(SIGSEGV);
			}
		}
	}

	LPNMITEMACTIVATE pNMItemActivate = reinterpret_cast<LPNMITEMACTIVATE>(pNMHDR);
	MSG msg;
	msg.lParam = 0;
	msg.wParam = VK_MOUSE_CLICK;
	msg.message = WM_KEYDOWN;
	if (CheckActions(&msg) == false)
	{
	}
	*pResult = 0;
}


void CQPasteWnd::OnNMDblclkList1(NMHDR* pNMHDR, LRESULT* pResult)
{
	LPNMITEMACTIVATE pNMItemActivate = reinterpret_cast<LPNMITEMACTIVATE>(pNMHDR);

	MSG msg;
	msg.lParam = 0;
	msg.wParam = VK_MOUSE_DOUBLE_CLICK;
	msg.message = WM_KEYDOWN;
	if (CheckActions(&msg) == false)
	{
	}

	*pResult = 0;
}


void CQPasteWnd::OnNMRClickList1(NMHDR* pNMHDR, LRESULT* pResult)
{
	LPNMITEMACTIVATE pNMItemActivate = reinterpret_cast<LPNMITEMACTIVATE>(pNMHDR);
	MSG msg;
	msg.lParam = 0;
	msg.wParam = VK_MOUSE_RIGHT_CLICK;
	msg.message = WM_KEYDOWN;
	if (CheckActions(&msg) == false)
	{
	}
	*pResult = 0;
}

void CQPasteWnd::OnNMRDblclkList1(NMHDR* pNMHDR, LRESULT* pResult)
{
	LPNMITEMACTIVATE pNMItemActivate = reinterpret_cast<LPNMITEMACTIVATE>(pNMHDR);

	*pResult = 0;
}

void CQPasteWnd::OnQuickoptionsShowtextforfirsttencopyhotkeys()
{
	DoAction(ActionEnums::CONFIG_SHOW_FIRST_TEN_TEXT);
}


void CQPasteWnd::OnUpdateQuickoptionsShowtextforfirsttencopyhotkeys(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::CONFIG_SHOW_FIRST_TEN_TEXT);
}


void CQPasteWnd::OnQuickoptionsShowindicatoracliphasbeenpasted()
{
	DoAction(ActionEnums::CONFIG_SHOW_CLIP_WAS_PASTED);
}

void CQPasteWnd::OnUpdateQuickoptionsShowindicatoracliphasbeenpasted(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::CONFIG_SHOW_CLIP_WAS_PASTED);
}


void CQPasteWnd::OnGroupsTogglelastgroup()
{
	DoAction(ActionEnums::TOGGLE_LAST_GROUP_TOGGLE);
}


void CQPasteWnd::OnUpdateGroupsTogglelastgroup(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::TOGGLE_LAST_GROUP_TOGGLE);
}


void CQPasteWnd::OnSpecialpastePaste32927()
{
	DoAction(ActionEnums::PASTE_ADD_CURRENT_TIME);
}


void CQPasteWnd::OnUpdateSpecialpastePaste32927(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::PASTE_ADD_CURRENT_TIME);
}


void CQPasteWnd::OnMenuGlobalhotkeys32933()
{
	DoAction(ActionEnums::GLOBAl_HOTKEYS);
}

void CQPasteWnd::OnUpdateMenuGlobalhotkeys32933(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::GLOBAl_HOTKEYS);
}


void CQPasteWnd::OnMenuDeleteclipdata32934()
{
	DoAction(ActionEnums::DELETE_CLIP_DATA);
}



void CQPasteWnd::OnUpdateMenuDeleteclipdata32934(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::DELETE_CLIP_DATA);
}



void CQPasteWnd::OnMenuImportclip32935()
{
	DoAction(ActionEnums::IMPORT_CLIP);
}

void CQPasteWnd::OnUpdateMenuImportclip32935(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::IMPORT_CLIP);
}

void CQPasteWnd::OnMenuNewclip32937()
{
	DoAction(ActionEnums::NEWCLIP);
}

void CQPasteWnd::OnUpdateMenuNewclip32937(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::NEWCLIP);
}

LRESULT CQPasteWnd::OnSearchFocused(WPARAM wParam, LPARAM lParam)
{
	m_lstHeader.HidePopup(true);

	return TRUE;
}

#include <ShellScalingApi.h>


LRESULT CQPasteWnd::OnDpiChanged(WPARAM wParam, LPARAM lParam)
{
	ARRAY Indexs;
	m_lstHeader.GetSelectionIndexes(Indexs);
	if (Indexs.GetCount() <= 0)
	{
		Indexs.Add(0);
	}
	int c = m_lstHeader.GetItemCount();
	m_applyingSelectionRestore = true;
	m_lstHeader.SetItemCountEx(0);

	int dpi = HIWORD(wParam);
	m_DittoWindow.OnDpiChanged(this, dpi);

	//RECT* const prcNewWindow = (RECT*)lParam;
	CRect r(*(RECT*)lParam);
	if (CGetSetOptions::m_bEnsureEntireWindowCanBeSeen)
	{
		EnsureWindowVisible(&r);
	}

	SetWindowPos(NULL, r.left, r.top, r.Width(), r.Height(), SWP_NOZORDER | SWP_NOACTIVATE);

	log(StrF(_T("CQPasteWnd::OnDpiChanged dpi: %d width: %d, height: %d"), dpi, r.Width(), r.Height()));

	m_systemMenu.Reset();
	m_systemMenu.LoadStdImageDPI(m_DittoWindow.m_dpi.GetDPI(), system_menu_2_24, system_menu_2_30, system_menu_2_36, system_menu_2_42, system_menu_2_48, _T("PNG"), system_menu_54, system_menu_60, system_menu_66, system_menu_72, system_menu_78, system_menu_84);

	m_BackButton.Reset();
	m_BackButton.LoadStdImageDPI(m_DittoWindow.m_dpi.GetDPI(), return_16, return_20, return_24, return_28, return_32, _T("PNG"));

	m_ShowGroupsFolderBottom.Reset();
	m_ShowGroupsFolderBottom.LoadStdImageDPI(m_DittoWindow.m_dpi.GetDPI(), open_folder_24, open_folder_30, open_folder_36, open_folder_42, open_folder_48, _T("PNG"), open_folder_54, open_folder_60, open_folder_66, open_folder_72, open_folder_78, open_folder_84);

	m_search.OnDpiChanged();
	m_lstHeader.OnDpiChanged();

	// The chip row and the sidebar cache their geometry and recompute it lazily;
	// their m_windowDpi now points at the new dpi, so drop the caches explicitly
	// (MoveControls below may move them by zero pixels, which sends no WM_SIZE).
	m_chipBar.InvalidateLayout();
	m_sidebar.InvalidateLayout();

	UpdateFont();
	this->SetLinesPerRow(CGetSetOptions::GetLinesPerRow(), true, false);

	MoveControls();

	m_lstHeader.SetItemCountEx(c);
	m_lstHeader.SetListPos(Indexs[0]);
	m_applyingSelectionRestore = false;

	InvalidateNc();
	this->Invalidate();
	m_lstHeader.RefreshVisibleRows();
	this->RedrawWindow();

	return TRUE;
}

void CQPasteWnd::OnCliporderReplacetopstickyclip()
{
	DoAction(ActionEnums::REPLACE_TOP_STICKY_CLIP);
}

void CQPasteWnd::OnUpdateCliporderReplacetopstickyclip(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::REPLACE_TOP_STICKY_CLIP);
}


void CQPasteWnd::OnSendtoPromptforname()
{
	DoAction(ActionEnums::PROMPT_SEND_TO_FRIEND);
}

void CQPasteWnd::OnUpdateSendtoPromptforname(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::PROMPT_SEND_TO_FRIEND);
}


void CQPasteWnd::OnImportImportcopiedfile()
{
	DoAction(ActionEnums::SAVE_CF_HDROP_FIlE_DATA);
}

void CQPasteWnd::OnUpdateImportImportcopiedfile(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::SAVE_CF_HDROP_FIlE_DATA);
}

void CQPasteWnd::OnCustomSendToFriend(UINT idIn)
{
	bool showDlg = false;
	CString ip_name = m_customFriendsHelper.GetSendTo(idIn, showDlg);
	if (showDlg)
	{
		DoAction(ActionEnums::PROMPT_SEND_TO_FRIEND);
	}
	else if (ip_name != _T(""))
	{
		SendToFriendbyPos(0, ip_name);
	}
}

void CQPasteWnd::OnCliporderMovetolast()
{
	DoAction(ActionEnums::MOVE_CLIP_LAST);
}


void CQPasteWnd::OnUpdateCliporderMovetolast(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::MOVE_CLIP_LAST);
}


void CQPasteWnd::OnSpecialpastePasteDontUpdateOrder()
{
	DoAction(ActionEnums::PASTE_DONT_MOVE_CLIP);
}


void CQPasteWnd::OnUpdateOnSpecialPasteDontUpdateOrder(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::PASTE_DONT_MOVE_CLIP);
}


void CQPasteWnd::OnSpecialpasteTrim()
{
	DoAction(ActionEnums::PASTE_TRIM_WHITE_SPACE);
}


void CQPasteWnd::OnSpecialpastePosixifyPaths()
{
	DoAction(ActionEnums::PASTE_POSIXIFY_PATHS);
}


void CQPasteWnd::OnUpdateSpecialpasteTrim(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::PASTE_TRIM_WHITE_SPACE);
}

void CQPasteWnd::OnUpdateSpecialPosixifyPaths(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::PASTE_POSIXIFY_PATHS);
}

void CQPasteWnd::OnMenuTransparencyNone()
{
	DoAction(ActionEnums::TRANSPARENCY_NONE);
}

void CQPasteWnd::OnUpdateTransparencyNone(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::TRANSPARENCY_NONE);
}

void CQPasteWnd::OnMenuTransparency5()
{
	DoAction(ActionEnums::TRANSPARENCY_5);
}

void CQPasteWnd::OnUpdateTransparency5(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::TRANSPARENCY_5);
}

void CQPasteWnd::OnMenuTransparency10()
{
	DoAction(ActionEnums::TRANSPARENCY_10);
}

void CQPasteWnd::OnUpdateTransparency10(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::TRANSPARENCY_10);
}

void CQPasteWnd::OnMenuTransparency15()
{
	DoAction(ActionEnums::TRANSPARENCY_15);
}

void CQPasteWnd::OnUpdateTransparency15(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::TRANSPARENCY_15);
}

void CQPasteWnd::OnMenuTransparency20()
{
	DoAction(ActionEnums::TRANSPARENCY_20);
}

void CQPasteWnd::OnUpdateTransparency20(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::TRANSPARENCY_20);
}

void CQPasteWnd::OnMenuTransparency25()
{
	DoAction(ActionEnums::TRANSPARENCY_25);
}

void CQPasteWnd::OnUpdateTransparency25(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::TRANSPARENCY_25);
}

void CQPasteWnd::OnMenuTransparency30()
{
	DoAction(ActionEnums::TRANSPARENCY_30);
}

void CQPasteWnd::OnUpdateTransparency30(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::TRANSPARENCY_30);
}

void CQPasteWnd::OnTransparency35()
{
	DoAction(ActionEnums::TRANSPARENCY_35);
}

void CQPasteWnd::OnUpdateTransparency35(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::TRANSPARENCY_35);
}

void CQPasteWnd::OnMenuTransparency40()
{
	DoAction(ActionEnums::TRANSPARENCY_40);
}

void CQPasteWnd::OnUpdateTransparency40(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::TRANSPARENCY_40);
}

bool CQPasteWnd::DoActionToggleTransparency()
{
	CGetSetOptions::SetEnableTransparency(!CGetSetOptions::GetEnableTransparency());
	SetCurrentTransparency();

	return true;
}

bool CQPasteWnd::DoActionIncreaseTransparency()
{
	int current = CGetSetOptions::GetTransparencyPercent();
	current += 5;
	current = min(current, 100);
	SetTransparency(current);

	return true;
}

bool CQPasteWnd::DoActionDecreaseTransparency()
{
	int current = CGetSetOptions::GetTransparencyPercent();
	current -= 5;
	current = max(current, 0);
	SetTransparency(current);

	return true;
}

bool CQPasteWnd::DoActionEmailTo()
{
	CWaitCursor wait;

	CClipIDs IDs;
	if (!m_lstHeader.GetSelectionItemData(IDs, true))
		return false;

	CClip clip;

	if (IDs.GetCount() > 1)
	{
		CStringA SepA = CTextConvert::UnicodeToAnsi(CGetSetOptions::GetMultiPasteSeparator());
		CStringW SepW = CGetSetOptions::GetMultiPasteSeparator();

		CHTMLFormatAggregator Html(SepA);
		if (IDs.AggregateData(Html, theApp.m_HTML_Format, CGetSetOptions::m_bMultiPasteReverse, false))
		{
			CClipFormat cf(theApp.m_HTML_Format, Html.GetHGlobal());
			clip.m_Formats.Add(cf);
			//clip.m_Formats now owns the global data
			cf.m_autoDeleteData = false;
		}

		CCF_UnicodeTextAggregator CFUnicodeText(SepW);
		if (IDs.AggregateData(CFUnicodeText, CF_UNICODETEXT, CGetSetOptions::m_bMultiPasteReverse, false))
		{
			CClipFormat cf(CF_UNICODETEXT, CFUnicodeText.GetHGlobal());
			clip.m_Formats.Add(cf);
			//clip.m_Formats now owns the global data
			cf.m_autoDeleteData = false;
		}
		else
		{

			CCF_TextAggregator CFText(SepA);
			if (IDs.AggregateData(CFText, CF_TEXT, CGetSetOptions::m_bMultiPasteReverse, false))
			{
				CClipFormat cf(CF_TEXT, CFText.GetHGlobal());
				clip.m_Formats.Add(cf);
				//clip.m_Formats now owns the global data
				cf.m_autoDeleteData = false;
			}
		}
	}
	else
	{
		clip.LoadFormats(IDs[0], false, false);
	}

	CString path = CGetSetOptions::GetPath(PATH_DRAG_FILES);
	CreateDirectory(path, NULL);
	int dragId = CGetSetOptions::GetDragId();
	int origDragId = dragId;

	CString subject;
	CString body;
	CString attachment;

	CClipFormat* html = clip.m_Formats.FindFormat(theApp.m_HTML_Format);
	if (html != NULL)
	{
		CString file;
		file.Format(_T("%shtml_%d.html"), path, dragId++);

		clip.WriteTextToHtmlFile(file);

		attachment = file;
	}
	else
	{
		CString text = clip.GetUnicodeTextFormat();
		if (text == _T(""))
		{
			text = clip.GetCFTextTextFormat();
		}

		if (text != _T(""))
		{
			body = text;
			subject = text.Left(30);
		}
		else
		{
			CClipFormat* png = NULL;
			CClipFormat* dib = clip.m_Formats.FindFormat(CF_DIB);
			if (dib == NULL)
			{
				png = clip.m_Formats.FindFormat(theApp.m_PNG_Format);
			}

			if (png != NULL ||
				dib != NULL)
			{
				CString file;
				file.Format(_T("%simage_%d.png"), path, dragId++);

				clip.WriteImageToFile(file);

				CString fileWrapper;
				fileWrapper.Format(_T("%shtml_%d.html"), path, dragId++);

				CFile f;
				if (f.Open(fileWrapper, CFile::modeWrite | CFile::modeCreate))
				{
					CString html;
					html.Format(_T("<html><img src=\"%s\"></html>"), file);

					CStringA convToUtf8 = CTextConvert::UnicodeToUTF8(html);
					f.Write(convToUtf8.GetBuffer(), convToUtf8.GetLength());

					f.Close();
				}

				attachment = fileWrapper;
			}
		}
	}

	if (subject != _T("") ||
		body != _T("") ||
		attachment != _T(""))
	{
		SendMail::Send(subject, body, attachment);
	}

	if (dragId != origDragId)
	{
		CGetSetOptions::SetDragId(dragId);
	}

	return true;
}

bool CQPasteWnd::DoActionGmail()
{
	CWaitCursor wait;

	CClipIDs IDs;
	if (!m_lstHeader.GetSelectionItemData(IDs, true))
		return false;

	CClip clip;

	if (IDs.GetCount() > 1)
	{
		CStringW SepW = CGetSetOptions::GetMultiPasteSeparator();
		CCF_UnicodeTextAggregator CFUnicodeText(SepW);
		if (IDs.AggregateData(CFUnicodeText, CF_UNICODETEXT, CGetSetOptions::m_bMultiPasteReverse, false))
		{
			CClipFormat cf(CF_UNICODETEXT, CFUnicodeText.GetHGlobal());
			clip.m_Formats.Add(cf);
			//clip.m_Formats now owns the global data
			cf.m_autoDeleteData = false;
		}
		else
		{
			CStringA SepA = CTextConvert::UnicodeToAnsi(CGetSetOptions::GetMultiPasteSeparator());
			CCF_TextAggregator CFText(SepA);
			if (IDs.AggregateData(CFText, CF_TEXT, CGetSetOptions::m_bMultiPasteReverse, false))
			{
				CClipFormat cf(CF_TEXT, CFText.GetHGlobal());
				clip.m_Formats.Add(cf);
				//clip.m_Formats now owns the global data
				cf.m_autoDeleteData = false;
			}
		}
	}
	else
	{
		clip.LoadFormats(IDs[0], true, false);
	}

	CString text = clip.GetUnicodeTextFormat();
	if (text == _T(""))
	{
		text = clip.GetCFTextTextFormat();
	}

	if (text != _T(""))
	{
		CString link;
		text.Replace(_T("\r\n"), _T("%0D%0A"));
		CString en = InternetEncode(text);

		link.Format(_T("https://mail.google.com/mail/u/0/?view=cm&body=%s"), en);

		CHyperLink::GotoURL(link, SW_SHOW);
	}

	return true;
}

void CQPasteWnd::RefreshScrollBarColors()
{
	m_modernScrollBar.SetColors(
		CGetSetOptions::m_Theme.GetTokenSnapshot().scrollBarTrack,
		CGetSetOptions::m_Theme.GetTokenSnapshot().scrollBarThumb,
		CGetSetOptions::m_Theme.GetTokenSnapshot().scrollBarThumbHover
	);
	m_modernScrollBarHorz.SetColors(
		CGetSetOptions::m_Theme.GetTokenSnapshot().scrollBarTrack,
		CGetSetOptions::m_Theme.GetTokenSnapshot().scrollBarThumb,
		CGetSetOptions::m_Theme.GetTokenSnapshot().scrollBarThumbHover
	);
}

void CQPasteWnd::RefreshThemeColors()
{
	UpdateThemeFonts();
	m_chipBar.InvalidateLayout();
	m_sidebar.InvalidateLayout();
	m_GroupTree.RefreshThemeColors();

	// Refresh caption bar colors
	SetCaptionColorActive(CGetSetOptions::m_bShowPersistent, theApp.GetConnectCV());
	SetCaptionOn(CGetSetOptions::GetCaptionPos(), true, CGetSetOptions::m_Theme.GetCaptionSize(), CGetSetOptions::m_Theme.GetCaptionFontSize());
	
	// Refresh scrollbar colors
	RefreshScrollBarColors();
	
	// Force repaint of the entire window including non-client area
	SetWindowPos(NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
	RedrawWindow(NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN | RDW_FRAME);
}

bool CQPasteWnd::DoActionEmailToAttachExport()
{
	CWaitCursor wait;

	CClipIDs IDs;
	if (!m_lstHeader.GetSelectionItemData(IDs, true))
		return false;

	CString path = CGetSetOptions::GetPath(PATH_DRAG_FILES);
	CreateDirectory(path, NULL);
	int dragId = CGetSetOptions::GetDragId();
	int origDragId = dragId;

	CString file;
	file.Format(_T("%sexport_%d.dto"), path, dragId++);

	IDs.Export(file);

	SendMail::Send(_T(""), _T(""), file);

	return true;
}

bool CQPasteWnd::DoActionEmailToAttachContent()
{
	CString path = CGetSetOptions::GetPath(PATH_DRAG_FILES);
	CreateDirectory(path, NULL);

	CClipIDs clipIds;
	if (!m_lstHeader.GetSelectionItemData(clipIds, true))
		return false;

	int dragId = CGetSetOptions::GetDragId();
	int origDragId = dragId;

	CStringArray fileList;

	for (int i = 0; i < clipIds.GetCount(); i++)
	{
		CClip fileClip;
		fileClip.LoadFormats(clipIds[i]);

		CClipFormat* unicodeText = fileClip.m_Formats.FindFormat(CF_UNICODETEXT);
		if (unicodeText)
		{
			CString file;
			file.Format(_T("%stext_%d.txt"), path, dragId++);

			fileClip.WriteTextToFile(file, TRUE, FALSE, FALSE);
			fileList.Add(file);
		}
		else
		{
			CClipFormat* asciiText = fileClip.m_Formats.FindFormat(CF_TEXT);
			if (asciiText)
			{
				CString file;
				file.Format(_T("%stext_%d.txt"), path, dragId++);

				fileClip.WriteTextToFile(file, FALSE, TRUE, FALSE);
				fileList.Add(file);
			}
			else
			{
				CClipFormat* png = NULL;
				CClipFormat* bitmap = fileClip.m_Formats.FindFormat(CF_DIB);
				if (bitmap == NULL)
				{
					png = fileClip.m_Formats.FindFormat(theApp.m_PNG_Format);
				}

				if (bitmap != NULL ||
					png != NULL)
				{
					CString file;
					file.Format(_T("%simage_%d.png"), path, dragId++);

					if (fileClip.WriteImageToFile(file))
					{
						fileList.Add(file);
					}
				}
			}
		}

		//couldn't get SendMail::Send to support multiple files
		break;
	}

	if (fileList.GetCount() > 0)
	{
		SendMail::Send(_T(""), _T(""), fileList[0]);
	}

	if (dragId != origDragId)
	{
		CGetSetOptions::SetDragId(dragId);
	}

	return true;
}

bool CQPasteWnd::DoActionSlugify()
{
	if (::GetFocus() == m_lstHeader.GetSafeHwnd())
	{
		CSpecialPasteOptions pasteOptions;
		pasteOptions.m_pasteSlugify = true;
		OpenSelection(pasteOptions);
		return true;
	}

	return false;
}

bool CQPasteWnd::DoRefreshList()
{
	theApp.m_FocusID = -1;

	CString csText;
	m_search.GetWindowText(csText);

	FillList(csText);

	return true;
}

bool CQPasteWnd::DoDeleteAllNonUsedClips()
{
	bool bStartValue = m_bHideWnd;
	m_bHideWnd = false;

	int nRet = MessageBox(theApp.m_Language.GetString("Delete_All_Non_Used_Clips", "Delete all clips that are not groups, in groups, marked as never auto delete, has a shortcut key or marked as sticky.\r\n\r\nThis cannot be undone."), _T("Ditto"), MB_OKCANCEL | MB_TOPMOST);

	m_bHideWnd = bStartValue;
	if (nRet != IDOK)
	{
		return false;
	}

	CWaitCursor wait;

	DeleteNonUsedClips(true);
	FillList();

	ATL::CCritSecLock csLock(m_CritSection.m_sect);
	m_cf_dibCache.clear();
	m_cf_NO_dibCache.clear();
	m_cf_rtfCache.clear();
	m_cf_NO_rtfCache.clear();

	return true;
}

bool CQPasteWnd::DoCopySelection()
{
	ARRAY IDs;
	if (!m_lstHeader.GetSelectionItemData(IDs, true))
	{
		m_lstHeader.RefreshVisibleRows();
		return false;
	}

	INT_PTR count = IDs.GetSize();

	if (count <= 0)
	{
		return FALSE;
	}

	CProcessPaste paste;

	//Don't send the paste just load it into memory
	paste.m_bSendPaste = false;

	if (count > 1)
		paste.GetClipIDs().Copy(IDs);
	else
		paste.GetClipIDs().Add(IDs[0]);

	paste.m_updateClipOrderOnPaste = CGetSetOptions::GetUpdateClipOrderOnCtrlC() != FALSE;
	paste.m_pastedFromGroup = OrderGroupId() >= 0;

	paste.DoPaste();

	return TRUE;
}

void CQPasteWnd::SetTransparency(int percent)
{
	if (percent > 0)
	{
		CGetSetOptions::SetTransparencyPercent(percent);
		CGetSetOptions::SetEnableTransparency(TRUE);

		m_Alpha.SetTransparent(TRUE);

		float fPercent = percent / (float)100.0;

		m_Alpha.SetOpacity(OPACITY_MAX - (int)(fPercent * OPACITY_MAX));
	}
	else
	{
		CGetSetOptions::SetEnableTransparency(FALSE);
		m_Alpha.SetTransparent(FALSE);
	}
}

void CQPasteWnd::SetCurrentTransparency()
{
	//Set the transparency
	if (CGetSetOptions::GetEnableTransparency())
	{
		m_Alpha.SetTransparent(TRUE);

		float fPercent = CGetSetOptions::GetTransparencyPercent() / (float)100.0;

		m_Alpha.SetOpacity(OPACITY_MAX - (int)(fPercent * OPACITY_MAX));
	}
	else
	{
		m_Alpha.SetTransparent(FALSE);
	}
}

void CQPasteWnd::OnTransparencyIncrease()
{
	DoAction(ActionEnums::TRANSPARENCY_INCREASE);
}


void CQPasteWnd::OnUpdateTransparencyIncrease(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::TRANSPARENCY_INCREASE);
}


void CQPasteWnd::OnTransparencyDecrease()
{
	DoAction(ActionEnums::TRANSPARENCY_DECREASE);
}


void CQPasteWnd::OnUpdateTransparencyDecrease(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::TRANSPARENCY_DECREASE);
}


void CQPasteWnd::OnTransparencyToggle()
{
	DoAction(ActionEnums::TRANSPARENCY_TOGGLE);
}


void CQPasteWnd::OnUpdateTransparencyToggle(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::TRANSPARENCY_TOGGLE);
}

void CQPasteWnd::OnImportEmailto()
{
	DoAction(ActionEnums::EMAILTO_BODY);
}

void CQPasteWnd::OnUpdateImportEmailto(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::EMAILTO_BODY);
}


void CQPasteWnd::OnImportGmail()
{
	DoAction(ActionEnums::GMAIL);
}


void CQPasteWnd::OnUpdateImportGmail(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::GMAIL);
}


void CQPasteWnd::OnImportEmailtoasattachment()
{
	DoAction(ActionEnums::EMAILTO_ATTACH_EXPORT);
}


void CQPasteWnd::OnUpdateImportEmailtoasattachment(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::EMAILTO_ATTACH_EXPORT);
}


void CQPasteWnd::OnSpecialpasteSlugify()
{
	DoAction(ActionEnums::SLUGIFY);
}

void CQPasteWnd::OnUpdateSpecialpasteSlugify(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::SLUGIFY);
}


void CQPasteWnd::OnImportEmailContentAttach()
{
	DoAction(ActionEnums::EMAILTO_ATTACH_CONTENT);
}


void CQPasteWnd::OnUpdateImportEmailContentAttach(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::EMAILTO_ATTACH_CONTENT);
}


void CQPasteWnd::OnSpecialpasteTogglecase()
{
	DoAction(ActionEnums::INVERT_CASE);
}


void CQPasteWnd::OnUpdateSpecialpasteTogglecase(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::INVERT_CASE);
}


void CQPasteWnd::OnFirstShowstartupmessage()
{
	BOOL existing = CGetSetOptions::GetShowStartupMessage();
	CGetSetOptions::SetShowStartupMessage(!existing);
}


void CQPasteWnd::OnFirstRestoreDb()
{
	theApp.m_pMainFrame->PostMessage(WM_RESTORE_DB, 0, 0);
}

void CQPasteWnd::OnFirstBackupDb()
{
	theApp.m_pMainFrame->PostMessage(WM_BACKUP_DB, 0, 0);
}

void CQPasteWnd::OnMenuDeleteallnonusedclips()
{
	DoAction(ActionEnums::DELETE_ALL_NON_USED_CLIPS);
}

void CQPasteWnd::OnUpdateMenuDeleteallnonusedclips(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::DELETE_ALL_NON_USED_CLIPS);
}

void CQPasteWnd::OnImportSetdragfilename()
{
	DoAction(ActionEnums::SET_DRAG_FILE_NAME);
}

void CQPasteWnd::OnUpdateImportSetdragfilename(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::SET_DRAG_FILE_NAME);
}

void CQPasteWnd::OnSpecialpasteCamelcase()
{
	DoAction(ActionEnums::PASTE_CAMEL_CASE);
}

void CQPasteWnd::OnUpdateSpecialpasteCamelcase(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::PASTE_CAMEL_CASE);
}

void CQPasteWnd::OnSpecialpasteMultipleImagesHorz()
{
	DoAction(ActionEnums::PASTE_MULTI_IMAGE_HORIZONTAL);
}

void CQPasteWnd::OnUpdateSpecialpasteMultipleImagesHorz(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::PASTE_MULTI_IMAGE_HORIZONTAL);
}

void CQPasteWnd::OnSpecialpasteMultipleImagesVert()
{
	DoAction(ActionEnums::PASTE_MULTI_IMAGE_VERTICAL);
}

void CQPasteWnd::OnUpdateSpecialpasteMultipleImagesVert(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::PASTE_MULTI_IMAGE_VERTICAL);
}

void CQPasteWnd::OnSpecialpasteAsciitextonly()
{
	DoAction(ActionEnums::ASCII_TEXT_ONLY);
}


void CQPasteWnd::OnUpdateSpecialpasteAsciitextonly(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::ASCII_TEXT_ONLY);
}

void CQPasteWnd::OnImportExporttowebsearch()
{
	DoAction(ActionEnums::EXPORT_TO_WEB_SEARCH);
}

void CQPasteWnd::OnUpdateImportExporttowebsearch(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::EXPORT_TO_WEB_SEARCH);
}

void CQPasteWnd::OnSpecialpastePastenewguid()
{
	DoAction(ActionEnums::GENERATE_GUID);
}

void CQPasteWnd::OnUpdateSpecialpastePastenewguid(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::GENERATE_GUID);
}

void CQPasteWnd::OnSpecialpastePasteAsImage()
{
	DoAction(ActionEnums::PASTE_AS_IMAGE);
}

void CQPasteWnd::OnUpdateSpecialpastePasteAsImage(CCmdUI* pCmdUI)
{
	if (!pCmdUI->m_pMenu)
	{
		return;
	}

	UpdateMenuShortCut(pCmdUI, ActionEnums::PASTE_AS_IMAGE);
}
