/* AbiSource Application Framework
 * Copyright (C) 1998 AbiSource, Inc.
 * 
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 * 
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 * 
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  
 * 02110-1301 USA.
 */
 

#include <glib/gstdio.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <errno.h>
#include <fcntl.h>
#ifdef G_OS_WIN32
#include <windows.h>
#else
#include <sys/file.h>
#endif

#include <algorithm>
#include <string>
#include "ut_types.h"
#include "ut_assert.h"
#include "ut_debugmsg.h"
#include "ut_vector.h"
#include "ut_std_string.h"
#include "ut_growbuf.h"
#include "ut_timer.h"
#include "ut_go_file.h"
#include "ut_path.h"
#include "ut_xml.h"
#include "xap_App.h"
#include "xap_Frame.h"
#include "xap_FrameImpl.h"
#include "xap_Prefs.h"
#include "xap_ViewListener.h"
#include "ev_EditBinding.h"
#include "ev_EditEventMapper.h"
#include "ev_EditMethod.h"
#include "ev_Menu_Layouts.h"
#include "ev_Menu_Labels.h"
#include "xap_Menu_Layouts.h"
#include "xav_View.h"
#include "xad_Document.h"
#include "xap_Scrollbar_ViewListener.h"
#include "ev_Keyboard.h"
#include "ev_Mouse.h"
#include "ev_Toolbar.h"
#include "ev_Menu.h"
#include "xap_Strings.h"
#include "xap_DialogFactory.h"
#include "xap_Dialog_Id.h"
#include "xap_Dlg_Zoom.h"
#include "xap_Toolbar_Layouts.h"
#include "ut_sleep.h"
#include "ut_asyncwrite.h"
#include <gsf/gsf-input-memory.h>
#include <gsf/gsf-input.h>
#include "../../../wp/impexp/xp/ie_exp.h"

#ifdef _MSC_VER
// MSVC++ warns about using 'this' in initializer list.
#pragma warning(disable: 4355)
#endif

/* ---- autosave stage tracing (idle-freeze telemetry) -------------- */
/* ABINOVA_DEBUG_AUTOSAVE=1 turns on timestamped stage tracing of the
 * recovery-write path: tick, lock, encode, decode gate, enqueue,
 * completion, and the pending-writes wait each announce enter/exit, so
 * a "frozen" report can be narrowed to the stage whose exit line never
 * prints.  UT_WARNINGMSG reaches stderr in release builds too — the
 * switch exists so a user can run a normal build and report where the
 * trace stops. */
static bool s_debugAutosave(void)
{
	static int s_iDebug = -1;
	if (s_iDebug < 0)
	{
		const char * env = getenv("ABINOVA_DEBUG_AUTOSAVE");
		s_iDebug = (env && *env && g_strcmp0(env, "0") != 0) ? 1 : 0;
	}
	return s_iDebug == 1;
}

static void s_autosaveTrace(const char * fmt, ...) ABI_PRINTF_FORMAT(1,2);
static void s_autosaveTrace(const char * fmt, ...)
{
	if (!s_debugAutosave())
		return;
	va_list ap;
	va_start(ap, fmt);
	gchar * msg = g_strdup_vprintf(fmt, ap);
	va_end(ap);
	const gint64 iNow = g_get_monotonic_time();
	UT_WARNINGMSG(("autosave[%lld.%03lld] %s\n",
				   static_cast<long long>(iNow / G_USEC_PER_SEC),
				   static_cast<long long>((iNow / 1000) % 1000),
				   msg ? msg : ""));
	g_free(msg);
}

XAP_Frame::XAP_Frame(XAP_FrameImpl *pFrameImpl)
	: m_pDoc(nullptr),
	  m_pView(nullptr),
	  m_pViewListener(nullptr),
	  m_lid(static_cast<AV_ListenerId>(-1)),
	  m_pScrollObj(nullptr),
	  m_nView(0),
	  m_iUntitled(0),
	  m_pScrollbarViewListener(nullptr),
	  m_lidScrollbarViewListener(static_cast<AV_ListenerId>(-1)),
	  m_zoomType(z_PAGEWIDTH),
	  m_pData(nullptr),
	  m_bHideMenuScroll(false),
	  m_iIdAutoSaveTimer(0),
	  m_iAutoSavePeriod(0),
	  m_stAutoSaveExt(),
	  m_bBackupRunning(false),
	  m_bBackupInProgress(false),
	  m_pBackupDoc(nullptr),
	  m_iBackupSerial(0),
	  m_tBackupTime(0),
	  m_pLastBackupPayload(nullptr),
	  m_isrcId(static_cast<XAP_Toolbar_Id>(0)),
	  m_isrcTBNr(0),
	  m_idestId(static_cast<XAP_Toolbar_Id>(0)),
	  m_idestTBNr(0),
	  m_bisDragging(false),
	  m_bHasDropped(false),
	  m_bHasDroppedTB(false),
	  m_bFirstDraw(false),
	  m_bShowStatusbar(true),
	  m_bShowMenubar(true),
	  m_bIsFrameLocked(false),
	  m_pFrameImpl(pFrameImpl),
	  m_iZoomPercentage(100)
{
	XAP_App::getApp()->rememberFrame(this);
//	UT_DEBUGMSG(("Remembering UnCloned Frame \n"));
//	UT_ASSERT_HARMLESS(0);
}

XAP_Frame::XAP_Frame(XAP_Frame * f)
	: m_pDoc(REFP(f->m_pDoc)),
	m_pView(nullptr),
	m_pViewListener(nullptr),
	m_lid(static_cast<AV_ListenerId>(-1)),
	m_pScrollObj(nullptr),
	m_nView(0),
	m_iUntitled(f->m_iUntitled),
	m_pScrollbarViewListener(nullptr),
	m_lidScrollbarViewListener(static_cast<AV_ListenerId>(-1)),
	m_zoomType(f->m_zoomType),
	m_pData(nullptr),
	m_bHideMenuScroll(f->m_bHideMenuScroll),
	m_iIdAutoSaveTimer(0),
	m_iAutoSavePeriod(f->m_iAutoSavePeriod),
	m_bBackupRunning(false),
	m_bBackupInProgress(false),
	m_pBackupDoc(nullptr),
	m_iBackupSerial(0),
	m_tBackupTime(0),
	m_pLastBackupPayload(nullptr),
	m_isrcId(static_cast<XAP_Toolbar_Id>(0)),
	m_isrcTBNr(0),
	m_idestId(static_cast<XAP_Toolbar_Id>(0)),
	m_idestTBNr(0),
	m_bisDragging(false),
	m_bHasDropped(false),
	m_bHasDroppedTB(false),
	m_bFirstDraw(false),
	m_bShowStatusbar(f->m_bShowStatusbar),
	m_bIsFrameLocked(false),
	m_pFrameImpl(f->m_pFrameImpl->createInstance(this)),
	m_iZoomPercentage(f->m_iZoomPercentage)
{
	XAP_App::getApp()->rememberFrame(this, f);
//	UT_DEBUGMSG(("Remembering Cloned Frame \n"));
//	UT_ASSERT_HARMLESS(0);
}

XAP_Frame::~XAP_Frame(void)
{
	/* if we're auto-saving files and now we're exiting normally
	 * delete/unlink the file — including any recovery write still in
	 * flight on the background writer
	 */
	_discardPendingBackups();
	if (!m_stAutoSaveNamePrevious.empty())
	{
		_removeAutoSaveFile();
	}
	if (m_pLastBackupPayload)
	{
		g_bytes_unref(m_pLastBackupPayload);
		m_pLastBackupPayload = nullptr;
	}

	// only delete the things that we created...
	// I do not like this; we should be deleting all our members,
	// since they are no-one else's bussines (Tomas, Jan 30, 2003)

	if (m_pView)
		m_pView->removeListener(m_lid);


	DELETEP(m_pFrameImpl);

	DELETEP(m_pViewListener);
	DELETEP(m_pView);

	UNREFP(m_pDoc);

	DELETEP(m_pScrollObj);

	DELETEP(m_pScrollbarViewListener);

	if (m_iIdAutoSaveTimer != 0)
	{
		UT_Timer *timer = UT_Timer::findTimer(m_iIdAutoSaveTimer);
		if (timer != nullptr)
		{
			UT_DEBUGMSG(("Stopping Autosave timer [%d]\n", m_iIdAutoSaveTimer));
			timer->stop();
			DELETEP(timer);
		}
		else
		{
			UT_DEBUGMSG(("Autosave Timer [%d] not found\n", m_iIdAutoSaveTimer));
		}
	}
}

/*****************************************************************/
// sequence number tracker for untitled documents

int XAP_Frame::s_iUntitled = 0;	
int XAP_Frame::_getNextUntitledNumber(void)
{
	return ++s_iUntitled;
}

/*****************************************************************/

bool XAP_Frame::initialize(const char * /*szKeyBindingsKey*/, const char * /*szKeyBindingsDefaultValue*/,
						   const char * szMenuLayoutKey, const char * szMenuLayoutDefaultValue,
						   const char * szMenuLabelSetKey, const char * szMenuLabelSetDefaultValue,
						   const char * szToolbarLayoutsKey, const char * szToolbarLayoutsDefaultValue,
						   const char * szToolbarLabelSetKey, const char * szToolbarLabelSetDefaultValue)
{
	XAP_App * pApp = XAP_App::getApp();


	//////////////////////////////////////////////////////////////////
	// select which menu bar we should use
	//////////////////////////////////////////////////////////////////

	std::string menuLayoutName;
	if (pApp->getPrefsValue(szMenuLayoutKey, menuLayoutName) &&
	    !menuLayoutName.empty()) {
		;
	} else {
		menuLayoutName = szMenuLayoutDefaultValue;
	}
	m_pFrameImpl->m_szMenuLayoutName = g_strdup(menuLayoutName.c_str());

	//////////////////////////////////////////////////////////////////
	// select language for menu labels
	//////////////////////////////////////////////////////////////////

	std::string menuLabelSetName;
	if (pApp->getPrefsValue(szMenuLabelSetKey, menuLabelSetName) &&
	    !menuLabelSetName.empty()) {
		;
	} else {
		menuLabelSetName = szMenuLabelSetDefaultValue;
	}
	m_pFrameImpl->m_szMenuLabelSetName = g_strdup(menuLabelSetName.c_str());

	//////////////////////////////////////////////////////////////////
	// select which toolbars we should display
	//////////////////////////////////////////////////////////////////

	std::string toolbarLayouts;
	if (pApp->getPrefsValue(szToolbarLayoutsKey, toolbarLayouts) &&
	    !toolbarLayouts.empty()) {
		;
	} else {
		toolbarLayouts = szToolbarLayoutsDefaultValue;
	}
	// take space-delimited list and call addItem() for each name in the list.

	{
		char * szTemp;
		szTemp = g_strdup(toolbarLayouts.c_str());
		UT_ASSERT(szTemp);
		for (char * p=strtok(szTemp," "); (p); p=strtok(nullptr," "))
		{
			m_pFrameImpl->m_vecToolbarLayoutNames.push_back(p);
		}
		g_free(szTemp);
	}

	//////////////////////////////////////////////////////////////////
	// select language for the toolbar labels.
	// i'm not sure if it would ever make sense to
	// deviate from what we set the menus to, but
	// we can if we have to.
	// all toolbars will have the same language.
	//////////////////////////////////////////////////////////////////

	std::string toolbarLabelSetName;
	if (pApp->getPrefsValue(szToolbarLabelSetKey, toolbarLabelSetName) &&
	    !toolbarLabelSetName.empty()) {
		;
	} else {
		toolbarLabelSetName = szToolbarLabelSetDefaultValue;
	}
	m_pFrameImpl->m_szToolbarLabelSetName = g_strdup(toolbarLabelSetName.c_str());

	//////////////////////////////////////////////////////////////////
	// select the appearance of the toolbar buttons
	//////////////////////////////////////////////////////////////////

	std::string toolbarAppearance;
	pApp->getPrefsValue(XAP_PREF_KEY_ToolbarAppearance, toolbarAppearance);
	UT_ASSERT(!toolbarAppearance.empty());
	m_pFrameImpl->m_szToolbarAppearance = g_strdup(toolbarAppearance.c_str());

	//////////////////////////////////////////////////////////////////
	// select the auto save options
	//////////////////////////////////////////////////////////////////
	std::string stTmp;
	bool autosave = true;

	pApp->getPrefsValue(XAP_PREF_KEY_AutoSaveFileExt, m_stAutoSaveExt);
	pApp->getPrefsValueBool(XAP_PREF_KEY_AutoSaveFile, autosave);

	int iPeriod = atoi(XAP_PREF_DEFAULT_AutoSaveFilePeriod);
	if (pApp->getPrefsValue(XAP_PREF_KEY_AutoSaveFilePeriod, stTmp) && !stTmp.empty())
		iPeriod = atoi(stTmp.c_str());
	setAutoSaveFilePeriod(iPeriod);
	setAutoSaveFile(autosave);

	//////////////////////////////////////////////////////////////////
	// select the default zoom settings
	//////////////////////////////////////////////////////////////////
	pApp->getPrefsValue(XAP_PREF_KEY_ZoomType, stTmp);
	UT_DEBUGMSG(("Zoom type from prefs is %s \n",stTmp.c_str()));
	UT_uint32 iZoom = 100;
	if( g_ascii_strcasecmp( stTmp.c_str(), "100" ) == 0 )
	{
		m_zoomType = z_100;
		iZoom = 100;
	}
	else if( g_ascii_strcasecmp( stTmp.c_str(), "75" ) == 0 )
	{
		m_zoomType = z_75;
		iZoom = 75;
	}
	else if( g_ascii_strcasecmp( stTmp.c_str(), "200" ) == 0 )
	{
		m_zoomType = z_200;
		iZoom = 200;
	}
	else if( g_ascii_strcasecmp( stTmp.c_str(), "Width" ) == 0 )
	{
		m_zoomType = z_PAGEWIDTH;
		std::string zoom;
		pApp->getPrefsValue(XAP_PREF_KEY_ZoomPercentage, zoom);
		if (!zoom.empty()) {
			iZoom = atoi(zoom.c_str());
			if (iZoom < XAP_DLG_ZOOM_MINIMUM_ZOOM) {
				iZoom = 100;
			} else if (iZoom > XAP_DLG_ZOOM_MAXIMUM_ZOOM) {
				iZoom = 100;
			}
		} else {
			iZoom = 100;
		}
	}
	else if( g_ascii_strcasecmp( stTmp.c_str(), "Page" ) == 0 )
	{
		m_zoomType = z_WHOLEPAGE;
		std::string zoom;
		pApp->getPrefsValue(XAP_PREF_KEY_ZoomPercentage, zoom);
		if (!zoom.empty()) {
			iZoom = atoi(zoom.c_str());
			if (iZoom < XAP_DLG_ZOOM_MINIMUM_ZOOM) {
				iZoom = 100;
			} else if (iZoom > XAP_DLG_ZOOM_MAXIMUM_ZOOM) {
				iZoom = 100;
			}
		} else {
			iZoom = 100;
		}
	}
	else
	{
		iZoom = atoi( stTmp.c_str() );

		// These limits are defined in xap_Dlg_Zoom.h
		if ((iZoom <= XAP_DLG_ZOOM_MAXIMUM_ZOOM) && (iZoom >= XAP_DLG_ZOOM_MINIMUM_ZOOM))
		{
			m_zoomType = z_PERCENT;
			XAP_Frame::setZoomPercentage( iZoom );
		}
		else
		  m_zoomType = z_100;
	}
	XAP_Frame::setZoomPercentage( iZoom );

	
	//////////////////////////////////////////////////////////////////
	// ... add other stuff here ...
	//////////////////////////////////////////////////////////////////

	// initialize our helper
	m_pFrameImpl->_initialize();

	return true;
}

extern "C" {
static void autoSaveCallback(UT_Worker *wkr)
{
	XAP_Frame *me = static_cast<XAP_Frame *> (wkr->getInstanceData());
	me->autosaveTick();
}
}

/* While edits are streaming in, a deferred autosave tick waits for a
 * typing pause instead of taking the main-thread serialize stall
 * mid-edit: the serialize only runs once the last change is at least
 * AUTOSAVE_QUIET_SECS old, and a deferred tick re-checks after
 * AUTOSAVE_RETRY_MS.  Staleness stays bounded by the configured
 * period — once the recovery copy is that old the serialize runs even
 * mid-typing — and a document with no backup at all never defers. */
static const UT_sint64 AUTOSAVE_QUIET_SECS = 20;
static const UT_uint32 AUTOSAVE_RETRY_MS   = 20 * 1000;

/*!
 * Re-arm the autosave timer on the short retry fuse after a deferred
 * tick, so a skipped cycle re-checks promptly instead of slipping a
 * whole period.
 */
void XAP_Frame::_armAutosaveRetry(void)
{
	UT_Timer * timer = m_iIdAutoSaveTimer
		? UT_Timer::findTimer(m_iIdAutoSaveTimer) : nullptr;
	if (timer)
		timer->set(AUTOSAVE_RETRY_MS);
}

/*!
 * Restore the autosave timer's normal period after a tick that ran to
 * completion, so a retry fuse doesn't keep the timer on the short
 * cadence.
 */
void XAP_Frame::_restoreAutosavePeriod(void)
{
	UT_Timer * timer = m_iIdAutoSaveTimer
		? UT_Timer::findTimer(m_iIdAutoSaveTimer) : nullptr;
	if (timer)
		timer->set(m_iAutoSavePeriod * 60000);
}

/*!
 * One autosave cycle. Saves a recovery copy when the document is dirty
 * and drops the leftover backup once the document has been saved by
 * other means, so the autosave directory only ever holds files that
 * represent actual unsaved work.
 *
 * The serialize (backup() -> PD_Document::saveAs) runs on the main
 * thread and stalls the UI proportionally to document size, so this
 * tick does the cheap checks first and only pays the stall when the
 * on-disk copy is genuinely out of date: a tick while the piece table
 * is mid-mutation retries shortly rather than waiting a whole period,
 * a dirty document whose content hasn't moved since the last backup
 * is skipped outright, and a document whose edits are still streaming
 * in defers the stall into a pause within the staleness bound.
 */
void XAP_Frame::autosaveTick()
{
	s_autosaveTrace("tick");
	AD_Document * pDoc = getCurrentDoc();
	if (!pDoc || pDoc->isPieceTableChanging() || m_bBackupInProgress)
	{
		s_autosaveTrace("tick deferred: doc=%p pt-changing=%d "
						"backup-in-progress=%d",
						static_cast<void *>(pDoc),
						(pDoc && pDoc->isPieceTableChanging()) ? 1 : 0,
						m_bBackupInProgress ? 1 : 0);
		// mid-mutation saves can produce a corrupt export; retry on a
		// short fuse rather than slipping the whole period
		_armAutosaveRetry();
		return;
	}

	if (isDirty())
	{
		const UT_sint64 iSerial = pDoc->getContentSerial();
		if (pDoc == m_pBackupDoc && iSerial == m_iBackupSerial &&
			!m_stAutoSaveNamePrevious.empty() &&
			makeBackupName() == m_stAutoSaveNamePrevious &&
			UT_isRegularFile(m_stAutoSaveNamePrevious.c_str()))
		{
			s_autosaveTrace("tick skip: on-disk recovery copy already "
							"current (serial %lld)",
							static_cast<long long>(iSerial));
			/* content identical to the recovery copy already on disk —
			 * skipping the serialize is what keeps an idle dirty doc
			 * from stalling the UI every period.  The name compare
			 * keeps a doc swap from false-matching: a document loaded
			 * over the old one can recycle both the pointer and the
			 * serial, but not the backup name it would write to */
			_restoreAutosavePeriod();
			return;
		}

		const time_t now = time(nullptr);
		const time_t tLastChange = pDoc->getLastContentChange();
		if (m_tBackupTime != 0 && tLastChange != 0 &&
			now - tLastChange < AUTOSAVE_QUIET_SECS &&
			now - m_tBackupTime < static_cast<time_t>(m_iAutoSavePeriod) * 60)
		{
			s_autosaveTrace("tick deferred: edits still streaming "
							"(last change %llds ago)",
							static_cast<long long>(now - tLastChange));
			_armAutosaveRetry();
			return;
		}

		s_autosaveTrace("tick -> backup()");
		UT_Error error = backup();
		s_autosaveTrace("tick <- backup() rc=%d", static_cast<int>(error));
		if (error == UT_OK)
		{
			m_pBackupDoc = pDoc;
			m_iBackupSerial = iSerial;
			m_tBackupTime = now;
		}
		else if (error == UT_SAVE_LOCKED)
		{
			/* another instance is mid-write on this recovery name —
			 * retry on the short fuse rather than slipping a period */
			_armAutosaveRetry();
			return;
		}
		else
		{
			UT_DEBUGMSG(("Autosave of document failed [%d].\n", error));
		}
	}
	else
	{
		s_autosaveTrace("tick: doc clean -> discardAutosaveFile");
		discardAutosaveFile();
	}
	_restoreAutosavePeriod();
}

void XAP_Frame::discardAutosaveFile()
{
	if (!m_stAutoSaveNamePrevious.empty())
		_removeAutoSaveFile();
}

/*!
 * Directory that holds per-document recovery copies. Lives under the
 * user config dir so it is writable even for untitled documents and
 * can be scanned for leftovers after a crash.
 */
std::string XAP_Frame::getAutosaveDirectory()
{
	std::string dir = XAP_App::getApp()->getUserPrivateDirectory();
	if (!dir.empty() && dir.back() != '/')
		dir.push_back('/');
	dir += "autosave/";
	return dir;
}

void XAP_Frame::_removeAutoSaveFile()
{
	/* a queued recovery write must not land after this unlink —
	 * disarm it and wait the worker out first */
	_discardPendingBackups();
	if (m_stAutoSaveNamePrevious.empty())
		return;

	UT_DEBUGMSG(("autosave: removing backup file %s\n", m_stAutoSaveNamePrevious.c_str()));
	if (g_unlink(m_stAutoSaveNamePrevious.c_str()) != 0)
	{
		UT_DEBUGMSG(("Failed to unlink old backup file %s\n", m_stAutoSaveNamePrevious.c_str()));
	}
	/* also called from ~XAP_Frame -- build the name with glib so a
	 * bad_alloc cannot escape the destructor (g_malloc aborts on OOM) */
	gchar * szInfoName = g_strconcat(m_stAutoSaveNamePrevious.c_str(), ".info", nullptr);
	g_unlink(szInfoName);
	g_free(szInfoName);
	m_stAutoSaveNamePrevious.clear();
}

/*!
 * This starts the auto Updater for the view
 */
void XAP_FrameImpl::_startViewAutoUpdater(void)
{
	if(m_ViewAutoUpdaterID == 0)
	{
		m_ViewAutoUpdater = UT_Timer::static_constructor(viewAutoUpdater, this);
		m_ViewAutoUpdater->set(500);
		m_ViewAutoUpdaterID = m_ViewAutoUpdater->getIdentifier();
		m_ViewAutoUpdater->start();
		m_pFrame->m_bFirstDraw = false;
	}
}

/*!
 * This static function updates the current view in frame while the layout
 * is filling.
 */
void /* static*/ XAP_FrameImpl::viewAutoUpdater(UT_Worker *wkr)
{
	XAP_FrameImpl *pFrameImpl = static_cast<XAP_FrameImpl *> (wkr->getInstanceData());
	XAP_App *pApp = XAP_App::getApp();
	const XAP_StringSet * pSS = pApp->getStringSet();
	std::string msg;
	pSS->getValue(XAP_STRING_ID_MSG_BuildingDoc, pApp->getDefaultEncoding(),msg);
	pFrameImpl->_setCursor(GR_Graphics::GR_CURSOR_WAIT);
	AV_View * pView = pFrameImpl->m_pFrame->getCurrentView();
	UT_DEBUGMSG(("SEVIOR: frame view updater \n"));
	if(!pView)
	{
		pFrameImpl->m_pFrame->setCursor(GR_Graphics::GR_CURSOR_DEFAULT);
		pFrameImpl->m_ViewAutoUpdater->stop();
		pFrameImpl->m_ViewAutoUpdaterID = 0;
		DELETEP(pFrameImpl->m_ViewAutoUpdater);
		return;
	}
	if(!pView->isLayoutFilling() && (pView->getPoint() > 0))
	{
		GR_Graphics * pG = pView->getGraphics();
		pG->setCursor(GR_Graphics::GR_CURSOR_DEFAULT);
		pFrameImpl->m_pFrame->setCursor(GR_Graphics::GR_CURSOR_DEFAULT);
		pView->setCursorToContext();
		pFrameImpl->m_ViewAutoUpdater->stop();
		pFrameImpl->m_ViewAutoUpdaterID = 0;
		DELETEP(pFrameImpl->m_ViewAutoUpdater);
		pView->queueDraw();
		pG->flush();
		return;
	}
	if(!pView->isLayoutFilling() && !pFrameImpl->m_pFrame->m_bFirstDraw)
	{
		GR_Graphics * pG = pView->getGraphics();
		pG->setCursor(GR_Graphics::GR_CURSOR_WAIT);
		pFrameImpl->_setCursor(GR_Graphics::GR_CURSOR_WAIT);
		pFrameImpl->m_pFrame->setStatusMessage ( static_cast<const gchar *>(msg.c_str()) );
		pG->flush();
		return;
	}
	GR_Graphics * pG = pView->getGraphics();
	pG->setCursor(GR_Graphics::GR_CURSOR_WAIT);
	pFrameImpl->_setCursor(GR_Graphics::GR_CURSOR_WAIT);
	pFrameImpl->m_pFrame->setStatusMessage ( static_cast<const gchar *>(msg.c_str()) );

	if(pView->getPoint() > 0)
	{
		pView->updateLayout();
		if(!pFrameImpl->m_pFrame->m_bFirstDraw)
		{
			pView->queueDraw();
			pFrameImpl->m_pFrame->m_bFirstDraw = true;
		}
		else
		{
			pView->updateScreen(true);
		}
	}
	pG->flush();
}

UT_RGBColor XAP_Frame::getColorSelBackground () const
{
  return m_pFrameImpl->getColorSelBackground ();
}

UT_RGBColor XAP_Frame::getColorSelForeground () const
{
  return m_pFrameImpl->getColorSelForeground ();
}


AV_View * XAP_Frame::getCurrentView(void) const
{
	// TODO i called this ...Current... in anticipation of having
	// TODO more than one view (think splitter windows) in this
	// TODO frame.  but i'm just guessing right now....
	
	return m_pView;
}
	
AD_Document * XAP_Frame::getCurrentDoc(void) const
{
	return m_pDoc;
}

const char * XAP_Frame::getFilename(void) const
{
	if (m_pDoc == nullptr) {
		return nullptr;
	}
	return m_pDoc->getFilename().c_str();
}

bool XAP_Frame::isDirty(void) const
{
	if (m_pDoc == nullptr) {
		return false;
	}
	return m_pDoc->isDirty();
}

void XAP_Frame::setViewNumber(UT_uint32 n)
{
	m_nView = n;
}

UT_uint32 XAP_Frame::getViewNumber(void) const
{
	return m_nView;
}

const char * XAP_Frame::getViewKey(void) const
{
	/*
		We want a string key which uniquely identifies a AD_Document instance, 
		so that we can match up top-level views on the same document.  
		
		We can't use the filename, since it might not exist (untitled43) and
		is likely to change when the document is saved.

		So, we just use the AD_Document pointer.  :-)
	*/

	// The buffer must be wide enough to hold character representation
	// of a pointer on any platform.  For Intel that would be 32-bits, which
	// would be 8 chars plus a null.  Double that for 64.
	// Why "+3"?  For the "0x" and the null. 
	static char buf[(sizeof(void *) * 2) + 3];

	sprintf(buf, "%p", static_cast<void *>(m_pDoc));

	return buf;
}

const std::string & XAP_Frame::getTitle() const
{
	return m_sTitle;
}

const char * XAP_Frame::getNonDecoratedTitle() const
{
	return m_sNonDecoratedTitle.c_str();
}

void XAP_Frame::setZoomPercentage(UT_uint32 iZoom)
{
	m_iZoomPercentage = iZoom;
	XAP_App * pApp = XAP_App::getApp();
	UT_return_if_fail(pApp);
	XAP_Prefs * pPrefs = pApp->getPrefs();
	UT_return_if_fail(pPrefs);
	XAP_PrefsScheme * pScheme = pPrefs->getCurrentScheme(true);
	UT_return_if_fail(pScheme);
	std::string sZoom = UT_std_string_sprintf("%d",iZoom);
	if(getZoomType() == z_PAGEWIDTH)
	{
		pScheme->setValue(XAP_PREF_KEY_ZoomType,"Width");
	}
	else if(getZoomType() == z_WHOLEPAGE)
	{
		pScheme->setValue(XAP_PREF_KEY_ZoomType,"Page");
	}
	else
	{
		pScheme->setValue(XAP_PREF_KEY_ZoomType,sZoom.c_str());
	}
	UT_DEBUGMSG(("zoom is set to %s \n",sZoom.c_str()));
	pScheme->setValue(XAP_PREF_KEY_ZoomPercentage,sZoom.c_str());
}

UT_uint32 XAP_Frame::getZoomPercentage(void)
{
	return m_iZoomPercentage;
}

EV_Toolbar *  XAP_Frame::getToolbar(UT_sint32 ibar)
{
	if(ibar >= m_pFrameImpl->m_vecToolbars.size())
		return nullptr;
	return m_pFrameImpl->m_vecToolbars[ibar];
}

bool XAP_Frame::repopulateCombos(void)
{
  //
// Update the styles combo box.
//
	EV_Toolbar * pTbar = nullptr;
	UT_uint32 ibar = 0;
	do
	{
		pTbar = getToolbar(ibar++);
		if(pTbar)
			pTbar->repopulateStyles();
	}
	while(pTbar);
	return true;
}

void XAP_FrameImpl::_createToolbars(void)
{
	bool bResult;
	UT_sint32 nrToolbars = static_cast<UT_sint32>(m_vecToolbarLayoutNames.size());
	for (UT_sint32 k=0; k < nrToolbars; k++)
	{
		EV_Toolbar * pToolbar = m_pFrame->_newToolbar(m_pFrame,
							      m_vecToolbarLayoutNames[k].c_str(),
							      reinterpret_cast<const char *>(m_szToolbarLabelSetName));
		UT_continue_if_fail(pToolbar);
		bResult = pToolbar->synthesize();
		UT_ASSERT(bResult);
		
		m_vecToolbars.push_back(pToolbar);
	}
	UT_UNUSED(bResult); // TODO deal with the result
}

UT_sint32 XAP_Frame::findToolbarNr(EV_Toolbar * pTB)
{
	UT_sint32 i = 0;
	bool bFound =  false;
	for(i =0; !bFound && (i < m_pFrameImpl->m_vecToolbars.size()); i++)
	{
		EV_Toolbar * pTmp = getToolbar(i);
		if(pTmp == pTB)
		{
			bFound  = true;
			break;
		}
	}
	if(bFound)
	{
		return static_cast<UT_sint32>(i);
	}
	return -1;
}

void XAP_Frame::setAutoSaveFile(bool b)
{
	m_bBackupRunning = b;

	UT_Timer *timer = m_iIdAutoSaveTimer
		? UT_Timer::findTimer(m_iIdAutoSaveTimer) : nullptr;
	if (m_iIdAutoSaveTimer && !timer)
		m_iIdAutoSaveTimer = 0; // stale identifier

	if (!b)
	{
		if (timer)
			timer->stop();
		return;
	}

	if (m_iAutoSavePeriod < 1)
		m_iAutoSavePeriod = 1;

	if (!timer)
	{
		timer = UT_Timer::static_constructor(autoSaveCallback, this);
		m_iIdAutoSaveTimer = timer->getIdentifier();
		UT_DEBUGMSG(("Creating auto save timer [%d] with a timeout of [%d] minutes.\n", m_iIdAutoSaveTimer, m_iAutoSavePeriod));
	}

	// set() updates the frequency and (re)starts the timer
	timer->set(m_iAutoSavePeriod * 60000);
}

void XAP_Frame::setAutoSaveFilePeriod(int min)
{
	if (min < 1)
		min = 1;
	m_iAutoSavePeriod = min;

	if (m_iIdAutoSaveTimer != 0)
	{
		// restart the timer so the new interval takes effect (Bug 9329)
		setAutoSaveFile(false);
		setAutoSaveFile(true);
	}
}


XAP_Dialog_MessageBox * XAP_Frame::createMessageBox(XAP_String_Id id,
						    XAP_Dialog_MessageBox::tButtons buttons,
						    XAP_Dialog_MessageBox::tAnswer default_answer,
						    ...)
{
  	XAP_DialogFactory * pDialogFactory
		= static_cast<XAP_DialogFactory *>(getDialogFactory());

	XAP_Dialog_MessageBox * pDialog
		= static_cast<XAP_Dialog_MessageBox *>(pDialogFactory->requestDialog(XAP_DIALOG_ID_MESSAGE_BOX));
	UT_return_val_if_fail(pDialog, nullptr);

	if (id > 0) {
		char * szNewMessage = static_cast<char *>(g_try_malloc(sizeof(char) * 256));
		const XAP_StringSet * pSS = XAP_App::getApp()->getStringSet();
		std::string s;
		pSS->getValue(id, XAP_App::getApp()->getDefaultEncoding(), s);

		va_list args;
		va_start(args, default_answer);
		vsnprintf(szNewMessage, 256, s.c_str(), args);
		va_end(args);

		pDialog->setMessage("%s", szNewMessage);

		// XAP_MessageBox makes a copy of the message, so g_free it
		FREEP(szNewMessage);
	}
	pDialog->setButtons(buttons);
	pDialog->setDefaultAnswer(default_answer);

	return pDialog;
}
XAP_Dialog_MessageBox::tAnswer XAP_Frame::showMessageBox(XAP_Dialog_MessageBox * pDialog)
{
	UT_return_val_if_fail(pDialog, XAP_Dialog_MessageBox::a_CANCEL);
	raise();

	pDialog->runModal(this);
	XAP_Dialog_MessageBox::tAnswer ans = pDialog->getAnswer();
	delete pDialog;

	return ans;
}

XAP_Dialog_MessageBox::tAnswer XAP_Frame::showMessageBox(XAP_String_Id id,
							 XAP_Dialog_MessageBox::tButtons buttons,
							 XAP_Dialog_MessageBox::tAnswer default_answer)
{
  XAP_Dialog_MessageBox * pDialog = createMessageBox(id, buttons, default_answer);
  return showMessageBox(pDialog);
}

XAP_Dialog_MessageBox::tAnswer XAP_Frame::showMessageBox(XAP_String_Id id,
							 XAP_Dialog_MessageBox::tButtons buttons,
							 XAP_Dialog_MessageBox::tAnswer default_answer,
							 const char * sz)
{
  XAP_Dialog_MessageBox * pDialog = createMessageBox(id, buttons, default_answer, sz);
  return showMessageBox(pDialog);
}

XAP_Dialog_MessageBox::tAnswer XAP_Frame::showMessageBox(const std::string & msg,
							 XAP_Dialog_MessageBox::tButtons buttons,
							 XAP_Dialog_MessageBox::tAnswer default_answer)
{
	return showMessageBox(msg.c_str(), buttons, default_answer);
}

XAP_Dialog_MessageBox::tAnswer XAP_Frame::showMessageBox(const char * szMessage,
							 XAP_Dialog_MessageBox::tButtons buttons,
							 XAP_Dialog_MessageBox::tAnswer default_answer)
{
  XAP_Dialog_MessageBox * pDialog = createMessageBox(0, buttons, default_answer);
  UT_return_val_if_fail(pDialog, XAP_Dialog_MessageBox::a_CANCEL);
  pDialog->setMessage("%s", szMessage);
  return showMessageBox(pDialog);
}

namespace {

/*! Result of trying to take the inter-instance lock on one recovery
 * file name. */
enum s_AutosaveLockResult {
	s_LockTaken,	// we hold it
	s_LockBusy,		// another live process holds it
	s_LockUnavailable // locking unsupported/failed — degrade unlocked
};

/*! Advisory lock on "<backup>.lock" serializing recovery writes
 * between Abinova instances that share the autosave directory.
 * Without it two processes writing the same backup name interleave
 * their ".part" output and rename torn bytes over the last good
 * copy.  The lock file itself is never unlinked: deleting a file
 * another instance holds a lock on would split the lock domain. */
class s_AutosaveLock
{
public:
	s_AutosaveLock()
		:
#ifdef G_OS_WIN32
		m_hFile(INVALID_HANDLE_VALUE)
#else
		m_fd(-1)
#endif
	{}
	~s_AutosaveLock() { release(); }

	s_AutosaveLockResult tryLock(const std::string & path)
	{
#ifdef G_OS_WIN32
		if (m_hFile != INVALID_HANDLE_VALUE)
			return s_LockTaken;
		gunichar2 * w = g_utf8_to_utf16(path.c_str(), -1, nullptr, nullptr, nullptr);
		if (!w)
			return s_LockUnavailable;
		HANDLE h = CreateFileW(reinterpret_cast<LPCWSTR>(w),
							   GENERIC_READ | GENERIC_WRITE,
							   FILE_SHARE_READ | FILE_SHARE_WRITE,
							   nullptr, OPEN_ALWAYS,
							   FILE_ATTRIBUTE_NORMAL, nullptr);
		g_free(w);
		if (h == INVALID_HANDLE_VALUE)
			return s_LockUnavailable;
		OVERLAPPED ovl;
		memset(&ovl, 0, sizeof(ovl));
		if (!LockFileEx(h, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY,
						0, 1, 0, &ovl))
		{
			DWORD e = GetLastError();
			CloseHandle(h);
			return (e == ERROR_LOCK_VIOLATION || e == ERROR_IO_PENDING)
				? s_LockBusy : s_LockUnavailable;
		}
		m_hFile = h;
		return s_LockTaken;
#else
		if (m_fd >= 0)
			return s_LockTaken;
		int fd = g_open(path.c_str(), O_RDWR | O_CREAT, 0600);
		if (fd < 0)
			return s_LockUnavailable;
		if (flock(fd, LOCK_EX | LOCK_NB) != 0)
		{
			int e = errno;
			g_close(fd, nullptr);
			return (e == EWOULDBLOCK) ? s_LockBusy : s_LockUnavailable;
		}
		m_fd = fd;
		return s_LockTaken;
#endif
	}

	void release()
	{
#ifdef G_OS_WIN32
		if (m_hFile != INVALID_HANDLE_VALUE)
		{
			OVERLAPPED ovl;
			memset(&ovl, 0, sizeof(ovl));
			UnlockFileEx(m_hFile, 0, 1, 0, &ovl);
			CloseHandle(m_hFile);
			m_hFile = INVALID_HANDLE_VALUE;
		}
#else
		if (m_fd >= 0)
		{
			g_close(m_fd, nullptr);
			m_fd = -1;
		}
#endif
	}

private:
#ifdef G_OS_WIN32
	HANDLE m_hFile;
#else
	int m_fd;
#endif
};

/*! Reopen a recovery file through the decompressing reader (gzip is
 * unwrapped exactly as the importer sees it), then require the bytes
 * to parse as a well-formed document with an abiword root element.
 * Used before a freshly written copy may replace the last good one
 * and to compare a new copy's decoded content against the old. */
class s_RecoveryXmlListener : public UT_XML::Listener
{
public:
	bool m_bSawRoot = false;
	bool m_bGoodRoot = false;

	virtual void startElement(const gchar * name, const gchar ** /*atts*/) override
	{
		if (!m_bSawRoot)
		{
			m_bSawRoot = true;
			m_bGoodRoot = name &&
				(!strcmp(name, "abiword") ||
				 !strcmp(name, "abinova") ||
				 !strcmp(name, "awml"));
		}
	}
	virtual void endElement(const gchar * /*name*/) override {}
	virtual void charData(const gchar * /*buffer*/, int /*length*/) override {}
};

bool s_validateRecoveryPlain(const std::string & plain)
{
	if (plain.empty())
		return false;

	s_RecoveryXmlListener listener;
	UT_XML parser;
	parser.setListener(&listener);
	if (parser.parse(plain.c_str(),
					 static_cast<UT_uint32>(plain.size())) != UT_OK)
		return false;
	return listener.m_bSawRoot && listener.m_bGoodRoot;
}

bool s_decodeRecoveryInput(GsfInput * in, std::string & plain)
{
	plain.clear();
	if (!in)
		return false;
	/* chunked read: a decompressing input may not know its decoded
	 * size up front, so a single full-size read is not reliable */
	for (;;)
	{
		const gsf_off_t before = gsf_input_remaining(in);
		if (before <= 0)
			break;
		const guint8 * bytes = gsf_input_read(in, before < 65536 ? before : 65536, nullptr);
		if (!bytes)
			break;
		plain.append(reinterpret_cast<const char *>(bytes),
					 static_cast<size_t>(before < 65536 ? before : 65536));
	}
	g_object_unref(in);
	return s_validateRecoveryPlain(plain);
}

bool s_decodeRecoveryFile(const char * path, std::string & plain)
{
	gchar * uri = UT_go_filename_to_uri(path);
	if (!uri)
		return false;
	GsfInput * in = UT_go_file_open(uri, nullptr);
	g_free(uri);
	return s_decodeRecoveryInput(in, plain);
}

/*! Same decode gate as s_decodeRecoveryFile, but run against the
 * freshly encoded payload in memory — no disk round-trip needed for
 * the async autosave path. */
bool s_decodeRecoveryBytes(GBytes * payload)
{
	gsize iLen = 0;
	const guint8 * pData = static_cast<const guint8 *>(
		g_bytes_get_data(payload, &iLen));
	if (!pData || !iLen)
		return false;
	GsfInput * mem = gsf_input_memory_new(pData, iLen, FALSE);
	if (!mem)
		return false;
	/* uncompress hands back src itself (no extra ref) when the bytes
	 * are not compressed — only drop our ref when it wrapped it */
	GsfInput * in = gsf_input_uncompress(mem);
	if (in != mem)
		g_object_unref(mem);
	std::string plain;
	return s_decodeRecoveryInput(in, plain);
}

} // anonymous namespace

/*! State shared between a frame and one queued recovery write — this
 * is the struct forward-declared in xap_Frame.h, kept file-local here.
 * All fields are only touched on the main thread (the write itself
 * runs on the UT_AsyncWrite worker; its completion is delivered back
 * on the main context) so no locking is needed. */
struct XAP_AsyncBackup
{
	XAP_Frame *	frame = nullptr;	// nullptr once the frame is gone
	bool		discard = false;	// teardown: completion must do nothing
	bool		done = false;		// completion was delivered
	std::string	target;				// final recovery path being written
	std::unique_ptr<s_AutosaveLock> lock;	// inter-instance write lock
};

bool XAP_Frame::isValidRecoveryCopy(const char * path)
{
	std::string plain;
	return s_decodeRecoveryFile(path, plain);
}

std::string XAP_Frame::makeBackupName(const char* szExt)
{
	if (!m_pDoc)
		return std::string();

	std::string dir = getAutosaveDirectory();
	if (g_mkdir_with_parents(dir.c_str(), 0700) != 0)
	{
		UT_DEBUGMSG(("autosave: cannot create directory %s\n", dir.c_str()));
		return std::string();
	}

	std::string ext = (szExt && *szExt) ? szExt : m_stAutoSaveExt;
	if (ext.empty())
		ext = ".bak~";

	// a readable but unique token: <basename>-<hash of the full uri> for
	// named documents, untitled-<n> for unnamed ones
	std::string token;
	const std::string &docName = m_pDoc->getFilename();
	if (!docName.empty())
	{
		std::string base = docName;
		size_t slash = base.find_last_of('/');
		if (slash != std::string::npos)
			base.erase(0, slash + 1);
		gchar *unesc = g_uri_unescape_string(base.c_str(), nullptr);
		if (unesc)
		{
			base = unesc;
			g_free(unesc);
		}
		token = base + "-" + UT_std_string_sprintf("%08x", g_str_hash(docName.c_str()));
	}
	else
	{
		const XAP_StringSet * pSS = XAP_App::getApp()->getStringSet();
		std::string sUntitled;
		pSS->getValue(XAP_STRING_ID_UntitledDocument, XAP_App::getApp()->getDefaultEncoding(), sUntitled);
		if (sUntitled.empty())
			sUntitled = "Untitled";
		token = UT_std_string_sprintf("%s-%d", sUntitled.c_str(), m_iUntitled);
	}
	for (char &c : token)
	{
		if (!g_ascii_isalnum(c) && c != '.' && c != '-' && c != '_')
			c = '_';
	}

	return dir + token + ext;
}

/**
 * Writes a recovery copy of the current document into the autosave
 * directory. The copy is written to a temporary file first and renamed
 * into place, so a crash mid-write can never leave a truncated
 * recovery file. A small ".info" sidecar records the document's real
 * URI so the recovery scan can restore the original filename.
 * szExt overrides the suffix of the backup file; the native .abwn
 * format is used unless a different filetype is passed.
 */
UT_Error XAP_Frame::backup(const char* szExt, UT_sint32 iEFT,
						   bool bSkipInstanceLock)
{
	s_autosaveTrace("backup: enter (in-progress=%d)",
					m_bBackupInProgress ? 1 : 0);
	if (m_bBackupInProgress || !m_pDoc)
		return UT_OK;

	/* A document carrying a save password must never spill plaintext
	 * into the autosave directory — a recovery write would either go
	 * out unprotected or produce an encrypted copy that prompts the
	 * recovering instance for a password it cannot supply.  Drop any
	 * copy written before the password was set so nothing plaintext
	 * lingers either. */
	if (m_pDoc->isSaveProtected())
	{
		s_autosaveTrace("backup: doc is save-protected, dropping any "
						"plaintext copy");
		_removeAutoSaveFile();
		std::string own = makeBackupName(szExt);
		if (!own.empty())
		{
			g_unlink(own.c_str());
			g_unlink((own + ".info").c_str());
		}
		return UT_OK;
	}

	m_bBackupInProgress = true;

	std::string backupPath = makeBackupName(szExt);
	if (backupPath.empty())
	{
		m_bBackupInProgress = false;
		return UT_SAVE_NAMEERROR;
	}

	/* Inter-instance lock: two Abinova processes sharing this
	 * autosave directory (the same document opened twice, or
	 * colliding untitled numbers) otherwise write the same .part
	 * name concurrently and rename torn output over the last good
	 * copy.  A busy lock just defers the write to a later tick; a
	 * lock that cannot be taken at all degrades to the previous
	 * unprotected behaviour rather than disabling recovery.  The
	 * crash-recovery child skips this entirely — the only other
	 * contender is the dying parent itself. */
	/* heap-allocated: when the write goes to the background worker the
	 * lock must stay held until it lands — ownership moves into the
	 * job's shared state and is released when the write completes */
	s_AutosaveLock * pInstLock = new s_AutosaveLock;
	const s_AutosaveLockResult lockRc = bSkipInstanceLock
		? s_LockUnavailable
		: pInstLock->tryLock(backupPath + ".lock");
	if (lockRc == s_LockBusy)
	{
		s_autosaveTrace("backup: lock busy on %s.lock, deferring",
						backupPath.c_str());
		delete pInstLock;
		m_bBackupInProgress = false;
		return UT_SAVE_LOCKED;
	}
	s_autosaveTrace("backup: target %s, instance lock %s",
					backupPath.c_str(),
					bSkipInstanceLock ? "skipped (crash child)"
					: lockRc == s_LockTaken ? "taken"
					: "unavailable — unlocked write");

	if (!m_stAutoSaveNamePrevious.empty() && (backupPath != m_stAutoSaveNamePrevious))
	{
		/* If the user does a Save-As to rename the file then the auto-save name also changes, so
		 * need to remove the old backup file...
		 */
		s_autosaveTrace("backup: name changed, removing %s",
						m_stAutoSaveNamePrevious.c_str());
		_removeAutoSaveFile();
	}
	m_stAutoSaveNamePrevious = backupPath;

	if (iEFT < 0)
		iEFT = IE_Exp::fileTypeForSuffix(".abwn");

//
// Don't put this auto-save in the most recent list.
//
	XAP_App::getApp()->getPrefs()->setIgnoreNextRecent();

	/* The document is encoded here on the UI thread — piece-table
	 * access is not thread-safe — then the finished payload is handed
	 * to the serialized UT_AsyncWrite worker, which stages it through a
	 * sibling temp file and atomically renames it over backupPath.
	 * Only the encode stalls the UI; the disk write never does. */
	GBytes * payload = nullptr;
	UT_Error error = UT_OK;
	const gint64 iEncStart = g_get_monotonic_time();
	s_autosaveTrace("backup: encode start");
	try
	{
		error = m_pDoc->encodeToBytes(backupPath.c_str(), iEFT,
									  nullptr, &payload);
	}
	catch (...)
	{
		/* a throwing encode used to escape with m_bBackupInProgress
		 * still set — every later tick then early-exited and the frame
		 * never autosaved again */
		UT_WARNINGMSG(("autosave: encodeToBytes threw for %s\n",
					   backupPath.c_str()));
		if (payload)
		{
			g_bytes_unref(payload);
			payload = nullptr;
		}
		error = UT_SAVE_WRITEERROR;
	}
	s_autosaveTrace("backup: encode done rc=%d bytes=%llu in %lldms",
					static_cast<int>(error),
					payload ? static_cast<unsigned long long>(
						g_bytes_get_size(payload)) : 0ULL,
					static_cast<long long>(
						(g_get_monotonic_time() - iEncStart) / 1000));
	if (error == UT_OK && !s_decodeRecoveryBytes(payload))
	{
		/* encode-and-parse gate: the serialized bytes must re-read
		 * (gzip-transparent) and parse as a well-formed document before
		 * they are allowed to replace the last good copy — the same
		 * check the synchronous path ran on the written .part file */
		UT_DEBUGMSG(("autosave: encoded payload failed recovery "
					 "validation, keeping previous copy\n"));
		s_autosaveTrace("backup: decode gate rejected the payload, "
						"keeping previous copy");
		error = UT_SAVE_WRITEERROR;
	}
	/* _saveAs used to spend the one-shot above via its addRecent()
	 * call; the queued write never reaches it, so consume the flag
	 * here or it bleeds into the user's next real save */
	XAP_App::getApp()->getPrefs()->addRecent(backupPath.c_str());

	if (error != UT_OK)
	{
		if (payload)
			g_bytes_unref(payload);
		delete pInstLock;
		m_bBackupInProgress = false;
		UT_DEBUGMSG(("File backup failed.\n"));
		return error;
	}

	if (m_pLastBackupPayload &&
		m_lastBackupPath == backupPath &&
		g_bytes_equal(m_pLastBackupPayload, payload))
	{
		/* byte-identical to the payload last queued for this target —
		 * the on-disk copy is already current (or is landing now);
		 * replaces the old decode-and-compare of the on-disk file */
		s_autosaveTrace("backup: payload identical to last queued "
						"copy, no write");
		g_bytes_unref(payload);
		delete pInstLock;
		m_bBackupInProgress = false;
		return UT_OK;
	}
	if (m_pLastBackupPayload)
		g_bytes_unref(m_pLastBackupPayload);
	m_pLastBackupPayload = g_bytes_ref(payload);
	m_lastBackupPath = backupPath;

	if (bSkipInstanceLock)
	{
		/* crash-recovery child — a fork of the dying process: no main
		 * context is spinning and the write queue's lock may be frozen
		 * mid-hold, so the payload is written inline here instead of
		 * being queued */
		error = UT_AsyncWrite_syncWrite(backupPath.c_str(), payload);
		s_autosaveTrace("backup: inline sync write rc=%d",
						static_cast<int>(error));
		if (error == UT_OK)
		{
			_writeBackupInfo(backupPath);
			UT_DEBUGMSG(("File %s saved.\n", backupPath.c_str()));
		}
		else
		{
			UT_DEBUGMSG(("File backup failed.\n"));
		}
		g_bytes_unref(payload);
		delete pInstLock;
		m_bBackupInProgress = false;
		return error;
	}

	auto st = std::make_shared<XAP_AsyncBackup>();
	st->frame = this;
	st->target = backupPath;
	st->lock.reset(pInstLock);
	m_pendingBackups.erase(
		std::remove_if(m_pendingBackups.begin(), m_pendingBackups.end(),
					   [](const std::shared_ptr<XAP_AsyncBackup> & s) {
						   return s->done; }),
		m_pendingBackups.end());
	m_pendingBackups.push_back(st);

	s_autosaveTrace("backup: enqueued %s", backupPath.c_str());
	UT_AsyncWrite_enqueue(backupPath.c_str(), payload,
						  _backupWriteDone,
						  new std::shared_ptr<XAP_AsyncBackup>(st),
						  _backupJobFree);
	g_bytes_unref(payload);
	m_bBackupInProgress = false;
	return UT_OK;
}

/*! Delivered on the main thread when a queued recovery write has
 * landed (or failed).  See XAP_AsyncBackup for the lifetime rules. */
/* static */ void XAP_Frame::_backupWriteDone(void * userData, UT_Error result)
{
	auto pState =
		static_cast<std::shared_ptr<XAP_AsyncBackup> *>(userData);
	XAP_AsyncBackup * st = pState->get();
	st->done = true;
	if (st->discard || !st->frame)
	{
		st->lock.reset();
		s_autosaveTrace("backup: completion for %s discarded "
						"(frame gone)", st->target.c_str());
		return;
	}
	s_autosaveTrace("backup: write done rc=%d %s",
					static_cast<int>(result), st->target.c_str());

	XAP_Frame * frame = st->frame;
	if (result == UT_OK)
	{
		frame->_writeBackupInfo(st->target);
		UT_DEBUGMSG(("File %s saved.\n", st->target.c_str()));
	}
	else
	{
		UT_DEBUGMSG(("autosave: background recovery write to %s "
					 "failed [%d]\n", st->target.c_str(), result));
		/* the token bookkeeping in autosaveTick assumed this write
		 * would land — reset it (and the payload skip) so the next
		 * tick re-encodes instead of trusting a copy that isn't
		 * there */
		frame->m_pBackupDoc = nullptr;
		frame->m_iBackupSerial = 0;
		frame->m_tBackupTime = 0;
		if (frame->m_pLastBackupPayload)
		{
			g_bytes_unref(frame->m_pLastBackupPayload);
			frame->m_pLastBackupPayload = nullptr;
			frame->m_lastBackupPath.clear();
		}
	}
	/* the recovery-name lock only guards the write itself — the job
	 * state lives on in m_pendingBackups until the next backup purges
	 * done entries or the frame tears down, so releasing it here keeps
	 * another instance's waiter from blocking for a whole autosave
	 * period */
	st->lock.reset();
}

/* static */ void XAP_Frame::_backupJobFree(void * userData)
{
	delete static_cast<std::shared_ptr<XAP_AsyncBackup> *>(userData);
}

/*! Wait out and disarm every queued recovery write, so teardown can
 * unlink the recovery files without a late write resurrecting them. */
void XAP_Frame::_discardPendingBackups()
{
	for (auto & st : m_pendingBackups)
	{
		st->frame = nullptr;
		st->discard = true;
		if (!st->done)
		{
			s_autosaveTrace("wait-enter %s", st->target.c_str());
			UT_AsyncWrite_waitForTarget(st->target.c_str());
			s_autosaveTrace("wait-exit %s", st->target.c_str());
		}
	}
	m_pendingBackups.clear();
}

void XAP_Frame::_writeBackupInfo(const std::string &backupPath)
{
	FILE *f = g_fopen((backupPath + ".info").c_str(), "w");
	if (!f)
		return; // non-fatal: recovery just falls back to an untitled name
	fprintf(f, "%s\n%lld\n", m_pDoc ? m_pDoc->getFilename().c_str() : "", static_cast<long long>(time(nullptr)));
	fclose(f);
}

void XAP_Frame::quickZoom(void)
{
	if( !m_pView ) return;
	UT_uint32 newZoom = 100;
	switch( getZoomType() )
	{
	case z_PAGEWIDTH:
		newZoom = m_pView->calculateZoomPercentForPageWidth();
		if      (newZoom < XAP_DLG_ZOOM_MINIMUM_ZOOM) newZoom = XAP_DLG_ZOOM_MINIMUM_ZOOM;
		else if (newZoom > XAP_DLG_ZOOM_MAXIMUM_ZOOM) newZoom = XAP_DLG_ZOOM_MAXIMUM_ZOOM;
		XAP_Frame::setZoomPercentage( newZoom );
		quickZoom( newZoom );
		break;
	case z_WHOLEPAGE:
		newZoom = m_pView->calculateZoomPercentForWholePage() ;
		if      (newZoom < XAP_DLG_ZOOM_MINIMUM_ZOOM) newZoom = XAP_DLG_ZOOM_MINIMUM_ZOOM;
		else if (newZoom > XAP_DLG_ZOOM_MAXIMUM_ZOOM) newZoom = XAP_DLG_ZOOM_MAXIMUM_ZOOM;
		XAP_Frame::setZoomPercentage( newZoom );
		quickZoom( newZoom );
		break;
	default:
		m_pView->queueDraw();
       ;
   }
}

void XAP_Frame::updateZoom(void)
{
	if( !m_pView ) return;
	UT_uint32 newZoom = 100;
	switch( getZoomType() )
	{
	case z_PAGEWIDTH:
		newZoom = m_pView->calculateZoomPercentForPageWidth();
		if      (newZoom < XAP_DLG_ZOOM_MINIMUM_ZOOM) newZoom = XAP_DLG_ZOOM_MINIMUM_ZOOM;
		else if (newZoom > XAP_DLG_ZOOM_MAXIMUM_ZOOM) newZoom = XAP_DLG_ZOOM_MAXIMUM_ZOOM;
		XAP_Frame::setZoomPercentage( newZoom );
		quickZoom( newZoom );
//		setZoomPercentage( newZoom );
		break;
	case z_WHOLEPAGE:
		newZoom = m_pView->calculateZoomPercentForWholePage() ;
		if      (newZoom < XAP_DLG_ZOOM_MINIMUM_ZOOM) newZoom = XAP_DLG_ZOOM_MINIMUM_ZOOM;
		else if (newZoom > XAP_DLG_ZOOM_MAXIMUM_ZOOM) newZoom = XAP_DLG_ZOOM_MAXIMUM_ZOOM;
		XAP_Frame::setZoomPercentage( newZoom );
		quickZoom( newZoom );
//		setZoomPercentage( newZoom );
		break;
	default:
       ;
   }
}






time_t XAP_Frame::getTimeSinceSave() const
{
	return m_pDoc->getTimeSinceSave();
}

XAP_FrameMode XAP_Frame::getFrameMode()
{
	if(!m_pFrameImpl)
	{
		UT_WARNINGMSG(("XAP_Frame::getFrameMode: null frame impl on %p\n",
			       static_cast<void*>(this)));
		return XAP_NormalFrame;
	}
	return m_pFrameImpl->m_iFrameMode;
}
void XAP_Frame::setFrameMode(XAP_FrameMode iFrameMode)
{
	m_pFrameImpl->m_iFrameMode = iFrameMode;
}

void XAP_Frame::dragText()
{
  m_pFrameImpl->dragText();
}
