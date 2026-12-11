/* -*- mode: C++; tab-width: 4; c-basic-offset: 4; indent-tabs-mode:t; -*- */
/* AbiSource Application Framework
 * Copyright (C) 1998, 1999 AbiSource, Inc.
 * Copyright (C) 2004-2026 Hubert Figuière
 * Copyright (C) 2025-2026 Abinova contributors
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

#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <string.h>
#include <time.h>
#include <memory>
#include <algorithm>

#include <glib.h>
#include <gsf/gsf.h>

#include <list>
#include <map>
#include <string>
#include <vector>
#include "ut_types.h"
#include "ut_assert.h"
#include "ut_path.h"
#include "ut_string.h"
#include "ut_debugmsg.h"
#include "ut_Language.h"
#include "ut_uuid.h"
#include "ev_EditMethod.h"
#include "ev_Menu_Actions.h"
#include "ev_Toolbar_Actions.h"
#include "xap_App.h"
#include "xap_AppImpl.h"
#include "xap_InputModes.h"
#include "gr_Image.h"
#include "gr_Caret.h"
#include "xap_Frame.h"
#include "xap_EditMethods.h"

#include "xap_Menu_ActionSet.h"
#include "xap_Toolbar_ActionSet.h"
#include "xap_LoadBindings.h"
#include "xap_Dictionary.h"
#include "xap_Prefs.h"
#include "xap_EncodingManager.h"
#include "xap_Menu_Layouts.h"
#include "xap_Toolbar_Layouts.h"
#include "xav_View.h"
#include "xad_Document.h"
#include "ut_rand.h"
#include "gr_CharWidthsCache.h"
#include "xav_Listener.h"
#include "gr_EmbedManager.h"
#include "gr_GtkMathManager.h"
#include "gr_GtkChartManager.h"
#include "gr_GtkMediaManager.h"
#include "ut_Script.h"


/*****************************************************************/

XAP_StateData::XAP_StateData()
	: iFileCount(0)
{
	memset(&filenames, 0, sizeof(filenames));
	memset(&iDocPos, 0, sizeof(iDocPos));
	memset(&iXScroll, 0, sizeof(iXScroll));
	memset(&iYScroll, 0, sizeof(iYScroll));
}


XAP_App * XAP_App::m_pApp = nullptr;

XAP_App * XAP_App::getApp() {return m_pApp;}

XAP_App::XAP_App(const char * szAppName)
	: m_szAppName(szAppName),
	  m_szAbiSuiteLibDir(nullptr),
	  m_pEMC(nullptr),
	  m_pBindingSet(nullptr),
	  m_pMenuActionSet(nullptr),
	  m_pToolbarActionSet(nullptr),
	  m_pDict(nullptr),
	  m_prefs(nullptr),
	  m_lastFocussedFrame(nullptr),
	  m_pMenuFactory(nullptr),
	  m_pToolbarFactory(nullptr),
	  m_bAllowCustomizing(true),
	  m_bAreCustomized(true),
	  m_bDebugBool(false),
	  m_bEnableSmoothScrolling(true),
      m_bDisableDoubleBuffering(false),
      m_bNoGUI(false),
	  m_pKbdLang(nullptr), // must not be deleted by destructor !!!
	  m_pUUIDGenerator(nullptr),
	  m_pGraphicsFactory(nullptr),
	  m_iDefaultGraphicsId(0),
	  m_pInputModes(nullptr),
	  m_pImpl(nullptr),
	  m_pScriptLibrary(nullptr)
{
#ifdef DEBUG
	_fundamentalAsserts(); // see the comments in the function itself
	UT_DEBUGMSG(("ZZZZZZZZZZZZZZZZZZZZZZZaaaaaaaaaaaaaaAbiSuite Home |%s|\n",XAP_App::s_szAbiSuite_Home ));

#endif

	m_pGraphicsFactory = new GR_GraphicsFactory;
	UT_ASSERT( m_pGraphicsFactory );
	
	m_pImpl = XAP_AppImpl::static_constructor();
	
	UT_ASSERT(szAppName && *szAppName);
	m_pApp = this;

	// TODO don't build GUI when only doing commandline
	//      file conversion
	UT_DEBUGMSG(("SEVIOR: Building menus and toolbars \n"));
	m_pMenuFactory = new XAP_Menu_Factory(this);
	m_pToolbarFactory = new XAP_Toolbar_Factory(this);
	clearIdTable();
	m_vecPluginListeners.clear(); // Just to be safe
}

XAP_App::~XAP_App()
{
	// HACK: for now, this works from XAP code
	// TODO: where should this really go?
	if (m_pDict)
	{
		/* save() allocates (hash enumeration + UTF8 buffers); an
		 * exception escaping a destructor is std::terminate */
		try {
			m_pDict->save();
		} catch (...) {
			UT_DEBUGMSG(("~XAP_App: dictionary save threw, word list not written\n"));
		}
	}

	// run thru and destroy all frames on our window list.
	for (XAP_Frame * pFrame : m_vecFrames)
	{
		delete pFrame;
	}
	// when can have nullptr pointers....

	FREEP(m_szAbiSuiteLibDir);
	DELETEP(m_pEMC);
	DELETEP(m_pBindingSet);
	DELETEP(m_pMenuActionSet);
	DELETEP(m_pToolbarActionSet);
	DELETEP(m_pDict);
	DELETEP(m_prefs);
	DELETEP(m_pMenuFactory);
	DELETEP(m_pToolbarFactory);

	// Delete the instance of the Encoding Manager.
	XAP_EncodingManager::get_instance()->Delete_instance();

	GR_CharWidthsCache::destroyCharWidthsCache();

	DELETEP(m_pUUIDGenerator);
	DELETEP(m_pGraphicsFactory);
	DELETEP(m_pInputModes);
	DELETEP(m_pImpl);
	DELETEP(m_pScriptLibrary);

	// delete the embeddable-manager prototypes still registered via
	// registerEmbeddable() -- the app owns them once registered
	for (auto & it : m_mapEmbedManagers)
		delete it.second;
	m_mapEmbedManagers.clear();

	/* reset the static pointer, since it is no longer valid */
	m_pApp = nullptr;
}







const char* XAP_App::getAbiSuiteHome ()
{
	return s_szAbiSuite_Home;
}

/*! this function is silly */
const XAP_EncodingManager* XAP_App::getEncodingManager() const 
{ 
	return XAP_EncodingManager::get_instance();
}

EV_Menu_ActionSet *XAP_App::getMenuActionSet()
{
	return m_pMenuActionSet;
}

EV_Toolbar_ActionSet *XAP_App::getToolbarActionSet()
{
	return m_pToolbarActionSet;
}

/*!
 * Register an embeddable plugin with XAP_App
 */
bool XAP_App::registerEmbeddable(GR_EmbedManager * pEmbed, const char *uid)
{
	 UT_return_val_if_fail( pEmbed, false );
	 
	 if (uid == nullptr)
		uid = pEmbed->getObjectType();
	 if (uid && *uid && m_mapEmbedManagers.find(uid) == m_mapEmbedManagers.end())
     {
		 m_mapEmbedManagers[uid] = pEmbed;
		 return true;
     }
	return false;
}



/*!
 * Return a copy of the requested embedable plugin or a default manager.
 * The calling routine must delete this.
 */
GR_EmbedManager * XAP_App:: getEmbeddableManager(GR_Graphics * pG, const char * szObjectType) const
{
	GR_EmbedManager * pCur = nullptr;
	if (szObjectType && szObjectType != nullptr) {
		auto iter = m_mapEmbedManagers.find(szObjectType);
		if (iter != m_mapEmbedManagers.end()) {
			pCur = iter->second;
		}
	}
	if(pCur != nullptr) {
		UT_DEBUGMSG(("Found a plugin of type %s \n",pCur->getObjectType()));
		return pCur->create(pG);
	}
	return new GR_EmbedManager(pG);
}

bool XAP_App::initialize(const char * szKeyBindingsKey, const char * szKeyBindingsDefaultValue)
{
	gsf_init();

	// Register the built-in MathML/LaTeX equation renderer so that
	// PTO_Math objects work without the removed mathview plugin.
	registerEmbeddable(new GR_GtkMathManager(nullptr));

	// DrawingML charts imported from OOXML render through the cached
	// literals in their chart part; no external chart library is needed.
	registerEmbeddable(new GR_GtkChartManager(nullptr));

	// Embedded media + generic file objects: "media" plays through
	// GtkMediaFile, "file" opens in the system handler; both render
	// their stored snapshot-png poster in-line.
	registerEmbeddable(new GR_GtkMediaManager(nullptr));
	registerEmbeddable(new GR_GtkMediaManager(nullptr, "file"), "file");

	// create application-wide resources that
	// are shared by everything.

	// init keyboard language (cannot be in the constructor as it
	// requires the platform code already initialised
	setKbdLanguage(_getKbdLanguage());

	// HACK: for now, this works from XAP code
	// TODO: where should this really go?
	char * szPathname = g_build_filename(getUserPrivateDirectory(), "custom.dic", nullptr);
	UT_ASSERT(szPathname);
	m_pDict = new XAP_Dictionary(szPathname);
	FREEP(szPathname);
	UT_return_val_if_fail(m_pDict,false);
	m_pDict->load();
	clearIdTable();
//
// Set Smooth Scrolling
//
	bool bEnableSmooth = true;
	getPrefsValueBool(XAP_PREF_KEY_EnableSmoothScrolling, bEnableSmooth);
	if(bEnableSmooth)
		setEnableSmoothScrolling(true);
	else
		setEnableSmoothScrolling(false);

	// caret glide/fade animation master switch (Word-style)
	bool bCaretAnim = true;
	getPrefsValueBool(XAP_PREF_KEY_CaretAnimation, bCaretAnim);
	GR_Caret::setAnimationsEnabled(bCaretAnim);

	//
	// Need to initialize the random number generator. 
	//
	UT_uint32 t = static_cast<UT_uint32>(time(nullptr));
	UT_srandom(t);

	// Input mode initilization, taken out of the XAP_Frame
	std::string bindings;
	EV_EditBindingMap * pBindingMap = nullptr;

	if (getPrefsValue(szKeyBindingsKey, bindings) && !bindings.empty()) {
		pBindingMap = m_pApp->getBindingMap(bindings.c_str());
	}
	if (!pBindingMap)
		pBindingMap = m_pApp->getBindingMap(szKeyBindingsDefaultValue);
	UT_ASSERT(pBindingMap);

	if (!m_pInputModes)
	{
		m_pInputModes = new XAP_InputModes();
		UT_ASSERT(m_pInputModes);
	}
	bool bResult = m_pInputModes->createInputMode(bindings.c_str(), pBindingMap);  // NOSONAR cpp:S1854 — assert-only store: UT_ASSERT reads it in debug builds; error handling intentionally deferred per the TODO below
	UT_ASSERT(bResult);
	bResult = m_pInputModes->setCurrentMap(bindings.c_str());
	UT_ASSERT(bResult);
	UT_UNUSED(bResult); // TODO deal with the error

	// check if the prefs are set to use specific graphics class
	std::string graphics;
	if (getPrefsValue(XAP_PREF_KEY_DefaultGraphics, graphics)) {
		UT_uint32 iID = 0;

		// please leave this in hex format (the constants are defined in gr_Graphics.h as hex)
		sscanf(graphics.c_str(),"%x", &iID);
		if (iID != 0) {
			UT_DEBUGMSG(("Graphics %d requested as default\n", iID));

			// first of all, check that it is registered
			GR_GraphicsFactory * pGF = getGraphicsFactory();
			UT_return_val_if_fail(pGF,false);

			if(pGF->isRegistered(iID))
			{
				pGF->registerAsDefault(iID, true);
				pGF->registerAsDefault(iID, false);
			}
			else
			{
				UT_DEBUGMSG(("Graphics not loaded\n"));
			}
		}
	}
	m_pScriptLibrary = new UT_ScriptLibrary();
	return true;
}

/*!
 * Plugins can register themselves here if they want to receive
 * notifications of document changes.
 */
bool XAP_App::addListener(AV_Listener * pListener, 
							 AV_ListenerId * pListenerId)
{
	UT_sint32 kLimit = static_cast<UT_sint32>(m_vecPluginListeners.size());
	UT_sint32 k;

	// see if we can recycle a cell in the vector.
	UT_DEBUGMSG(("Asked to register pListener %p \n", static_cast<void*>(pListener)));

	for (k=0; k<kLimit; k++)
		if (m_vecPluginListeners[k] == nullptr)
		{
			m_vecPluginListeners[k] = pListener;
			break;
		}

	// otherwise, extend the vector for it.

	if (k == kLimit)
	{
		m_vecPluginListeners.push_back(pListener);
	}

	// give our vector index back to the caller as a "Listener Id".

	*pListenerId = k;
	return true;
}


/*!
 * Plugins must remove themselves if they've registered.
 */
bool XAP_App::removeListener(AV_ListenerId listenerId)
{
	if (listenerId == static_cast<AV_ListenerId>( -1))
		return false;
	
	if (listenerId < m_vecPluginListeners.size() && m_vecPluginListeners[listenerId]) {
		m_vecPluginListeners.erase(m_vecPluginListeners.begin() + listenerId);
		return true;
	}
	return false;
}

/*!
 * Send notifications to all the registered plugins
 */
bool XAP_App::notifyListeners(AV_View * pView, const AV_ChangeMask hint, void * pPrivateData)
{
	/*
		App-specific logic calls this virtual method when relevant portions of 
		the view state *may* have changed.  (That's why it's called a hint.)

		This base class implementation doesn't do any filtering of those 
		hints, it just broadcasts those hints to all listeners.  

		Subclasses are encouraged to improve the quality of those hints by 
		filtering out mask bits which haven't *actually* changed since the 
		last notification.  To do so, they would 

			- copy the hint (it's passed as a const),
			- clear any irrelevant bits, and 
			- call this implementation on the way out

		Good hinting logic is app-specific, and non-trivial to tune, but it's 
		worth doing, because it helps minimizes flicker for things like 
		toolbar button state.  
	*/

	// make sure there's something left

	if (hint == AV_CHG_NONE)
	{
		return false;
	}
	
	// notify listeners of a change.
		
	AV_ListenerId lid;
	AV_ListenerId lidCount = static_cast<AV_ListenerId>(m_vecPluginListeners.size());

	// for each listener in our vector, we send a notification.
	// we step over null listners (for listeners which have been
	// removed (views that went away)).

	for (lid=0; lid<lidCount; lid++)
	{
		AV_Listener * pListener = m_vecPluginListeners[lid];
		UT_nonnull_or_continue(pListener);
		if(pListener->getType()!= AV_LISTENER_PLUGIN_EXTRA )
		{
				pListener->notify(pView,hint);
		}
		else
		{
		  AV_ListenerExtra * pExtra = static_cast<AV_ListenerExtra *>(pListener);
		  pExtra->notify(pView,hint,pPrivateData);
		}
	}

	return true;
}


void XAP_App::setEnableSmoothScrolling(bool b)
{
	m_bEnableSmoothScrolling = b;
}

const char * XAP_App::getApplicationTitleForTitleBar() const
{
	static char _title[512];

	// return a string that the platform-specific code
	// can copy to the title bar of a window.

	sprintf(_title, "%s", m_szAppName);

	return _title;
}

const char * XAP_App::getApplicationName() const
{
	// return a string that the platform-specific code
	// can use as a class name for various window-manager-like
	// operations.
	return m_szAppName;
}

const char * XAP_App::getApplicationDisplayName() const
{
	// user-facing product name for menu items and dialog text
	// ("About %s", "%s Help", ...); the bare app name is
	// lowercase ("abinova") for window-manager purposes, so the
	// display name is capitalized.
	static char _name[64];
	g_strlcpy(_name, m_szAppName ? m_szAppName : "", sizeof(_name));
	if (_name[0])
		_name[0] = g_ascii_toupper(_name[0]);
	return _name;
}

void XAP_App::rebuildMenus(void)
{
	UT_uint32 frameCount = getFrameCount();

	for (UT_uint32 i = 0; i < frameCount; i++)
		if (XAP_Frame * pFrame = getFrame(i))
		{
			pFrame->rebuildMenus();
		}
}

EV_EditMethodContainer * XAP_App::getEditMethodContainer() const
{
	return m_pEMC;
}

EV_EditBindingMap * XAP_App::getBindingMap(const char * szName) const
{
	UT_return_val_if_fail(m_pBindingSet, nullptr);
	return m_pBindingSet->getMap(szName);
}

const EV_Menu_ActionSet * XAP_App::getMenuActionSet() const
{
	return m_pMenuActionSet;
}

const EV_Toolbar_ActionSet * XAP_App::getToolbarActionSet() const
{
	return m_pToolbarActionSet;
}

bool XAP_App::rememberFrame(XAP_Frame * pFrame, XAP_Frame * pCloneOf)
{
	UT_ASSERT(pFrame);

	// add this frame to our window list
	m_vecFrames.push_back(pFrame);

	if(! m_lastFocussedFrame)
	    rememberFocussedFrame(pFrame);

	// TODO: error-check the following for mem failures
	if (pCloneOf)
	{
		// locate vector of this frame's clones
		std::vector<XAP_Frame*> & vClones = m_hashClones[pCloneOf->getViewKey()];

		if (vClones.empty())
		{
			vClones.push_back(pCloneOf);
		}

		vClones.push_back(pFrame);

		// notify all clones of their new view numbers
		for (UT_sint32 j=0; j<static_cast<UT_sint32>(vClones.size()); j++)
		{
			XAP_Frame * f = vClones[j];
			UT_continue_if_fail(f);

			f->setViewNumber(j+1);

			if (f != pFrame)
				f->updateTitle();
		}
	}
	
	// TODO do something here...
	notifyFrameCountChange();
	return true;
}

bool XAP_App::forgetFrame(XAP_Frame * pFrame)
{
	UT_return_val_if_fail(pFrame,false);

	// If this frame is the currently focussed frame write in nullptr
	// until another frame appears

	if(pFrame == m_lastFocussedFrame )
	{
		m_lastFocussedFrame = static_cast<XAP_Frame *>(nullptr);
	}

	if (pFrame->getViewNumber() > 0)
	{
		// locate vector of this frame's clones
		CloneMap::iterator iter = m_hashClones.find(pFrame->getViewKey());
		UT_ASSERT(iter != m_hashClones.end());

		if (iter != m_hashClones.end())
		{
			std::vector<XAP_Frame*> & vClones = iter->second;

			// remove this frame from the vector
			auto itFrame = std::find(vClones.begin(), vClones.end(), pFrame);
			UT_ASSERT(itFrame != vClones.end());

			if (itFrame != vClones.end())
			{
				vClones.erase(itFrame);
			}

			// see how many clones are left
			size_t count = vClones.size();
			UT_ASSERT(count > 0);
			XAP_Frame * f = nullptr;

			if (count == 1)
			{
				// remaining clone is now a singleton
				f = vClones[count-1];
				UT_return_val_if_fail(f,false);

				f->setViewNumber(0);
				f->updateTitle();

				// remove this entry from hashtable
				m_hashClones.erase(f->getViewKey());
			}
			else
			{
				// notify remaining clones of their new view numbers
				for (UT_uint32 j=0; j<count; j++)
				{
					f = vClones[j];
					UT_continue_if_fail(f);

					f->setViewNumber(j+1);
					f->updateTitle();
				}
			}
		}
	}

	// remove this frame from our window list
	auto itF = std::find(m_vecFrames.begin(), m_vecFrames.end(), pFrame);
	UT_ASSERT_HARMLESS(itF != m_vecFrames.end());

	if (itF != m_vecFrames.end())
	{
		m_vecFrames.erase(itF);
		notifyFrameCountChange();
	}

	notifyModelessDlgsCloseFrame(pFrame);

	// TODO do something here...

	return true;
}

bool XAP_App::forgetClones(XAP_Frame * pFrame)
{
	UT_return_val_if_fail(pFrame,false);

	if (pFrame->getViewNumber() == 0)
	{
		return forgetFrame(pFrame);
	}

	std::vector<XAP_Frame*> vClones;
	getClones(&vClones, pFrame);

	for (XAP_Frame * f : vClones)
	{
		forgetFrame(f);
	}

	return true;
}

bool XAP_App::getClones(std::vector<XAP_Frame*> *pvClonesCopy, XAP_Frame * pFrame)
{
	UT_ASSERT(pvClonesCopy);
	UT_return_val_if_fail(pFrame,false);
	UT_ASSERT(pFrame->getViewNumber() > 0);

	// locate vector of this frame's clones
	CloneMap::const_iterator iter = m_hashClones.find(pFrame->getViewKey());
	if (iter == m_hashClones.end()) {
		UT_ASSERT(UT_SHOULD_NOT_HAPPEN);
		return false;
	}

	*pvClonesCopy = iter->second;
	return true;
}

bool XAP_App::updateClones(XAP_Frame * pFrame)
{
	UT_return_val_if_fail(pFrame,false);
	UT_ASSERT(pFrame->getViewNumber() > 0);

	// locate vector of this frame's clones
	CloneMap::const_iterator iter = m_hashClones.find(pFrame->getViewKey());
	UT_ASSERT(iter != m_hashClones.end());

	if (iter != m_hashClones.end())
	{
		const std::vector<XAP_Frame*> & vClones = iter->second;
		UT_return_val_if_fail(!vClones.empty(),false);

		XAP_Frame * f = nullptr;

		for (UT_uint32 j=0; j<vClones.size(); j++)
		{
			f = vClones[j];
			UT_continue_if_fail(f);

			f->updateTitle();
		}
	}

	return true;
}

void XAP_App::notifyFrameCountChange() // default is empty method
{
	UT_DEBUGMSG(("XAP_App::notifyFrameCountChange(): count=%lu\n", static_cast<unsigned long>(getFrameCount())));
}

UT_sint32 XAP_App::getFrameCount() const
{
	return static_cast<UT_sint32>(m_vecFrames.size());
}

XAP_Frame * XAP_App::getFrame(UT_sint32 ndx) const
{
	XAP_Frame * pFrame = nullptr;

	if (ndx >= 0 && ndx < static_cast<UT_sint32>(m_vecFrames.size()))
	{
		pFrame = m_vecFrames[ndx];
		UT_ASSERT(pFrame);
	}
	return pFrame;
}
	
UT_sint32 XAP_App::findFrame(XAP_Frame * pFrame) const
{
	auto it = std::find(m_vecFrames.begin(), m_vecFrames.end(), pFrame);
	return (it != m_vecFrames.end()) ? static_cast<UT_sint32>(it - m_vecFrames.begin()) : -1;
}
	
UT_sint32 XAP_App::findFrame(const char * szFilename) const
{
	if (!szFilename || !*szFilename)
		return -1;

	for (UT_sint32 i=0; i<getFrameCount(); i++)
	{
		XAP_Frame * f = getFrame(i);
		UT_continue_if_fail(f);
		const char * s = f->getFilename();

		if (s && *s && (0 == g_ascii_strcasecmp(szFilename, s)))
		{
			return i;
		}
	}

	return -1;
}

void XAP_App::_setAbiSuiteLibDir(const char * sz)
{
	FREEP(m_szAbiSuiteLibDir);
	m_szAbiSuiteLibDir = g_strdup(sz);
}

// This should be removed at some time.
void XAP_App::migrate (const char *oldName, const char *newName, const char *path) const
{
	UT_UNUSED(oldName);
	UT_UNUSED(newName);
	UT_UNUSED(path);
}

const char * XAP_App::getAbiSuiteLibDir() const
{
	return m_szAbiSuiteLibDir;
}

bool XAP_App::findAbiSuiteLibFile(std::string& path, const char* filename, const char* subdir) const
{
	if (!filename)
	{ 
		return false;
	}

	bool bFound = false;

	const char * dir[2] = {
		getUserPrivateDirectory(),
		getAbiSuiteLibDir()
	};
	for (int i=0; !bFound && i<2; i++)
	{
		path = dir[i];
		if (subdir)
		{
			path += G_DIR_SEPARATOR;
			path += subdir;
		}
		path += G_DIR_SEPARATOR;
		path += filename;
		bFound = UT_isRegularFile (path.c_str ());
	}
	return bFound;
}

bool XAP_App::findAbiSuiteAppFile(std::string& path, const char* filename, const char* subdir) const
{
	if (!filename) 
	{
		return false;
	}

	bool bFound = false;

	const char * dir = getAbiSuiteAppDir();
	if (dir)
	{
		path = dir;
		if (subdir)
		{
			path += G_DIR_SEPARATOR;
			path += subdir;
		}
		path += G_DIR_SEPARATOR;
		path += filename;
		bFound = UT_isRegularFile (path.c_str ());
	}
	return bFound;
}

bool XAP_App::addWordToDict(const UT_UCS4Char * pWord, UT_uint32 len)
{
	if (!m_pDict)
		return false;

	return m_pDict->addWord(pWord, len);
}


/*!
 * Look up the custom dictionary for suggested words
 */
void XAP_App::suggestWord(std::vector<UT_UCS4Char*> * pVecSuggestions, const UT_UCS4Char * pWord, UT_uint32 lenWord)
{
	if(m_pDict)
	{
		m_pDict->suggestWord(pVecSuggestions, pWord, lenWord);
	}
}

XAP_Prefs * XAP_App::getPrefs() const
{
	return m_prefs;
}

bool XAP_App::getPrefsValue(const std::string& key, std::string & stValue) const
{
	if (!m_prefs) {
		return false;
	}

	return m_prefs->getPrefsValue(key, stValue);
}

bool XAP_App::getPrefsValueBool(const std::string& key, bool& bValue) const
{
	if (!m_prefs) {
		return false;
	}

	return m_prefs->getPrefsValueBool(key, bValue);
}

void XAP_App::rememberFocussedFrame( XAP_Frame * pJustFocussedFrame)
{
	m_lastFocussedFrame = pJustFocussedFrame;

	UT_sint32 i = safefindFrame( m_lastFocussedFrame);
	if(i < 0 ) 
	{   
		m_lastFocussedFrame = static_cast<XAP_Frame *>(nullptr);
	}
	notifyModelessDlgsOfActiveFrame(m_lastFocussedFrame);
}

UT_sint32 XAP_App::safefindFrame( XAP_Frame * f) const
{
	size_t ff = reinterpret_cast<size_t>(f);
	UT_sint32 num_frames = static_cast<UT_sint32>(m_vecFrames.size());
	UT_sint32 i;
	for( i = 0; i< num_frames; i++)
	{
		size_t lf = reinterpret_cast<size_t>( m_vecFrames[i]);
		if( lf == ff) break;
	}
	if( i == num_frames ) i = -1;
	return i;
}

void XAP_App::clearLastFocussedFrame()
{
	m_lastFocussedFrame = static_cast<XAP_Frame *>(nullptr);
}

XAP_Frame* XAP_App::getLastFocussedFrame() const
{
		if(m_lastFocussedFrame == static_cast<XAP_Frame *>(nullptr))
			return static_cast<XAP_Frame *>(nullptr);
	UT_sint32 i = safefindFrame(m_lastFocussedFrame);
	if( i>= 0)
		return m_lastFocussedFrame;
	return static_cast<XAP_Frame *>(nullptr);
}

XAP_Frame * XAP_App::findValidFrame() const
{
	XAP_Frame * validFrame =  getFrame(0);
	return validFrame;
}

/* ---- clipboard history ring -------------------------------------
 *
 * One app-wide most-recent-first list of plain-text clipboard
 * payloads.  Platform clipboard monitors feed it; Clipboard panes
 * read it and subscribe for change notices.  Deliberately text-only:
 * rich payloads stay on the real clipboard. */

/* a single item bigger than this is not worth pinning in history -
 * huge copies are rare and 20 of them would be a real memory bill */
static const size_t kClipItemMax = 256 * 1024;

void XAP_App::recordClipboardText(const char * utf8, size_t len)
{
	if (!utf8 || !len || len > kClipItemMax)
		return;

	std::string item(utf8, len);
	/* empty-after-trim payloads (a stray '\n') are noise in the pane */
	if (item.find_first_not_of(" \t\r\n") == std::string::npos)
		return;

	/* re-copying an existing entry moves it back to the top rather
	 * than duplicating it */
	for (auto it = m_clipboardHistory.begin();
		 it != m_clipboardHistory.end(); ++it)
	{
		if (*it == item)
		{
			m_clipboardHistory.erase(it);
			break;
		}
	}
	m_clipboardHistory.push_front(std::move(item));
	while (m_clipboardHistory.size() > CLIPBOARD_HISTORY_MAX)
		m_clipboardHistory.pop_back();

	for (const auto & l : m_clipboardHistoryListeners)
		l.first(l.second);
}

void XAP_App::clearClipboardHistory()
{
	if (m_clipboardHistory.empty())
		return;
	m_clipboardHistory.clear();
	for (const auto & l : m_clipboardHistoryListeners)
		l.first(l.second);
}

void XAP_App::addClipboardHistoryListener(
	XAP_ClipboardHistoryListener fn, void * ctx)
{
	if (!fn)
		return;
	removeClipboardHistoryListener(fn, ctx);
	m_clipboardHistoryListeners.push_back(std::make_pair(fn, ctx));
}

void XAP_App::removeClipboardHistoryListener(
	XAP_ClipboardHistoryListener fn, void * ctx)
{
	for (auto it = m_clipboardHistoryListeners.begin();
		 it != m_clipboardHistoryListeners.end(); ++it)
	{
		if (it->first == fn && it->second == ctx)
		{
			m_clipboardHistoryListeners.erase(it);
			return;
		}
	}
}

void XAP_App::clearIdTable()
{
	for(UT_sint32 i =0; i <= NUM_MODELESSID; i++)
	{
		m_IdTable[i].id =  -1;
		m_IdTable[i].pDialog = static_cast<XAP_Dialog_Modeless *>(nullptr);
	}
}

void XAP_App::rememberModelessId(UT_sint32 id, XAP_Dialog_Modeless * pDialog)
{
	// find a free slot in the m_IdTable
 
	UT_sint32 i;
	for(i=0; (i<= NUM_MODELESSID) && (m_IdTable[i].id !=  -1); i++) {

	}
	UT_ASSERT( i <= NUM_MODELESSID );
// This assert cause a warning because array subscript is out of bounds.
//	UT_ASSERT( m_IdTable[i].id == -1 );
	UT_ASSERT( pDialog);
	m_IdTable[i].id =  id;
	m_IdTable[i].pDialog =  pDialog;
}

void XAP_App::forgetModelessId( UT_sint32 id )
{
	// remove the id, pDialog pair from the m_IdTable

	UT_sint32 i;
	for(i=0; i <= NUM_MODELESSID && m_IdTable[i].id != id; i++) {

	} 
	if(i >  NUM_MODELESSID)
	{
//
// forgotten already
//
		return;
	}
	m_IdTable[i].id =  -1;
	m_IdTable[i].pDialog = static_cast<XAP_Dialog_Modeless *>(nullptr);
}

bool XAP_App::isModelessRunning(UT_sint32 id) const
{
	// returns true if the modeless dialog given by id is running
	
	UT_sint32 i;
	for(i=0; i <= NUM_MODELESSID && m_IdTable[i].id != id; i++) {

	}
	if( i> NUM_MODELESSID)
	{
		return false;
	}
	UT_ASSERT( m_IdTable[i].id == id );
	return true;
}
        
XAP_Dialog_Modeless * XAP_App::getModelessDialog( UT_sint32 i) const
{
	// Retrieve pDialog from the table based on its location in the table
	return m_IdTable[i].pDialog;
}

void XAP_App::closeModelessDlgs()
{
	// Delete all the open modeless dialogs

	for(UT_sint32 i=0; i <= NUM_MODELESSID; i++)
	{
		if(m_IdTable[i].id >= 0)
		{
			if(getModelessDialog(i) != static_cast<XAP_Dialog_Modeless *>(nullptr))
			{
				getModelessDialog(i)->destroy();
			}
			m_IdTable[i].id = -1;
			m_IdTable[i].pDialog = nullptr;
		}
	}
}


void XAP_App::notifyModelessDlgsOfActiveFrame(XAP_Frame *p_Frame)
{
	for(UT_sint32 i=0; i <= NUM_MODELESSID; i++)
	{
		if(getModelessDialog(i) != static_cast<XAP_Dialog_Modeless *>(nullptr))
		{
			getModelessDialog(i)->setActiveFrame(p_Frame);
		}
	}
}

void XAP_App::notifyModelessDlgsCloseFrame(XAP_Frame *p_Frame)
{
	for(UT_sint32 i=0; i <= NUM_MODELESSID; i++)
	{
		if(getModelessDialog(i) != static_cast<XAP_Dialog_Modeless *>(nullptr))
		{
			getModelessDialog(i)->notifyCloseFrame(p_Frame);
		}
	}
}

/* Window Geometry Preferences */
bool XAP_App::setGeometry(UT_sint32 x, UT_sint32 y, UT_uint32 width, UT_uint32 height , UT_uint32 flags)
{
	XAP_Prefs *prefs = getPrefs();
	return prefs->setGeometry(x, y, width, height, flags);
}

bool XAP_App::getGeometry(UT_sint32* x, UT_sint32* y, UT_uint32* width, UT_uint32* height, UT_uint32* flags) const
{
	XAP_Prefs *prefs = getPrefs();
	return prefs->getGeometry(x, y, width, height, flags);
}

void XAP_App::parseAndSetGeometry(const char *string)
{
	UT_uint32 nw, nh, nflags;
    UT_sint32 nx, ny;
    char *next;

	nw = nh = nflags = 0;
	nx = ny = 0;

    next = const_cast<char *>(string);  // NOSONAR cpp:S859 — strtoul endptr API: only pointer copies are written, never the string data
    if (*next != '+' && *next != '-')
	{
        nw = static_cast<UT_uint32>(strtoul(next, &next, 10));
        if(*next == 'x' || *next == 'X')
		{
			next++;
            nh = static_cast<UT_uint32>(strtoul(next, &next, 10));
            nflags |= PREF_FLAG_GEOMETRY_SIZE;
        }
    }
    if (*next == '+' || *next == '-')
	{
        nx = static_cast<UT_sint32>(strtoul(next, &next, 10));
        if(*next == '+' || *next == '-')
		{
            ny = static_cast<UT_sint32>(strtoul(next, &next, 10));
            nflags |= PREF_FLAG_GEOMETRY_POS;
        }
    }

	//Don't update the geometry from the file
	if(nflags)
	{
		nflags |= PREF_FLAG_GEOMETRY_NOUPDATE;
		setGeometry(nx, ny, nw, nh, nflags);
	}
} 

/*!
    translate given language tag into static UT_LangRecord stored in
    UT_Language class and set m_pKbdLang to it; do addtional
    processing to ensure the change propagates into the status bar
*/
void XAP_App::setKbdLanguage(const char * pszLang)
{
	if(!pszLang)
	{
		m_pKbdLang = nullptr;
	}
	else
	{
		UT_Language Lang;
		m_pKbdLang = Lang.getLangRecordFromCode(pszLang);

		// ensure that the change is shown in our status bar
	    bool bChangeLang = false;
		getPrefsValueBool(XAP_PREF_KEY_ChangeLanguageWithKeyboard, bChangeLang);

		if(bChangeLang && m_pKbdLang)
		{
			UT_return_if_fail(m_pKbdLang->m_szLangCode);
			
			// invoke appropriate formatting method if it exists
			const EV_EditMethodContainer * pEMC = getEditMethodContainer();

			if(pEMC)
			{
				EV_EditMethod * pEM = pEMC->findEditMethodByName("language");
			
				if (pEM)
				{
					XAP_Frame * pFrame = getLastFocussedFrame();
					
					if(pFrame)
					{
						AV_View * pView = pFrame->getCurrentView();

						if(pView)
						{
							EV_EditMethodCallData CallData(m_pKbdLang->m_szLangCode,
														   static_cast<UT_uint32>(strlen(m_pKbdLang->m_szLangCode)));  // NOSONAR cpp:S5813 — audited safe: argument is terminated by construction

							pEM->Fn(pView,&CallData);
						}
					}
				}
			}
		}
	}
}

void XAP_App::enumerateFrames(std::vector<XAP_Frame*> & v) const
{
	for(UT_sint32 i = 0; i < getFrameCount(); ++i)
	{
		XAP_Frame * pF = getFrame(i);
		if(pF)
		{
			if (std::find(v.begin(), v.end(), pF) == v.end())
			{
				v.push_back(pF);
			}
		}
	}
}

std::list< AD_Document* >
XAP_App::getDocuments( const AD_Document * pExclude ) const
{
    std::vector<AD_Document*> t;
    enumerateDocuments( t, pExclude );
    return std::list< AD_Document* >(t.begin(), t.end());
}


/*!
    Enumerates currently open document associated with the
    application, excluding document pointed to by pExclude

    \param v: std::vector into which to store the document pointers
    
    \para pExclude: pointer to a document to exclude from enumeration,
                    can be nullptr (e.g., if this function is called from
                    inside a document, it might be desirable to
                    exclude that document)
*/
void XAP_App::enumerateDocuments(std::vector<AD_Document*> & v, const AD_Document * pExclude) const
{
	for(UT_sint32 i = 0; i < getFrameCount(); ++i)
	{
		XAP_Frame * pF = getFrame(i);

		if(pF)
		{
			AD_Document * pD = pF->getCurrentDoc();

			if(pD && pD != pExclude)
			{
				if(std::find(v.begin(), v.end(), pD) == v.end())
				{
					v.push_back(pD);
				}
			}
		}
	}
}

EV_EditEventMapper * XAP_App::getEditEventMapper(void) const
{
	UT_return_val_if_fail(m_pInputModes,nullptr);
	return m_pInputModes->getCurrentMap();
}

UT_sint32 XAP_App::setInputMode(const char * szName, bool bForce)
{
	UT_sint32 i;
	
	UT_DEBUGMSG(("XAP_App::setInputMode: %s %d\n", szName, bForce));
	
	UT_return_val_if_fail(m_pInputModes,-1);
	const char * szCurrentName = m_pInputModes->getCurrentMapName();
	if (!bForce && (g_ascii_strcasecmp(szName,szCurrentName) == 0))
		return 0;					// already set, no change required

	EV_EditEventMapper * p = m_pInputModes->getMapByName(szName);
	if (!p)
	{
		// map not previously loaded -- we need to install it first

		EV_EditBindingMap * pBindingMap = m_pApp->getBindingMap(szName);
		UT_return_val_if_fail(pBindingMap,-1);
		bool bResult;
		bResult = m_pInputModes->createInputMode(szName,pBindingMap);
		UT_return_val_if_fail(bResult,-1);
	}
	
	// note: derrived classes will need to update keyboard
	// note: and mouse after we return.

	UT_DEBUGMSG(("Setting InputMode to [%s] for the current window.\n",szName));
	
	bool bStatus = m_pInputModes->setCurrentMap(szName);
	
	// notify all the frames about the INPUTMODE change
	for (i = 0; i < getFrameCount(); i++) {
		getFrame(i)->getCurrentView()->notifyListeners(AV_CHG_INPUTMODE);
	}
	
	// rebuild menu's
	UT_DEBUGMSG(("XAP_App::setInputMode:: rebuilding menu's!"));
	rebuildMenus();
	
	return (bStatus);
}

const char * XAP_App::getInputMode(void) const
{
	return m_pInputModes->getCurrentMapName();
}

/*!
    This is the primary function for allocating graphics classes. It
    determines if screen or priter graphics is required and then
    allocates appropriate graphics respecting current setting.
*/
GR_Graphics * XAP_App::newGraphics(GR_AllocInfo &param) const
{
	UT_return_val_if_fail(m_pGraphicsFactory, nullptr);

	if(param.isPrinterGraphics())
	{
		return m_pGraphicsFactory->newGraphics(GRID_DEFAULT_PRINT, param);
	}
	else
	{
		return m_pGraphicsFactory->newGraphics(GRID_DEFAULT, param);
	}
}

/*!
    Use only if you require specific graphics, otherwise use newGraphics(GR_AllocInfo*)
*/
GR_Graphics * XAP_App::newGraphics(UT_uint32 iClassId, GR_AllocInfo &param) const
{
	UT_return_val_if_fail(m_pGraphicsFactory, nullptr);

	return m_pGraphicsFactory->newGraphics(iClassId, param);
}


/*!
    Find the nearest matching font based on the provided parameters

    TODO: we should use a more sophisticated description of fonts to allow for
    better matching
*/
const char* XAP_App::findNearestFont(const char* pszFontFamily,
									 const char* pszFontStyle,
									 const char* pszFontVariant,
									 const char* pszFontWeight,
									 const char* pszFontStretch,
									 const char* pszFontSize,
									 const char* pszLang)
{
	return GR_Graphics::findNearestFont(pszFontFamily, pszFontStyle,
										pszFontVariant, pszFontWeight,
										pszFontStretch, pszFontSize,
										pszLang);
}

/*!
   Puts together the data necessary for state saving, carrying out any auxiliary actions
   required (such as dealing with dirty documents).

   The actual mechanism through which the state data is stored is implemented in _saveState().
*/

#define HIBERNATED_EXT ".HIBERNATED.abw"

/*!
    Implements the actual mechanism for storing of status data; derrived classes can
    override to provide methods suitable to their platform.

    For now, this method does nothing; it could save state data in the profile if we
    wanted to. (For a working implementation see xap_UnixHildonApp.cpp)

    returns true on success
*/
bool XAP_App::_saveState(XAP_StateData & )
{
	return false;
}

/*!
    Does the work necessary to restore the application to a previously saved state. The
    actual mechanism through which the stored state data is retrieved is implemented in
    _retrieveState().
*/



/*!
    Implements the actual mechanism for retrieving of status data; derrived classes can
    override to provide methods suitable to their platform.

    For now, this method does nothing; it could read state data in the profile if we
    wanted to. (For a working implementation see xap_UnixHildonApp.cpp)

    returns true on success
*/
bool XAP_App::_retrieveState(XAP_StateData & )
{
	return false;
}



#ifdef DEBUG
/*!
    This function contains some of the most fundamental assumptions
    about the compiler without which the code will not work; this is
    for the benefit of future ports, etc.
    Tomas, May 15, 2003

    If you get assert in this function, then you have a real problem
    -- the code will not work without substantial adjustments.
*/
void XAP_App::_fundamentalAsserts() const
{
	// our UT_Vector class is frequently used to store integers
	// directly inside of a void *
	UT_ASSERT(sizeof(void*) >= sizeof(UT_uint32));

	// we frequently assume that gchar * is only one byte in size
	UT_ASSERT(sizeof(gchar) == sizeof(char));
}
#endif

bool
XAP_App::getDisableDoubleBuffering() const
{
    return m_bDisableDoubleBuffering;
}

void
XAP_App::setDisableDoubleBuffering( bool v )
{
    m_bDisableDoubleBuffering = v;
}

bool
XAP_App::getNoGUI() const
{
    return m_bNoGUI;
}


std::string
XAP_App::createUUIDString() const
{
    UT_UUIDPtr uuido(getUUIDGenerator()->createUUID());
    return uuido->toString().value_or("");
}


/*!
  Signal function
*/
void XAP_App::signalWrapper(int sig_num)
{
    XAP_App *pApp = XAP_App::getApp();
    pApp->catchSignals(sig_num);
}

