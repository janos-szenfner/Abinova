/* -*- mode: C++; tab-width: 4; c-basic-offset: 4; indent-tabs-mode: t; -*- */
/* AbiSource Application Framework
 * Copyright (C) 1998-2000 AbiSource, Inc.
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


#include "ut_debugmsg.h"

#include "xav_View.h"
#include "xav_Listener.h"

#include "xap_Frame.h"
#include "xap_App.h"
#include "xap_Prefs.h"
#include "xap_Prefs_SchemeIds.h"

AV_View::AV_View(XAP_App * pApp, XAP_Frame * pParentData)
:	m_pApp(pApp),
	m_pParentData(pParentData),
	m_xScrollOffset(0),
	m_yScrollOffset(0),
	m_focus(AV_FOCUS_NONE),
	m_iTick(0),
	m_bInsertMode(true),
	m_VisualSelectionActive(false),
	m_bIsLayoutFilling(false),
	m_iWindowHeight(0),
	m_iWindowWidth(0),
	m_dOneTDU(0),
	m_bCouldBeActive(true),
	m_bConfigureChanged(false)
{
}

AV_View::~AV_View()
{
	UT_DEBUGMSG(("Deleting view %p \n", static_cast<void*>(this)));
}

XAP_Frame * AV_View::getParentData() const
{
	return m_pParentData;
}

bool AV_View::addListener(AV_Listener * pListener, 
							 AV_ListenerId * pListenerId)
{
	UT_sint32 kLimit = static_cast<UT_sint32>(m_vecListeners.size());
	UT_sint32 k;

	// see if we can recycle a cell in the vector.
	
	for (k=0; k<kLimit; k++)
		if (m_vecListeners[k] == nullptr)
		{
			m_vecListeners[k] = pListener;
			break;
		}

	// otherwise, extend the vector for it.

	if (k == kLimit)
	{
		k = static_cast<UT_sint32>(m_vecListeners.size());
		m_vecListeners.push_back(pListener);
	}

	// give our vector index back to the caller as a "Listener Id".

	*pListenerId = k;

	UT_DEBUGMSG(("Adding listener %p type %d id %d \n", static_cast<void*>(pListener), pListener->getType(), k));
	return true;
}

bool AV_View::removeListener(AV_ListenerId listenerId)
{
	if (listenerId == static_cast<AV_ListenerId>( -1))
		return false;

	if (listenerId >= static_cast<AV_ListenerId>(m_vecListeners.size()))
		return false;

	m_vecListeners[listenerId] = nullptr;
	return true;
}

bool AV_View::notifyListeners(const AV_ChangeMask hint, void * pPrivateData)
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
	if(!isDocumentPresent())
	{
		return false;
	}
	if((hint != AV_CHG_FOCUS) && (hint != AV_CHG_MOUSEPOS) )
	{
		xxx_UT_DEBUGMSG(("hint mask = %x \n",hint));
		m_iTick++;
	}
	// make sure there's something left

	if (hint == AV_CHG_NONE)
	{
		return false;
	}
	
	// notify listeners of a change.
		
	AV_ListenerId lid;
	AV_ListenerId lidCount = static_cast<AV_ListenerId>(m_vecListeners.size());

	// for each listener in our vector, we send a notification.
	// we step over null listners (for listeners which have been
	// removed (views that went away)).
	bool bIsLayoutFilling = isLayoutFilling();
	for (lid=0; lid<lidCount; lid++)
	{
		AV_Listener * pListener = static_cast<AV_Listener *>(m_vecListeners[lid]);
		if(pListener && (!bIsLayoutFilling
						 || (pListener->getType()== AV_LISTENER_STATUSBAR)
						 || (pListener->getType()== AV_LISTENER_SCROLLBAR)))
		{
				pListener->notify(this,hint);
		}
	}
	getApp()->notifyListeners(this,hint,pPrivateData);
	return true;
}


UT_uint32 AV_View::getTick(void) const
{
        return m_iTick;
}

void   AV_View::incTick(void)
{
        m_iTick++;
}

void AV_View::setInsertMode(bool bInsert)
{
	m_bInsertMode = bInsert; 

	notifyListeners(AV_CHG_INSERTMODE); 
}

/*! the input is in device units, but internal storage is in logical units
 */
void AV_View::setWindowSize(UT_sint32 width, UT_sint32 height)
{
	m_iWindowWidth  = getGraphics()->tlu(width);
	m_iWindowHeight = getGraphics()->tlu(height);
	m_dOneTDU = getGraphics()->tduD(1.0);

	notifyListeners(AV_CHG_WINDOWSIZE);
}

void AV_View::addScrollListener(AV_ScrollObj* pObj)
{
	UT_sint32 count = static_cast<UT_sint32>(m_scrollListeners.size());

	for (UT_sint32 i = count-1; i >=0; i--)
	{
	     AV_ScrollObj* obj = m_scrollListeners[i];

	     if (obj == pObj)
	     {
		  UT_DEBUGMSG(("Extra scroll object attempted attachment \n"));
		  //		  UT_ASSERT_HARMLESS(UT_SHOULD_NOT_HAPPEN);
		  return;
	     }

	}
	m_scrollListeners.push_back(pObj);
}

void AV_View::removeScrollListener(AV_ScrollObj* pObj)
{
	UT_sint32 count = static_cast<UT_sint32>(m_scrollListeners.size());

	for (UT_sint32 i = count-1; i >=0; i--)
	{
		AV_ScrollObj* obj = m_scrollListeners[i];

		if (obj == pObj)
		{
		  UT_DEBUGMSG(("Removing scroll listener %p in av_view %p \n", static_cast<void*>(obj), static_cast<void*>(this)));
			m_scrollListeners.erase(m_scrollListeners.begin() + i);
		}
	}
}

/*! Default wheel-notch distance: ~4 generic 20px text lines.
 * FV_View overrides this with the real caret-line height.
 */
UT_sint32 AV_View::getWheelScrollStep(void) const
{
	UT_sint32 step = getGraphics()->tlu(4 * 20);
	/* user-tunable wheel speed (percent; see XAP_PREF_KEY_ScrollSpeed).
	 * The smooth-scroll path scales deltas separately, so this only
	 * affects discrete notches and the per-notch conversion. */
	XAP_Prefs * prefs = XAP_App::getApp()->getPrefs();
	if (prefs)
	{
		std::string v;
		if (prefs->getPrefsValue(XAP_PREF_KEY_ScrollSpeed, v) && !v.empty())
		{
			double pct = g_ascii_strtod(v.c_str(), nullptr);
			if (pct >= 10.0 && pct <= 1000.0)
				step = static_cast<UT_sint32>(step * pct / 100.0);
		}
	}
	return step;
}

/*! the input is in layout units
 */
void AV_View::sendVerticalScrollEvent(UT_sint32 yoff, UT_sint32 ylimit)
{
	if(getWindowHeight() < getGraphics()->tlu(20))
		return;
	UT_sint32 count = static_cast<UT_sint32>(m_scrollListeners.size());

	for (UT_sint32 i = 0; i < count; i++)
	{
		AV_ScrollObj* pObj = m_scrollListeners[i];
		UT_nonnull_or_continue(pObj);
		pObj->m_pfnY(pObj->m_pData, yoff, ylimit);
	}
}

/*! the input is in layout units
 */
void AV_View::sendHorizontalScrollEvent(UT_sint32 xoff, UT_sint32 xlimit)
{
	if(getWindowHeight() < getGraphics()->tlu(20))
		return;

	UT_sint32 count = static_cast<UT_sint32>(m_scrollListeners.size());

	for (UT_sint32 i = 0; i < count; i++)
	{
		AV_ScrollObj* pObj = m_scrollListeners[i];
		UT_nonnull_or_continue(pObj);
		pObj->m_pfnX(pObj->m_pData, xoff, xlimit);
	}
}

UT_sint32 AV_View::getWindowHeight(void) const
{ 
	return static_cast<UT_sint32>(m_iWindowHeight * m_dOneTDU /
								  getGraphics()->tduD(1.0)); 
}

UT_sint32 AV_View::getWindowWidth(void) const
{
	return static_cast<UT_sint32>(m_iWindowWidth * m_dOneTDU /
								  getGraphics()->tduD(1.0));
}
