/* -*- mode: C++; tab-width: 4; c-basic-offset: 4; indent-tabs-mode: t -*- */

/* Abinova
 * Copyright (C) 1998 AbiSource, Inc.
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

#include <stdlib.h>
#include <string.h>

#include "fb_ColumnBreaker.h"
#include "fl_DocLayout.h"
#include "fl_SectionLayout.h"
#include "fp_ContainerObject.h"
#include "fp_TableContainer.h"
#include "fp_FootnoteContainer.h"
#include "fp_FrameContainer.h"
#include "fp_TOCContainer.h"
#include "fl_BlockLayout.h"
#include "fp_Line.h"
#include "fp_Column.h"
#include "ut_assert.h"
#include "fl_ContainerLayout.h"
#include "fl_FootnoteLayout.h"
#include "fp_Page.h"

/*!
 * Env-gated diagnostics for the re-break loop: set
 * ABINOVA_BREAK_DEBUG=1 to log every needsRebreak() reason and every
 * mid-pass restart request.  Production builds compile UT_DEBUGMSG
 * out, so this is how non-convergence is diagnosed in the field.
 */
bool abi_breakDebug(void)
{
	static int iDbg = -1;
	if (iDbg < 0)
	{
		const char * e = getenv("ABINOVA_BREAK_DEBUG");
		iDbg = (e && e[0] && strcmp(e, "0")) ? 1 : 0;
	}
	return iDbg == 1;
}
#define BRKDBG(M) do { if (abi_breakDebug()) _UT_OutputMessage M; } while(0)

fb_ColumnBreaker::fb_ColumnBreaker(fl_DocSectionLayout * pDSL) :
	m_pStartPage(nullptr),
	m_bStartFromStart(true),
	m_pDocSec(pDSL)
{
}

void fb_ColumnBreaker::setStartPage(fp_Page * pPage)
{
  //	if(!m_bStartFromStart)
	{
		if(m_pStartPage == nullptr)
		{
			m_pStartPage = pPage;
			return;
		}
		FL_DocLayout * pDL = m_pDocSec->getDocLayout();
		UT_sint32 iCurPage = pDL->findPage(m_pStartPage);
		UT_sint32 iNewPage = pDL->findPage(pPage);
		if(iCurPage < 0 && iNewPage >= 0)
		{
			m_pStartPage = pPage;
		}
		else if( (iNewPage >= 0) && (iNewPage < iCurPage))
		{
			m_pStartPage = pPage;
		}
		else if( (iNewPage < 0) && (iCurPage < 0))
		{
			m_pStartPage = nullptr;
			m_bStartFromStart = true;
		}
	}
	if(pPage == nullptr)
	{
		m_bStartFromStart = true;
		m_pStartPage = nullptr;
	}
	return;
}

/*!
 * Returns true if Annotations are to be display
 */
bool fb_ColumnBreaker::_displayAnnotations(void)
{
  return m_pDocSec->getDocLayout()->displayAnnotations();
}

/*!
 * Keep footnote/annotation containers on the same page as the
 * container that references them: every note container listed in the
 * vectors is moved to pPage if it isn't there already.
 */
void fb_ColumnBreaker::_reparentNotesToPage(fp_Page * pPage,
	std::vector<fp_FootnoteContainer*> & vecFootnotes,
	std::vector<fp_AnnotationContainer*> & vecAnnotations) const
{
	UT_ASSERT(pPage);
	if(pPage == nullptr)
	{
		return;
	}
	UT_sint32 i = 0;
	for(i = 0; i < static_cast<UT_sint32>(vecFootnotes.size()); i++)
	{
		fp_FootnoteContainer * pFC = vecFootnotes[i];
		if(pFC != nullptr)
		{
			fp_Page * myPage = pFC->getPage();
			xxx_UT_DEBUGMSG(("Footnote %x is on Page %x \n",pFC,myPage));
			if(myPage != pPage)
			{
				xxx_UT_DEBUGMSG((" Moving anchor from %x to %x \n",myPage,pPage));
				if(myPage == nullptr)
				{
					pPage->insertFootnoteContainer(pFC);
				}
				else
				{
					myPage->removeFootnoteContainer(pFC);
					pPage->insertFootnoteContainer(pFC);
				}
			}
		}
	}
	for(i = 0; i < static_cast<UT_sint32>(vecAnnotations.size()); i++)
	{
		fp_AnnotationContainer * pAC = vecAnnotations[i];
		if(pAC != nullptr)
		{
			fp_Page * myPage = pAC->getPage();
			UT_DEBUGMSG(("Annotation %p is on Page %p \n", static_cast<void*>(pAC), static_cast<void*>(myPage)));
			if(myPage != pPage)
			{
				xxx_UT_DEBUGMSG((" Moving anchor from %x to %x \n",myPage,pPage));
				if(myPage == nullptr)
				{
					pPage->insertAnnotationContainer(pAC);
				}
				else
				{
					myPage->removeAnnotationContainer(pAC);
					pPage->insertAnnotationContainer(pAC);
				}
			}
		}
	}
}

/*!
 * Returns nullptr if no rebreak is required.
 * Otherwise returns a pointer to the page requiring the rebreak.
*/
fp_Page * fb_ColumnBreaker::needsRebreak(UT_sint32 * piSignature)
{
	if(piSignature)
	{
		*piSignature = -1;
	}
    fl_ContainerLayout * pCL = m_pDocSec->getLastLayout();
    fl_BlockLayout * pBL = nullptr;
    if(pCL && (pCL->getContainerType() == FL_CONTAINER_BLOCK))
    {
        pBL = static_cast<fl_BlockLayout *>(pCL);
    }
    else if(pCL)
    {
        pBL = pCL->getPrevBlockInDocument();
    }
    else
    {
	return _getLastValidPage();
    }
    if(pBL)
    {
        fp_Line * pLine = static_cast<fp_Line *>(pBL->getLastContainer());
	if(pLine == nullptr)
	{
	     return _getLastValidPage();
	}
	fp_Page * pPage = pLine->getPage();
	if(pPage == nullptr)
	{
	     return _getLastValidPage();
	}
	else if(pLine->getY() >  m_pDocSec->getActualColumnHeight())
	{
	     BRKDBG(("fb_ColumnBreaker::needsRebreak: tail line overflows column (y %d > %d) on page %d\n",
			  pLine->getY(), m_pDocSec->getActualColumnHeight(),
			  m_pDocSec->getDocLayout()->findPage(pPage)));
	     if(piSignature)
	     {
		 *piSignature = static_cast<UT_sint32>(
			 (static_cast<UT_uint32>(m_pDocSec->getDocLayout()->findPage(pPage)) << 4)
			 + 1u
			 + static_cast<UT_uint32>(pLine->getY()) * 65599u);
	     }
	     return pPage;
	}
	else
	{
	    fp_Column * pCol = pPage->getNthColumnLeader(0);
	    if(pCol && pCol->getHeight() >  m_pDocSec->getActualColumnHeight())
	    {
		BRKDBG(("fb_ColumnBreaker::needsRebreak: column leader overflows (%d > %d) on page %d\n",
			     pCol->getHeight(), m_pDocSec->getActualColumnHeight(),
			     m_pDocSec->getDocLayout()->findPage(pPage)));
		if(piSignature)
		{
		    *piSignature = static_cast<UT_sint32>(
			    (static_cast<UT_uint32>(m_pDocSec->getDocLayout()->findPage(pPage)) << 4)
			    + 2u
			    + static_cast<UT_uint32>(pCol->getHeight()) * 65599u);
		}
		return pPage;
	    }
	}
    }
    return nullptr;
}

	
// Re-break escalation thresholds used by breakSection(). These are the
// long-standing heuristic values; see the breakSection() comment for
// why a break pass can fail to converge and what each rung does.
static const UT_sint32 REBREAK_RESTART_PREV_PAGE = 10; // retry from the previous page
static const UT_sint32 REBREAK_EVICT_FOOTNOTES = 15;   // evict footnotes off over-full pages
static const UT_sint32 REBREAK_MAX_ATTEMPTS    = 50;   // hard cap, then give up
static const UT_sint32 REBREAK_STALL_LIMIT     = 3;    // repeat sightings -> futile
static const UT_sint32 REBREAK_SIG_WINDOW      = 6;    // remembered reports

/*!
  Layout sections on pages
  \return zero

  This is the function that controls how sections and thereby columns,
  blocks, and lines are laid out on the pages. Doing so it refers to
  the various layout configurations such as orphan/widow controls and
  break Runs embedded in the text.
  At the end of the break we check that all the text has been laid out.
  If it hasn't we rebreak from the invalid page forward.

  Why a break pass can fail to converge (needsRebreak() keeps reporting
  a page):
  - footnote/annotation containers re-anchor to their referencing
    line's page *during* a pass (_reparentNotesToPage), so the
    available-height figures an earlier break decision relied on are
    stale by the time the pass ends; a retry once the anchors have
    settled usually converges;
  - setStartPage() restart requests arrive mid-pass (a previous column
    discovered over-full, or a new page minted for a section/page
    break) and force another pass from an earlier page;
  - a container that can never fit (a line or table row taller than the
    whole column) overflows wherever the break lands, and no amount of
    retrying fixes it.

  Escalation ladder, tuned by the constants above:
  - while iAttempt <= REBREAK_RESTART_PREV_PAGE the retry restarts from
    the reported page;
  - after that it restarts from the page BEFORE the reported one - the
    break decision that produced the overflow usually lives there;
  - after REBREAK_EVICT_FOOTNOTES attempts, pages whose footnote
    containers alone exceed the usable height have them evicted so the
    body can flow (they are re-anchored on the next pass if room
    reappears);
  - REBREAK_MAX_ATTEMPTS is the hard cap: on hitting it the overflow is
    left in place and a warning is emitted - a slightly wrong layout
    beats a hang;
  - REBREAK_STALL_LIMIT is the futility short-circuit: a break pass is
    deterministic in the layout state it is handed, so a needsRebreak()
    report (same page, same failing check, same overflowing height)
    seen REBREAK_STALL_LIMIT times within the last REBREAK_SIG_WINDOW
    passes means the loop has reached a fixed point or a short cycle -
    a container that can never fit the column, or mid-pass restart
    requests that keep redirecting to the same over-full page.  Bail
    instead of burning all REBREAK_MAX_ATTEMPTS.

  Termination: iAttempt increments unconditionally each iteration, so
  the loop body runs at most REBREAK_MAX_ATTEMPTS times; the
  previous-page retreat is additionally monotone toward the first page
  and ends on its own when getPrev() returns nullptr; the footnote
  eviction loop is bounded by the container count it started with, so
  a failed removal cannot spin.

  FIXME we should try to detect the error in the code rather than rebreak.
*/

UT_sint32 fb_ColumnBreaker::breakSection()
{
  fp_Page * pStartPage = m_pStartPage;
  m_pDocSec->setNeedsSectionBreak(false,m_pStartPage);
  FL_DocLayout * pDL =  m_pDocSec->getDocLayout();
  // Reflow can move lines between columns; invalidate line numbers.
  pDL->bumpLineNumberEpoch();
  m_bStartFromStart = true;
  UT_sint32 iPage = pDL->findPage(pStartPage);  
  if(iPage < 0)
       pStartPage = nullptr;
  UT_sint32 iVal = _breakSection(pStartPage);
  UT_sint32 iAttempt = 0;
  UT_sint32 aiSigHist[REBREAK_SIG_WINDOW];
  UT_sint32 iHistLen = 0;
  UT_sint32 iNewSig = -1;
  bool bStalled = false;
  pStartPage = needsRebreak(&iNewSig);
  if(iNewSig != -1)
  {
      aiSigHist[iHistLen++] = iNewSig;
  }
  if(m_pStartPage)
  {
      iAttempt = 0;
      pStartPage = m_pStartPage;
  }
  while(pStartPage && (iAttempt < REBREAK_MAX_ATTEMPTS))
  {

      BRKDBG(("fb_ColumnBreaker: re-break attempt %d\n",iAttempt));
      iPage = pDL->findPage(pStartPage);
      if(iPage < 0)
      {
	  // The retry target left the page list (e.g. an empty page was
	  // reaped mid-break): fall back to a whole-section pass.
	  BRKDBG(("fb_ColumnBreaker: re-break target page gone; restarting whole section\n"));
	  pStartPage = nullptr;
      }
      else
      {
	  BRKDBG(("fb_ColumnBreaker: retrying from page %d\n",iPage));
	  if((iAttempt > REBREAK_EVICT_FOOTNOTES) &&
	     (pStartPage->getAvailableHeight() < 0))
	  {
	      // Pathological page: the footnote containers anchored to
	      // it are taller than the page itself, so no break can
	      // ever converge. Evict them so the body text can flow;
	      // _reparentNotesToPage() re-anchors them on the next
	      // pass if room reappears. Bounded by the initial count
	      // so a failed removal cannot spin this loop.
	      const UT_sint32 iToEvict = pStartPage->countFootnoteContainers();
	      UT_sint32 iEvicted = 0;
	      for(UT_sint32 i = 0; i < iToEvict; i++)
	      {
		  fp_FootnoteContainer* pFC = pStartPage->getNthFootnoteContainer(0);
		  if(pFC == nullptr)
		  {
		      break;
		  }
		  pStartPage->removeFootnoteContainer(pFC);
		  iEvicted++;
	      }
	      BRKDBG(("fb_ColumnBreaker: page %d over-full (avail %d); evicted %d footnote containers\n",
			   iPage,pStartPage->getAvailableHeight(),iEvicted));
	  }
      }

      iVal = _breakSection(pStartPage);
      iNewSig = -1;
      pStartPage = needsRebreak(&iNewSig);
      if(m_pStartPage)
      {
	  // A restart request arrived mid-pass (setStartPage() from
	  // getNewContainer() or updatePageForWrapping()); it outranks
	  // the needsRebreak() target.
	  BRKDBG(("fb_ColumnBreaker: mid-pass restart request to page %d\n",
		       pDL->findPage(m_pStartPage)));
  	  pStartPage = m_pStartPage;
	  if(iAttempt > REBREAK_RESTART_PREV_PAGE)
	  {
	      fp_Page * pPrev = pStartPage->getPrev();
	      BRKDBG(("fb_ColumnBreaker: escalating - restart from previous page %d\n",
			   pPrev ? pDL->findPage(pPrev) : -1));
	      pStartPage = pPrev;
	  }
      }
      // Stall detection: a report signature already seen
      // REBREAK_STALL_LIMIT-1 times inside the window means the last
      // passes could not change the overflow at all - retrying is
      // deterministic and can only reproduce it again.
      if(pStartPage && (iNewSig != -1))
      {
	  UT_sint32 iSeen = 0;
	  for(UT_sint32 h = 0; h < iHistLen; h++)
	  {
	      if(aiSigHist[h] == iNewSig)
	      {
		  iSeen++;
	      }
	  }
	  if(iSeen >= REBREAK_STALL_LIMIT - 1)
	  {
	      UT_WARNINGMSG(("Abinova: section break stalled - identical overflow report on page %d after %d attempts; leaving layout as-is\n",
			     pDL->findPage(pStartPage), iSeen + 1));
	      bStalled = true;
	      break;
	  }
	  if(iHistLen < REBREAK_SIG_WINDOW)
	  {
	      aiSigHist[iHistLen++] = iNewSig;
	  }
	  else
	  {
	      memmove(aiSigHist, aiSigHist + 1,
		      sizeof(aiSigHist) - sizeof(aiSigHist[0]));
	      aiSigHist[REBREAK_SIG_WINDOW - 1] = iNewSig;
	  }
      }
      iAttempt++;
  }
  if(pStartPage != nullptr && !bStalled)
  {
      // REBREAK_MAX_ATTEMPTS exhausted with the tail still
      // overflowing: give up and leave the layout as-is.
      UT_WARNINGMSG(("Abinova: section break did not converge after %d re-break attempts; leaving layout as-is\n",
		     REBREAK_MAX_ATTEMPTS));
  }
  _balanceLastColumnRow();
  pDL->deleteEmptyColumnsAndPages();
  return iVal;
}


/*!
  Balance the columns of this section's last column row.

  Word balances the final column row of every multi-column section so
  that the row's columns end at roughly the same height - that is what
  makes a "continuous" section with w:num="2" show its header content
  side by side instead of letting the first column fill to the bottom
  of the page.  Abinova historically only wrapped to the next column
  when the previous one reached page height, so a short multi-column
  section rendered as a single column.

  Content is moved with bumpContainers(), which preserves document
  order (the tail of a column becomes the head of the next column).
  Rows containing forced page/column breaks are left alone.
*/
void fb_ColumnBreaker::_balanceLastColumnRow(void)
{
	fp_Column * pLastColumn =
		static_cast<fp_Column *>(m_pDocSec->getLastContainer());
	if (!pLastColumn ||
		pLastColumn->getContainerType() != FP_CONTAINER_COLUMN)
		return;
	fp_Page * pPage = pLastColumn->getPage();
	if (!pPage)
		return;
	fp_Column * pLeader = pLastColumn->getLeader();
	if (!pLeader || pLeader == pLastColumn)
		return;		// single-column row

	// collect the row: the leader plus its followers on this page
	std::vector<fp_Column*> vecRow;
	for (fp_Column * pCol = pLeader; pCol; pCol = pCol->getFollower())
	{
		if ((pCol->getPage() != pPage) ||
			(pCol->getDocSectionLayout() != m_pDocSec))
			return;	// inconsistent row - leave the layout as is
		vecRow.push_back(pCol);
	}
	UT_sint32 iCols = static_cast<UT_sint32>(vecRow.size());
	if (iCols < 2)
		return;

	// bail out on explicit breaks - content across a forced break
	// must not be redistributed
	UT_sint32 iTotal = 0;
	for (UT_sint32 i = 0; i < iCols; ++i)
	{
		fp_Column * pCol = vecRow[i];
		if (pCol->containsPageBreak())
			return;
		for (UT_sint32 k = 0; k < pCol->countCons(); ++k)
		{
			fp_Container * pCon =
				static_cast<fp_Container*>(pCol->getNthCon(k));
			if (pCon->getContainerType() == FP_CONTAINER_LINE)
			{
				fp_Line * pL = static_cast<fp_Line*>(pCon);
				if (pL->containsForcedColumnBreak() ||
					pL->containsForcedPageBreak())
					return;
			}
			iTotal += pCon->getHeight();
		}
	}
	if (iTotal <= 0)
		return;

	// target height per column, based on the actual content height
	UT_sint32 iTarget = (iTotal + iCols - 1) / iCols;

	// push the overflow of each column into the head of the next;
	// the last column absorbs whatever remains
	bool bBumped = false;
	for (UT_sint32 i = 0; i < iCols - 1; ++i)
	{
		fp_Column * pCol = vecRow[i];
		UT_sint32 iAcc = 0;
		fp_ContainerObject * pKeep = nullptr;
		for (UT_sint32 k = 0; k < pCol->countCons(); ++k)
		{
			fp_ContainerObject * pCon = pCol->getNthCon(k);
			UT_sint32 iH = static_cast<fp_Container*>(pCon)->getHeight();
			if (pKeep && (iAcc + iH > iTarget))
				break;
			iAcc += iH;
			pKeep = pCon;
		}
		if (!pKeep || pKeep == pCol->getNthCon(pCol->countCons()-1))
			continue;
		pCol->bumpContainers(pKeep);
		bBumped = true;
	}
	if (!bBumped)
		return;

	for (UT_sint32 i = 0; i < iCols; ++i)
		vecRow[i]->layout();
	// reposition the column rows below on this page
	pPage->_reformatColumns();
}

fp_Page * fb_ColumnBreaker::_getLastValidPage(void)
{
  fp_Page * pPage = nullptr;
  fp_Page * pFoundPage = nullptr;
  UT_sint32 i = 0;
  FL_DocLayout * pDL = m_pDocSec->getDocLayout();
  for(i=0; i<pDL->countPages();i++)
  {
      pPage = pDL->getNthPage(i);
      if(pPage->getOwningSection() == m_pDocSec)
      {
	  pFoundPage = pPage;
      }
      else if(pFoundPage != nullptr)
	break;
  }
  return pFoundPage;
}


UT_sint32 fb_ColumnBreaker::_breakSection(fp_Page * pStartPage)
{
	m_pStartPage = nullptr;
	FL_DocLayout * pDocLayout = m_pDocSec->getDocLayout();
	fl_ContainerLayout* pFirstLayout = nullptr;
	fp_Container* pOuterContainer = nullptr;
	fp_Column* pCurColumn = nullptr;
	fp_Column* pPrevColumn = nullptr;
	UT_sint32 iCurPage = 0;
	UT_sint32 iColCons =  0;
	xxx_UT_DEBUGMSG(("Doing ColumnBreak for section %x at page %x \n",m_pDecSec,m_pStartPage));
//	UT_ASSERT(m_pDocSec->needsSectionBreak());
	pFirstLayout = m_pDocSec->getFirstLayout();
	if (!pFirstLayout)
	{
		m_pStartPage = nullptr;
		m_bStartFromStart = false;
		return 0;
	}
	if(pStartPage)
	{
		iCurPage =  pDocLayout->findPage(pStartPage);
		if(iCurPage == 0)
			pStartPage=nullptr;
	}
	pOuterContainer = pFirstLayout->getFirstContainer();
	if(pOuterContainer
		&& pOuterContainer->getContainerType() == FP_CONTAINER_FRAME)
	{
		fl_ContainerLayout * pCL = pOuterContainer->getSectionLayout()->getNext();
		if(pCL)
		{
			pOuterContainer = static_cast<fp_Container *>(pCL->getFirstContainer());
		}

	}
	pCurColumn = static_cast<fp_Column*>(m_pDocSec->getFirstContainer());
	xxx_UT_DEBUGMSG(("fb_ColumnBreaker: For DocSec %x first column %x \n",m_pDecSec,pCurColumn));
	if(pStartPage && (pStartPage->getNthColumnLeader(0)))
	{
		xxx_UT_DEBUGMSG(("Layout from page %x \n",pStartPage));
		pCurColumn = pStartPage->getNthColumnLeader(0);
		pOuterContainer = pCurColumn->getFirstContainer();
		if(pOuterContainer && pOuterContainer->getContainerType() == FP_CONTAINER_TABLE )
		{
			UT_ASSERT(pOuterContainer->getContainerType() == FP_CONTAINER_TABLE);
		}
		else if(pOuterContainer
				&& pOuterContainer->getContainerType() != FP_CONTAINER_LINE
				&& pOuterContainer->getContainerType() != FP_CONTAINER_ENDNOTE)
		{
			UT_ASSERT(pOuterContainer->getContainerType() == FP_CONTAINER_TOC);
		}
	}
	fp_Page * pPrevPage = nullptr;
	// attachment 3627 from bug 9878 has pCurColumn == nullptr
	if (pCurColumn) {
		pPrevPage = pCurColumn->getPage();
	}
	xxx_UT_DEBUGMSG(("Starting ColumnBreak now pOuterContainer %p \n",pOuterContainer));
	while (pCurColumn)
	{
		if(  m_pStartPage != nullptr)
		{
			// Abort and start again
			break;
		}
		iColCons = -1;
		if(pCurColumn && pCurColumn->getPrev())
		{
			fp_Column * pPrevCol = static_cast<fp_Column *>(pCurColumn->getPrev());
			fp_Page * pPrevPrevPage = pPrevCol->getPage();
			if((pPrevCol->getHeight() == 0) && !pPrevCol->containsPageBreak() &&
			   pOuterContainer)
			{
				bool bPageBreak = false;
				fp_Column * pCol2 = static_cast<fp_Column *>(pPrevCol->getPrev());
				while(pCol2 && (pCol2->getPage() == pPrevPrevPage) && !pCol2->containsPageBreak())
				{
					pCol2 = static_cast<fp_Column *>(pCol2->getPrev());
				}
				bPageBreak = (pCol2 && pCol2->containsPageBreak());
				// Abort and start again from this page
				if(!bPageBreak)
				{
					m_pStartPage = pPrevPrevPage;
					break;
				}
			}
			if(pPrevCol->getHeight() >  m_pDocSec->getActualColumnHeight())
			{
				// Abort and start again from this page
				m_pStartPage = pPrevPrevPage;
				break;
			}
		}
		xxx_UT_DEBUGMSG(("New column pOuterContainer %p \n",pOuterContainer));
		bool bSaveset = false;
		if(pOuterContainer)
		{
			pDocLayout->setSaveContainerPointer(pOuterContainer); 
			bSaveset = true;
		}
		if(pCurColumn->getPage() != pPrevPage)
		{
			if(pPrevPage)
			{
				//
				// check and update wrapped text around positioned objects
				//
				UT_sint32 iPage = m_pDocSec->getDocLayout()->findPage(pPrevPage);
				pDocLayout->setFramePageNumbers(iPage);
				//pOuterContainer->setAllowDelete(false);
				// 
				// pOuterContainer can be deleted by this call
				//
				fp_Container * pNextContainer = pPrevPage->updatePageForWrapping(pCurColumn);
				//pOuterContainer->setAllowDelete(true);
				xxx_UT_DEBUGMSG(("Returned container updatePage %x \n",pNextContainer));
				if(pNextContainer != nullptr)
				{
					pOuterContainer = pNextContainer;
				}
			}
		}
		if((pDocLayout->getRebuiltBlock() == nullptr) && bSaveset)
		{
			pDocLayout->getSavedContainerPointer()->setAllowDelete(true);
		}
		else if(bSaveset)
		{
			//
			// pOuterContainer has been deleted!
			//
			if(pDocLayout->getSavedContainerPointer() == pOuterContainer)
			{
				UT_DEBUGMSG(("Abinova Saved from a dangling pointer in fb_ColumnBreak \n"));
				UT_ASSERT_HARMLESS(UT_SHOULD_NOT_HAPPEN);
				pOuterContainer =  pDocLayout->getRebuiltBlock()->getFirstContainer();
			}
		}
		pPrevPage = pCurColumn->getPage();
		fp_Container* pFirstContainerToKeep = pOuterContainer;
		xxx_UT_DEBUGMSG(("SEVIOR: first to keep 1 %x \n",pFirstContainerToKeep));
		fp_Container* pLastContainerToKeep = nullptr;
		fp_Container* pOffendingContainer = nullptr;
		UT_sint32 iMaxSecCol = m_pDocSec->getActualColumnHeight();
 		UT_sint32 iMaxColHeight = pCurColumn->getMaxHeight();
		bool bEquivColumnBreak = false;
		xxx_UT_DEBUGMSG(("fb_ColumnBreaker: iMaxSecCol = %d iMaxColHeight = %d \n",iMaxSecCol,iMaxColHeight));
		if((iMaxSecCol > 0) && (iMaxSecCol < iMaxColHeight))
		{
			iMaxColHeight = iMaxSecCol;
			bEquivColumnBreak = true;
		}
		UT_sint32 iWorkingColHeight = 0;

		fp_Container* pCurContainer = pFirstContainerToKeep;


		// Special handling of columns that should be skipped due to
		// page breaks. If the previous line contains a page break,
		// skip the present column if it is on the same page.
		if (pCurContainer)
		{
			fp_Container* pPrevContainer = 
				static_cast<fp_Container *>(pCurContainer->getPrevContainerInSection());
			if(pPrevContainer && 
			   (pPrevContainer->getContainerType() == FP_CONTAINER_LINE))
			{
				fp_Line * pL = static_cast<fp_Line *>(pPrevContainer);

				if (pL && pL->containsForcedPageBreak() && pL->getContainer() 
				&& (pCurColumn->getPage() == pL->getContainer()->getPage()))
				{
					if (pCurColumn->getNext())
					{
						pCurColumn = static_cast<fp_Column *>(pCurColumn->getNext());
					}
					else
					{
						pCurColumn = static_cast<fp_Column *>(m_pDocSec->getNewContainer(pCurContainer));
					}
					continue;
				}
			}
		}
		bool bBreakOnColumnBreak = false;
		// plam: this var is redundant if the #if 0 remains dead.
		//bool bDoTableBreak = false;
		UT_sint32 iTotalContainerSpace = 0;
		while (pCurContainer)
		{
			//	pCurContainer->setMyBrokenContainer(nullptr);
			iColCons++;
			xxx_UT_DEBUGMSG(("curContainer %d pointer %p type %s \n",iColCons,pCurContainer,pCurContainer->getContainerString()));
			if(pCurContainer->getDocSectionLayout() != m_pDocSec)
			{
				break;
			}
			if((pCurContainer->getContainerType() == FP_CONTAINER_FOOTNOTE) || 
			   (pCurContainer->getContainerType() == FP_CONTAINER_ANNOTATION) ||
			   (pCurContainer->getContainerType() == FP_CONTAINER_FRAME))
			{
				// skip this! We've already taken its height into account or 
				// its height is ignore in the layout (frame).
				pCurContainer = _getNext(pCurContainer);
				continue;
			}

			if(pCurContainer->isVBreakable())
			{
				// Check if the table or TOC can be added to the column.
				// Break it if necessary
				bool bAddToCol = _checkVBreakableContainer(pCurContainer, iMaxColHeight - iWorkingColHeight);
				if (bAddToCol && pCurContainer->getNext())
				{
					// The object is broken at the column break
					pLastContainerToKeep = pCurContainer;
					break;
				}
			}

			UT_sint32 iContainerHeight = pCurContainer->getHeight();;
			UT_sint32 iContainerMarginAfter = pCurContainer->getMarginAfter();
			iTotalContainerSpace = iContainerHeight + iContainerMarginAfter;

			if (pCurContainer && pCurContainer->getContainerType() == FP_CONTAINER_LINE)
			{
				fp_Line* pCurLine = static_cast<fp_Line *>(pCurContainer);
				if(pCurLine->isSameYAsPrevious())
				{
					//
					// No vertical changes to skip this
					//
					pCurContainer = _getNext(pCurContainer);
					continue;
				}

				// Add the amount of space occupied by the footnotes and annotations
				UT_sint32 iTheseFootnotes = 0;
				UT_sint32 iTheseAnnotations = 0; 
				if (pCurLine->containsFootnoteReference())
				{
					// OK get a vector of the footnote containers in this line.
					std::vector<fp_FootnoteContainer*> vecFootnotes;
					pCurLine->getFootnoteContainers(&vecFootnotes);
					// Now loop through all these and add them to the height.
					UT_sint32 i = 0;
					for(i = 0; i < static_cast<UT_sint32>(vecFootnotes.size()); i++)
					{
						fp_FootnoteContainer * pFC = vecFootnotes[i];
						if (pFC)
						{
							iTheseFootnotes += pFC->getHeight();
						}
					}
				}
				if(_displayAnnotations() && pCurLine->containsAnnotations())
				{
					// OK get a vector of the Annotation containers in this line.		
					std::vector<fp_AnnotationContainer*> vecAnnotations;
					pCurLine->getAnnotationContainers(&vecAnnotations);
					// Now loop through all these and add them to the height.
					UT_sint32 i = 0;
					for(i = 0; i < static_cast<UT_sint32>(vecAnnotations.size()); i++)
					{
						fp_AnnotationContainer * pAC = vecAnnotations[i];
						if (pAC)
						{
							UT_ASSERT(pAC->getHeight() < iMaxSecCol);
							iTheseAnnotations += pAC->getHeight();
						}
					}
				}

				if (iTheseAnnotations + iTheseFootnotes + pCurLine->getHeight() > iMaxSecCol)
				{
					// We are in trouble: the line and all its footnotes and annotations 
					// occupy more than one column
					UT_ASSERT(UT_SHOULD_NOT_HAPPEN);
					iTheseFootnotes = iMaxSecCol - pCurLine->getHeight() - 1;
					iTheseAnnotations = 0;
				}
				iWorkingColHeight += iTheseFootnotes + iTheseAnnotations;
			}
			if (pCurContainer && pCurContainer->getContainerType() == FP_CONTAINER_TABLE)
			{
				fp_TableContainer * pCurTable = static_cast<fp_TableContainer*>(pCurContainer);
				if ((pCurTable->containsFootnoteReference()) || 
					(_displayAnnotations() && pCurTable->containsAnnotations()))
				{
					iWorkingColHeight += pCurTable->sumFootnoteHeight();
				}
			}
			xxx_UT_DEBUGMSG(("WorkingColHeight = %d \n",iWorkingColHeight));
			xxx_UT_DEBUGMSG(("iTotalContainerSpace = %d MarginAfter %d \n",iTotalContainerSpace,iContainerMarginAfter));
			if ((iWorkingColHeight + iTotalContainerSpace) > iMaxColHeight)
			{
			    if (iWorkingColHeight + iTotalContainerSpace - iContainerMarginAfter <= iMaxColHeight)
			    {
					pLastContainerToKeep = pCurContainer;
					iTotalContainerSpace -= iContainerMarginAfter;
					while(pCurContainer)
					{
						pCurContainer = _getNext(pCurContainer);
						if (pCurContainer && pCurContainer->getContainerType() == FP_CONTAINER_LINE)
						{
							fp_Line* pCurLine = static_cast<fp_Line *>(pCurContainer);
							if(pCurLine->isSameYAsPrevious())
								pLastContainerToKeep = pCurContainer;
							else
								break;
						}
						else
							break;
					}
					break;
			    }
				pOffendingContainer = pCurContainer;
				/*
				  We have found the offending container (the first one
				  which won't fit in the column) and we now need to
				  decide whether we can break the column just before
				  it.  

				  First, check to see if the offending container is a
				  table and if it can be broken to fit in the column.
				*/

				xxx_UT_DEBUGMSG(("SEVIOR: iWorkingColHeight %d iTotalContainerSpace %d iMaxColHeight %d pCurContainer %x height %d \n",iWorkingColHeight,iTotalContainerSpace,iMaxColHeight,   pCurContainer,  iContainerHeight));
				if(pOffendingContainer == nullptr)
				{
					break;
				}

				if (pOffendingContainer == pFirstContainerToKeep)
				{
					// Wow!  The very first line in this column won't
					// fit.  Big line.  (or maybe a small column)
					// TODO: what should we do here?  For now, we
					// force it.

					pLastContainerToKeep = pFirstContainerToKeep;
					xxx_UT_DEBUGMSG(("SEVIOR: Set lasttokeep 2 %x \n",pLastContainerToKeep));
					break;
				}

				UT_uint32 iWidows = 0;
				UT_uint32 iOrphans = 0;
				bool bIsTableOrTOC = false;
				fl_BlockLayout* pBlock = nullptr;
				fl_ContainerLayout * pConLayout = nullptr;
				if(pOffendingContainer == nullptr)
					break;
				if(pOffendingContainer->getContainerType() == FP_CONTAINER_LINE)
				{
					pBlock = static_cast<fp_Line *>(pOffendingContainer)->getBlock();
					iWidows = pBlock->getProp_Widows();
					iOrphans = pBlock->getProp_Orphans();
					pConLayout = static_cast<fl_ContainerLayout *>(pBlock);
				}
				else if(pOffendingContainer->getContainerType() == FP_CONTAINER_ENDNOTE)
				{
					pConLayout = static_cast<fl_ContainerLayout *>(pOffendingContainer->getSectionLayout());
					pLastContainerToKeep = pOffendingContainer->getPrevContainerInSection();
					if(pLastContainerToKeep == nullptr)
					{
						fl_DocSectionLayout * pDSL = pConLayout->getDocSectionLayout();
						UT_ASSERT(pDSL);
						UT_ASSERT(pDSL->getContainerType() == FL_CONTAINER_DOCSECTION);
						pLastContainerToKeep = pDSL->getLastContainer();
					}
					UT_ASSERT(pLastContainerToKeep);
					//
					// All this deals with widows and orphans. We don't need this for
					// tables or TOCs
					//
					break;
				}
				else
				{
					bIsTableOrTOC = true;
				}
				if(bIsTableOrTOC)
				{
					
					pLastContainerToKeep = pOffendingContainer->getPrevContainerInSection();
					xxx_UT_DEBUGMSG(("SEVIOR: Set lasttokeep 3 %x \n",pLastContainerToKeep));
					UT_ASSERT(pLastContainerToKeep);
					//
					// All this deals with widows and orphans. We don't need this for
					// tables
					//
					break;
				}
				UT_uint32 iNumContainersBeforeOffending = 0;
				UT_uint32 iNumContainersAfterOffending = 0;
				bool bFoundOffending = false;
				fp_Container* pFirstContainerInBlock = pConLayout->getFirstContainer();
				pCurContainer = pFirstContainerInBlock;
				while (pCurContainer)
				{
					if (bFoundOffending)
					{
						iNumContainersAfterOffending++;
					}
					else
					{
						if (pCurContainer == pOffendingContainer)
						{
							iNumContainersAfterOffending = 1;
							bFoundOffending = true;
						}
						else
						{
							iNumContainersBeforeOffending++;
						}
					}
					pCurContainer = static_cast<fp_Container *>(pCurContainer->getNext());
				}
				
				UT_uint32 iNumContainersInLayout = 
					iNumContainersBeforeOffending+iNumContainersAfterOffending;
				
				UT_uint32 iNumLayoutContainersInThisColumn = 0;
				pCurContainer = static_cast<fp_Container *>(pOffendingContainer->getPrev());
				while (pCurContainer)
				{
					iNumLayoutContainersInThisColumn++;
					if (pCurContainer == pFirstContainerToKeep)
						break;
					
					pCurContainer=static_cast<fp_Container *>(pCurContainer->getPrev());
				}
				if (pBlock && pBlock->getProp_KeepTogether()
					&& (iNumContainersBeforeOffending == 
						iNumLayoutContainersInThisColumn)
					&& (pBlock->getFirstContainer() != 
						pFirstContainerToKeep))
				{
					/*
					  This block or Table wants to be kept all in the same column.
					  Bump the whole block to the next column.
					*/
					
					/*
					  If the block is simply too big to fit in a
					  single column, then we can spawn an infinite
					  loop by continually punting it to the next
					  one.  So, we assume that if the first line
					  in the block is the first line in this
					  column, we just keep it and cope.  This will
					  be slightly incorrect in cases where pushing
					  it to the next column would allow the block
					  to try to live in a larger column, thus
					  staying all together.
					*/
					
					pLastContainerToKeep = static_cast<fp_Container *>(pFirstContainerInBlock->getPrevContainerInSection());
					xxx_UT_DEBUGMSG(("SEVIOR: Set lasttokeep 4 %x \n",pLastContainerToKeep));
				}
				else if ((iNumContainersInLayout < (iWidows + iOrphans))
						 && (iNumContainersBeforeOffending == iNumLayoutContainersInThisColumn)
					)
				{
					/*
					  There are not enough lines to divide between the
					  two columns while still satisfying both constraints.
					  Bump the whole block to the next column.
					*/
					
					pLastContainerToKeep = 
						static_cast<fp_Container *>(pFirstContainerInBlock->getPrevContainerInSection());
//
// If this happens to be a table better get the LAST of the broken tables
//
					if(pLastContainerToKeep && pLastContainerToKeep->getContainerType() == 
					   FP_CONTAINER_TABLE && 
					   pFirstContainerToKeep->getContainerType() == 
					   FP_CONTAINER_TABLE)
					{
						//
						// Can get into trouble if the pFirstContainer
						// points to a broken table after
						// this. Check for this.
						//
						for (fp_TableContainer * pTab = 
								 static_cast<fp_TableContainer *>(pLastContainerToKeep);
							 pTab;
							 pTab=static_cast<fp_TableContainer *>(pTab->getNext()))
						{
							if(pTab == pFirstContainerToKeep)
							{
								xxx_UT_DEBUGMSG(("SEVIOR: FirstContainer l325 %x \n",pFirstContainerToKeep)); 
								pFirstContainerToKeep = 
									pLastContainerToKeep;
								break;
							}
							
						}
					}
					xxx_UT_DEBUGMSG(("SEVIOR: Set lasttokeep 5 %x \n",pLastContainerToKeep));
				}
				else if (
					(iNumContainersBeforeOffending < iOrphans)
					&& (iNumContainersBeforeOffending == iNumLayoutContainersInThisColumn)
					)
				{
					/*
					  We're leaving too few lines in the current column.
					  Bump the whole block.
					*/
					
					pLastContainerToKeep = static_cast<fp_Container *>(pFirstContainerInBlock->getPrevContainerInSection());
					xxx_UT_DEBUGMSG(("SEVIOR: Set lasttokeep 6 %x \n",pLastContainerToKeep));
				}
				else if (
					(iNumContainersAfterOffending < iWidows)
					&& ((iWidows - iNumContainersAfterOffending) < iNumLayoutContainersInThisColumn)
					)
				{
					/*
					  There aren't going to be enough lines in the next
					  column.  Bump just enough.
					*/
					
					UT_uint32 iNumContainersNeeded = (iWidows - iNumContainersAfterOffending);
					
					pLastContainerToKeep = static_cast<fp_Container *>(pOffendingContainer->getPrevContainerInSection());
					xxx_UT_DEBUGMSG(("SEVIOR: Set lasttokeep 7 %x \n",pLastContainerToKeep));
					for (UT_uint32 iBump = 0; iBump < iNumContainersNeeded; iBump++)
					{
						
						pLastContainerToKeep = static_cast<fp_Container *>(pLastContainerToKeep->getPrevContainerInSection());
						xxx_UT_DEBUGMSG(("SEVIOR: Set lasttokeep 8 %x \n",pLastContainerToKeep));
					}
				}
				else
				{
					
					pLastContainerToKeep = static_cast<fp_Container *>(pOffendingContainer->getPrevContainerInSection());
					xxx_UT_DEBUGMSG(("SEVIOR: Set lasttokeep 9 %x \n",pLastContainerToKeep));
				}
				break;
			}
			else
			{
				iWorkingColHeight += iTotalContainerSpace;
				if(pCurContainer->getContainerType() == FP_CONTAINER_LINE)
				{
					fp_Line * pL = static_cast<fp_Line *>(pCurContainer);
					if (pL->containsForcedColumnBreak()
						|| pL->containsForcedPageBreak())
					{

						pLastContainerToKeep = pCurContainer;
						xxx_UT_DEBUGMSG(("SEVIOR: Set lasttokeep 10 %x \n",pLastContainerToKeep));
						bBreakOnColumnBreak = (pL->containsForcedColumnBreak()) ;
						if(iWorkingColHeight >= iMaxColHeight)
							bBreakOnColumnBreak = false;
						break;
					}
				}
			}
			pCurContainer = _getNext(pCurContainer);
		}
//
// End of inner while loop here. After this we've found LastContainerToKeep
//
		bEquivColumnBreak = bEquivColumnBreak && ( iMaxColHeight < (iWorkingColHeight + iTotalContainerSpace));
		if (pLastContainerToKeep)
		{
			// keep-with-next: a kept paragraph's last line may not end a
			// column - Word moves the paragraph (or just its last line
			// when it spills over from the previous column) on, so it
			// shares the column with whatever follows.  The same check
			// applies again to the block the boundary lands on, so a
			// chain of kept paragraphs moves together.  As with the
			// other fit checks above there is a little slack in the
			// comparisons (here through the same integer arithmetic).
			while(pLastContainerToKeep &&
				  pLastContainerToKeep->getContainerType() == FP_CONTAINER_LINE)
			{
				fp_Line* pKeptLine = static_cast<fp_Line *>(pLastContainerToKeep);
				fl_BlockLayout* pKeptBlock = pKeptLine->getBlock();
				if(!pKeptBlock || !pKeptBlock->getProp_KeepWithNext() ||
				   !pKeptLine->isLastLineInBlock())
				{
					break;
				}
				/* a paragraph holding a page or column break anywhere
				 * is never moved by keep-with-next and ends a kept
				 * chain: the paragraph after it starts after the break
				 * wherever it goes, so moving it would only leave the
				 * column empty (wordcraft #6919; Google Docs exports
				 * put their page breaks inside keep-with-next Heading
				 * 1 paragraphs).  The scan stops at the first
				 * break-holding line, so the break is usually in the
				 * boundary line itself, but a break followed only by
				 * invisible content can sit in an earlier line of the
				 * block — check them all. */
				bool bHoldsBreak = false;
				{
					fp_Container* pFirstL = pKeptBlock->getFirstContainer();
					for(fp_Container* pCL = pFirstL; pCL;
						pCL = pCL->getNextContainerInSection())
					{
						if(pCL->getContainerType() != FP_CONTAINER_LINE ||
						   static_cast<fp_Line *>(pCL)->getBlock() != pKeptBlock)
							break;
						fp_Line* pBL = static_cast<fp_Line *>(pCL);
						if(pBL->containsForcedPageBreak() ||
						   pBL->containsForcedColumnBreak())
						{
							bHoldsBreak = true;
							break;
						}
						if(pBL == pKeptLine)
							break;
					}
				}
				if(bHoldsBreak)
					break;
				// Find the last container before the kept block,
				// stopping at the column's first container: a block
				// that reaches the top of the column either starts
				// there (nothing can move back) or spilled over from
				// the previous column (only its last line moves on).
				fp_Container* pScan = pKeptLine;
				fp_Container* pBeforeBlock = nullptr;
				bool bReachesTop = false;
				while(pScan &&
					  pScan->getContainerType() == FP_CONTAINER_LINE &&
					  static_cast<fp_Line *>(pScan)->getBlock() == pKeptBlock)
				{
					if(pScan == pFirstContainerToKeep)
					{
						bReachesTop = true;
						break;
					}
					pBeforeBlock = pScan->getPrevContainerInSection();
					pScan = pBeforeBlock;
				}
				if(bReachesTop)
				{
					if(pKeptBlock->getFirstContainer() == pFirstContainerToKeep ||
					   pKeptLine == pFirstContainerToKeep)
					{
						// The block starts (or is) the column's first
						// container - keep it and cope.
						break;
					}
					// The block spills into this column - only its last
					// line has to go over with the next paragraph.
					pLastContainerToKeep = pKeptLine->getPrevContainerInSection();
					continue;
				}
				if(!pScan || pBeforeBlock == nullptr)
				{
					break;
				}
				// The whole block sits inside this column - move it
				// to the next one, like Word.
				pLastContainerToKeep = pBeforeBlock;
			}
		        while(pLastContainerToKeep && ((pLastContainerToKeep->getContainerType() == FP_CONTAINER_FOOTNOTE )
						 || (pLastContainerToKeep->getContainerType() == FP_CONTAINER_ANNOTATION)))
			{
			        pLastContainerToKeep = pLastContainerToKeep->getPrevContainerInSection();
			}
			if(pLastContainerToKeep)
			{
				pOuterContainer = _getNext(pLastContainerToKeep);
			}
			else
			{
				pOuterContainer = nullptr;
			}
		}
		else
			pOuterContainer = nullptr;
//
// OK fill our column with content between pFirstContainerToKeep and pLastContainerToKeep
//
		xxx_UT_DEBUGMSG(("Doing column fill now pCurContainer %x pFirstContainer %x \n",pCurContainer,pFirstContainerToKeep));
		pCurContainer = pFirstContainerToKeep;
		fp_Container * pTab = pFirstContainerToKeep;
		UT_UNUSED(pTab); // only for debug.
		UT_sint32 conPos = 0;
		while (pCurContainer)
		{
			xxx_UT_DEBUGMSG(("Container %x is in Column %x Type %d numCons %d \n",pCurContainer,pCurColumn,pCurContainer->getContainerType(),pCurColumn->countCons()));
			if(pCurContainer->getContainerType() == FP_CONTAINER_FOOTNOTE  || 
			   (pCurContainer->getContainerType() == FP_CONTAINER_ANNOTATION) )
			{
//
// Skip this. It doesn't go in this column at all.
//
				pCurContainer = _getNext(pCurContainer);
				continue;
			}
			if(pCurContainer->getDocSectionLayout() != m_pDocSec)
			{
			    break;
			}
			if (pCurContainer->getContainer() != pCurColumn ||
			    ((pCurColumn->getNthCon(conPos) != pCurContainer) &&
			     (pCurColumn->findCon(pCurContainer) < 0)))
			{
//
// Endnotes don't get placed in columns until here
//
				if(pCurContainer->getContainerType() == FP_CONTAINER_ENDNOTE)
				{
					if(pCurContainer->getContainer() == nullptr)
					{
						pCurColumn->addContainer(pCurContainer);
					}
				}
//				UT_ASSERT(pCurContainer->getContainer());
				if(pCurContainer->getContainer())
				{
					fp_VerticalContainer *pVert = static_cast<fp_VerticalContainer *>(pCurContainer->getContainer());
					UT_sint32 iOldNdx = pVert->findCon(pCurContainer);
					if(iOldNdx >= 0)
					{
						pVert->removeNthCon(iOldNdx,true);
					}
				}
				if((pCurContainer->getContainer() != pCurColumn) && (pCurContainer->getDocSectionLayout() == pCurColumn->getDocSectionLayout()))
				{
					if(pCurContainer->getContainerType() != FP_CONTAINER_FRAME)
					{
						pCurColumn->addContainer(pCurContainer);
					}
					else
					{
						fp_Page * pPage = pCurContainer->getPage();
						fp_Page * pNextPage = pCurColumn->getPage();
						if(pNextPage && pPage && (pNextPage != pPage))
						{
							fp_FrameContainer * pFC = static_cast<fp_FrameContainer *>(pCurContainer);
							if(( pDocLayout->findPage(pPage) >= 0) && ( pDocLayout->findPage(pNextPage) >= 0))
							{
								if((pPage->findFrameContainer(pFC) >=0) &&
								   (pNextPage->findFrameContainer(pFC) < 0))
								{
									pPage->removeFrameContainer(pFC);
									pNextPage->insertFrameContainer(pFC);
								}				
							}			
						}
					}
				}
				
			}
//
// Now make sure footnotes and annotations are on the same page as the reference.
//
			if(pCurContainer->getContainerType() == FP_CONTAINER_LINE)
			{
				fp_Line * pCurLine = static_cast<fp_Line *>(pCurContainer);
				xxx_UT_DEBUGMSG(("About to call containerFootnoteReferenced \n"));
				// OK get a vector of the footnote/annotation containers
				// in this line, then keep them on this line's page.
				std::vector<fp_FootnoteContainer*> vecFootnotes;
				std::vector<fp_AnnotationContainer*> vecAnnotations;
				if(pCurLine->containsFootnoteReference())
				{
					pCurLine->getFootnoteContainers(&vecFootnotes);
				}
				if(pCurLine->containsAnnotations() && _displayAnnotations())
				{
					pCurLine->getAnnotationContainers(&vecAnnotations);
				}
				_reparentNotesToPage(pCurColumn->getPage(), vecFootnotes, vecAnnotations);
			}
//
// Do the same for footnotes inside broken tables
//
			if(pCurContainer->getContainerType() == FP_CONTAINER_TABLE)
			{
				fp_TableContainer * pCurTable = static_cast<fp_TableContainer *>(pCurContainer);
				if(!pCurTable->isThisBroken() && pCurTable->getFirstBrokenTable())
				{
					pCurTable = pCurTable->getFirstBrokenTable();
				}
				if(pCurTable->isThisBroken())
				{
					// Keep the footnote/annotation containers referenced
					// by the broken table on this table's page.
					std::vector<fp_FootnoteContainer*> vecFootnotes;
					std::vector<fp_AnnotationContainer*> vecAnnotations;
					if(pCurTable->containsFootnoteReference())
					{
						pCurTable->getFootnoteContainers(&vecFootnotes);
					}
					if(pCurTable->containsAnnotations() && _displayAnnotations())
					{
						pCurTable->getAnnotationContainers(&vecAnnotations);
					}
					_reparentNotesToPage(pCurColumn->getPage(), vecFootnotes, vecAnnotations);
				}
			}
//
// Code to fix order in the column
// 
#if 1
			// conPos is where this container belongs in the column;
			// probe that slot first so the already-in-order common
			// case costs O(1) instead of a findCon scan.
			UT_sint32 iConNdx = (pCurColumn->getNthCon(conPos) == pCurContainer)
				? conPos : pCurColumn->findCon(pCurContainer);
			if((iConNdx >= 0) && (iConNdx != conPos))
			{
				xxx_UT_DEBUGMSG(("fb_ColumnBreaker:Container out of order. Should be at %d is at %d \n",conPos,iConNdx));
				xxx_UT_DEBUGMSG(("fb_ColumnBreak: Fixing this now orig num cons %d \n",pCurColumn->countCons()));
				static_cast<fp_VerticalContainer *>(pCurContainer->getContainer())->removeContainer(pCurContainer);
				pCurColumn->insertConAt(pCurContainer,conPos);
				pCurContainer->setContainer(pCurColumn);
				xxx_UT_DEBUGMSG(("fb_ColumnBreak: Insert at %d now num cons \n",conPos,pCurColumn->countCons()));
//				UT_ASSERT(UT_SHOULD_NOT_HAPPEN);
			}
#endif
			conPos++;
			if (pCurContainer == pLastContainerToKeep)
			{
				break;
			}
			else
			{
				if((pLastContainerToKeep!=nullptr) && (_getNext(pCurContainer) == nullptr))
				{
					UT_DEBUGMSG(("Non null LastContainerToKeep yet next container is nullptr!!!!!!!!!!!! \n"));
					UT_DEBUGMSG((" CurContainer %p type %d \n", static_cast<void*>(pCurContainer),pCurContainer->getContainerType()));
					UT_DEBUGMSG((" FirstContainer to keep %p Last container to keep %p \n", static_cast<void*>(pTab), static_cast<void*>(pLastContainerToKeep)));
					UT_DEBUGMSG(("Try to recover.... \n"));
					//	UT_ASSERT(UT_SHOULD_NOT_HAPPEN);
					pLastContainerToKeep = nullptr;
					break;
				}
				pCurContainer = _getNext(pCurContainer);
			}
		}

		//
		// end of add container to columns
		//
		if (pLastContainerToKeep
			&& pCurColumn->getLastContainer() != pLastContainerToKeep)
		{
			if(pLastContainerToKeep->getColumn()!=pCurColumn)
			{
				UT_DEBUGMSG(("4111 bug \n"));
			}
			UT_ASSERT(pLastContainerToKeep->getColumn()==pCurColumn);
			fp_Page* pPrevPage2 = pCurColumn->getPage();
			fp_Column* pNextColumn = pCurColumn;

			do
			{
				// Make sure there is a next column and that it
				// falls on the next page if there's a page break.
				pNextColumn = static_cast<fp_Column *>(pNextColumn->getNext());
				if(bBreakOnColumnBreak || bEquivColumnBreak)
				{
					if((pNextColumn != nullptr) &&
					   (pNextColumn != pCurColumn->getFollower()) &&
					   (pNextColumn->getPage() != pCurColumn->getPage()))
						pNextColumn = nullptr;
				}
				if (!pNextColumn)
				{
					if(bBreakOnColumnBreak || bEquivColumnBreak)
						pNextColumn = static_cast<fp_Column*>
						 (m_pDocSec->getNewContainer(_getNext(pLastContainerToKeep)));
					else
						pNextColumn = static_cast<fp_Column*>(m_pDocSec->getNewContainer(nullptr));
				}
			}
			while (pLastContainerToKeep->getContainerType()
				             == FP_CONTAINER_LINE &&
				   static_cast<fp_Line *>(pLastContainerToKeep)
				        ->containsForcedPageBreak() &&
				   (pNextColumn->getPage() == pPrevPage2));
			if(pCurColumn != nullptr && (pCurColumn == pNextColumn))
			{
				pCurColumn->layout();
			}
			// Bump content down the columns
			while (pCurColumn != nullptr && pCurColumn != pNextColumn)
			{
				xxx_UT_DEBUGMSG(("Start of bump loop pNextColumn %x \n",pNextColumn));
				bool isTOCTABLE = false;
				if(pOuterContainer && ((pOuterContainer->getContainerType() == FP_CONTAINER_TABLE) || (pOuterContainer->getContainerType() == FP_CONTAINER_TOC)))
				        isTOCTABLE= true;
				pCurColumn->bumpContainers(pLastContainerToKeep);

				pCurColumn->layout();
//
// Layout might delete a broken table or TOC. Check for this.
//
				fp_Container * pCon = pCurColumn->getLastContainer();
				bool bDoneTabTOC = false;
				if(pCon && pCon->getContainerType() == FP_CONTAINER_TABLE)
				{
				        bDoneTabTOC = true;
					pOuterContainer = _getNext(pCon);
				}
				if(pCon && pCon->getContainerType() == FP_CONTAINER_TOC)
				{
					xxx_UT_DEBUGMSG(("Last Con was TOC \n"));
				        bDoneTabTOC = true;
					pOuterContainer = _getNext(pCon);
				}
				if(!bDoneTabTOC && isTOCTABLE)
				{
				        if(pCon)
					{
					      pOuterContainer = _getNext(pCon);
					}
					else
					{
					      pOuterContainer = nullptr;
					      pPrevColumn = pCurColumn;
					      pCurColumn = nullptr;
					      pLastContainerToKeep = nullptr;
					      break;
					}
				}
//				pCurColumn->validate();
				pPrevColumn = pCurColumn;
				pCurColumn = static_cast<fp_Column *>(pCurColumn->getNext());
					// This is only relevant for the initial column. All
					// other columns should flush their entire content.
				pLastContainerToKeep = nullptr;
				xxx_UT_DEBUGMSG(("Last of bump loop pCurColumn %x \n",pCurColumn));
			}

		}
		else
		{
			UT_ASSERT((!pLastContainerToKeep) || 
					  (pCurColumn->getLastContainer() == pLastContainerToKeep));

			bool bTableTest = false;
			bool bTOCTest = false;
			if(pOuterContainer)
				bTableTest = (pOuterContainer->getContainerType() == 
							  FP_CONTAINER_TABLE);
			if(pOuterContainer)
				bTOCTest = (pOuterContainer->getContainerType() == 
							  FP_CONTAINER_TOC);
			pCurColumn->layout();

			// pCurColumn->layout() might delete a broken table or TOC; fixup.
			if(bTableTest &&
			   pOuterContainer != pCurColumn->getLastContainer())
			{
				pOuterContainer =  _getNext(pCurColumn->getLastContainer());
				bTableTest = true;
			}
			if(bTOCTest &&
			   pOuterContainer != pCurColumn->getLastContainer())
			{
				pOuterContainer =  _getNext(pCurColumn->getLastContainer());
				bTOCTest = true;
			}
			//			pCurColumn->validate();
			pPrevColumn = pCurColumn;
			pCurColumn = static_cast<fp_Column *>(pCurColumn->getNext());
			if(pCurColumn == nullptr && (bTableTest || bTOCTest) && pOuterContainer != nullptr)
			{
				if(pOuterContainer->isVBreakable())
				{
					pCurColumn = static_cast<fp_Column *>(m_pDocSec->getNewContainer(nullptr));
				}
				else
				{
					pCurColumn = static_cast<fp_Column *>(m_pDocSec->getNewContainer(pOuterContainer));
				}
			}
			else if(pCurColumn == nullptr && pLastContainerToKeep && _getNext(pLastContainerToKeep))
			{
				fp_Container * pCon = _getNext(pLastContainerToKeep);
				if(pCon->isVBreakable())
				{
					pCurColumn =  static_cast<fp_Column *>(m_pDocSec->getNewContainer(nullptr));
				}
				else
				{
					pCurColumn =  static_cast<fp_Column *>(m_pDocSec->getNewContainer(pCon));
				}
			}
		}
		if(pCurColumn == nullptr && pLastContainerToKeep && _getNext(pLastContainerToKeep))
		{
			fp_Container * pCon = _getNext(pLastContainerToKeep);
			if(pCon->isVBreakable())
			{
				pCurColumn =  static_cast<fp_Column *>(m_pDocSec->getNewContainer(nullptr));
			}
			else
			{
				pCurColumn =  static_cast<fp_Column *>(m_pDocSec->getNewContainer(pCon));
			}
		}
//
// check for wrapped objects on last page
//
		if(pCurColumn == nullptr)
		{
			UT_ASSERT(pOuterContainer == nullptr);
			fp_Page * pPage = pPrevColumn->getPage();
			UT_sint32 iPage = m_pDocSec->getDocLayout()->findPage(pPage);
			m_pDocSec->getDocLayout()->setFramePageNumbers(iPage);
			fp_Container * pNextContainer = pPage->updatePageForWrapping(pCurColumn);
			xxx_UT_DEBUGMSG(("Returned container updatePage %x \n",pNextContainer));
			if(pNextContainer == nullptr)
			{
				pCurColumn = nullptr;
				pOuterContainer = nullptr;
			}
			else
			{
				pOuterContainer = pNextContainer;
			}
		}
		if(pCurContainer && (pCurContainer->getDocSectionLayout() != m_pDocSec))
		{
		        pCurColumn = nullptr;
		}
//
// Loop back for next pCurContainer. Finish if pCurColumn == nullptr.
//
		xxx_UT_DEBUGMSG(("fb_ColumnBreaker:: Finished this column, doing next now. \n"));
	}
//
// End of massive while loop here
//

	return 0; // TODO return code
}


/*
  Check if a vertical breakable container (a table or a TOC) can fit in the column. The function 
  breaks (or rebreak) the container if necessary. If the container is broken, it is the last 
  element added to a given column. The function returns true if the container can fit in the column
  and false otherwise.
 */

bool fb_ColumnBreaker::_checkVBreakableContainer(fp_Container * pContainer, UT_sint32 iAvail)
{
	UT_ASSERT((pContainer->getContainerType() == FP_CONTAINER_TABLE) ||
			  (pContainer->getContainerType() == FP_CONTAINER_TOC));
	fp_VerticalContainer * pVCon = static_cast<fp_VerticalContainer*>(pContainer);
	UT_sint32 iBreakAt = 0;
	if (!pVCon->getNext())
	{
		// This is the last segment of the object (possibly the only segment)
		if (pVCon->getHeight() <= iAvail)
		{
			return true;
		}
		else
		{
			iBreakAt = pVCon->wantVBreakAt(iAvail-1);
			pVCon->setLastWantedVBreak(iBreakAt);
		}
	}
	else
	{
		iBreakAt = pVCon->wantVBreakAt(iAvail-1);
		if (iBreakAt != pVCon->getLastWantedVBreak())
		{
			pVCon->deleteBrokenAfter(true);
			pVCon->setLastWantedVBreak(iBreakAt);
			if (iBreakAt < 0)
			{
				return true;
			}
		}
		else
		{
			if (iBreakAt < 0)
			{
				UT_ASSERT_HARMLESS(UT_SHOULD_NOT_HAPPEN);
				pVCon->deleteBrokenAfter(true);
			}
			return true;
		}
	}
	
	/* Break container */

	UT_DEBUGMSG(("breakTable column: iAvail %d actual break at %d \n",iAvail,iBreakAt));

	//
	// Look to see if the table can be broken and if the break is sufficently large. 
	// If not, the table is moved to the next column
	//
	if(iBreakAt < FP_TABLE_MIN_BROKEN_HEIGHT)
	{
		return false;
	}

	fp_VerticalContainer * pBroke = nullptr;
	UT_ASSERT(iBreakAt <= (iAvail-1));

	//
	// OK we can break this table and keep some of it in this column. The
	// rest goes into the next column.
	//
	// Look to see if this table is broken.
	//
	if(!pVCon->getFirstBrokenContainer())
	{
		//
		// Break it at 0 first.
		//
		xxx_UT_DEBUGMSG(("SEVIOR: Breaking Master iBreakAt %d yloc = %d \n",iBreakAt,pTab->getY()));
		pVCon->VBreakAt(0);
		pBroke = static_cast<fp_VerticalContainer *>(pVCon->getFirstBrokenContainer());
		if (!pBroke)
		{
			UT_ASSERT(UT_SHOULD_NOT_HAPPEN);
			pBroke = pVCon;
		}
	}
	else
	{
		pBroke = pVCon;
	}
	
	//
	// When we break the table, the bit broken will be placed after the current
	// table in the column. This then becomes the offending container and will
	// be bumped into the next column. Pretty cool eh ? :-)
	//
	fp_ContainerObject * pNewCon = pBroke->VBreakAt(iBreakAt);
	UT_ASSERT(pBroke->getHeight() > 0);
	if(!pNewCon)
	{
		return false;
	}
	UT_ASSERT(pNewCon->getHeight() > 0);
	xxx_UT_DEBUGMSG(("SEVIOR: Created broken object %p height %d \n",pNewCon,pNewCon->getHeight()));
	return true;
}

/*
  get the container that follows pCon in the section. Returns nullptr
  if pCon is the last container of the section.
 */

fp_Container * fb_ColumnBreaker::_getNext(fp_Container * pCon)
{
	UT_return_val_if_fail(pCon,nullptr);
	fp_Container * pNext = nullptr;
	if(pCon->getContainerType() != FP_CONTAINER_ENDNOTE)
	{
		pNext = pCon->getNextContainerInSection();
		if(pNext)
		{
			UT_return_val_if_fail(pNext->getDocSectionLayout() == m_pDocSec,nullptr);
		}
		if(pNext != nullptr)
		{
			xxx_UT_DEBUGMSG(("_getNext: 1 Returning %p \n",pNext));
			return pNext;
		}
		xxx_UT_DEBUGMSG(("_getNext: Returning First endnote \n"));
		pNext = m_pDocSec->getFirstEndnoteContainer();
		xxx_UT_DEBUGMSG(("_getNext: Returning endnote pNext %x \n",pNext));
#if DEBUG
		if(pNext)
		{
			UT_ASSERT(pNext->getContainerType() == FP_CONTAINER_ENDNOTE);
		}
#endif
	}
	else
	{
		xxx_UT_DEBUGMSG(("_getNext: Returning next endnote \n"));
		pNext = static_cast<fp_Container *>(pCon->getNext());
		xxx_UT_DEBUGMSG(("_getNext: Returning endnote pNext %x \n",pNext));
#if DEBUG
		if(pNext)
		{
			UT_ASSERT(pNext->getContainerType() == FP_CONTAINER_ENDNOTE);
		}
#endif
	}
#if DEBUG
	if(pNext)
	{
		UT_ASSERT(pNext->getContainerType() != FP_CONTAINER_FRAME);
	}
#endif
	xxx_UT_DEBUGMSG(("_getNext: 2 Returning %p \n",pNext));

	return pNext;
}
