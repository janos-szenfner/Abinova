/* -*- mode: C++; tab-width: 4; c-basic-offset: 4; indent-tabs-mode: t -*- */
/* Abinova
 * Copyright (C) 1998-2000 AbiSource, Inc.
 * Copyright (c) 2001,2002 Tomas Frydrych
 * Copyright (c) 2016-2025 Hubert Figuière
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

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif
#define BENCHLAYOUT 0
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>
#include <string.h>
#include <locale.h>
#include <gio/gio.h>
#include <vector>
#include <algorithm>

#include "ut_assert.h"
#include "ut_debugmsg.h"
#include "ut_go_file.h"
#include "ut_growbuf.h"
#include "ut_misc.h"
#include "ut_units.h"
#include "ut_locale.h"
#include "ut_std_string.h"
#include "ut_string.h"
#include "ut_bytebuf.h"
#include "ut_string_class.h"
#include "ut_timer.h"
#include "ut_Language.h"
#include "ut_uuid.h"
#include "ut_std_string.h"

#include "xav_View.h"
#include "fl_DocLayout.h"
#include "fl_BlockLayout.h"
#ifdef ENABLE_SPELL
#include "fl_Squiggles.h"
#endif
#include "fl_SectionLayout.h"
#include "fl_AutoNum.h"
#include "fp_Page.h"
#include "fp_PageSize.h"
#include "fp_Column.h"
#include "fp_Line.h"
#include "fp_Run.h"
#include "fp_AnnotationRun.h"
#include "fp_TextRun.h"
#include "fg_Graphic.h"
#include "fg_GraphicRaster.h"
#include "pd_Document.h"
#include "pd_Style.h"
#include "px_CR_Span.h"
#include "pp_Property.h"
#include "pp_AttrProp.h"
#include "gr_Graphics.h"
#include "gr_Painter.h"
#include "gr_DrawArgs.h"
#include "ie_types.h"
#include "xap_App.h"
#include "xap_Frame.h"
#include "xap_Clipboard.h"
#include "ap_TopRuler.h"
#include "ap_LeftRuler.h"
#include "ap_Prefs.h"
#include "ap_Strings.h"
#include "fd_Field.h"
#include "pf_Frag_Object.h"
#include "pf_Frag_Strux.h"
#include "fp_FootnoteContainer.h"
#include "fv_CoverAssets.h"
#include "fv_ViewDoubleBuffering.h"

#ifdef ENABLE_SPELL
#include "spell_manager.h"
#if 1
// todo: work around to remove the INPUTWORDLEN restriction for pspell
#include "ispell_def.h"
#endif
#endif

#include "ut_rand.h"
#include "fp_TableContainer.h"
#include "fl_FootnoteLayout.h"
#include "fl_ContainerLayout.h"
#include "fl_TOCLayout.h"
#include "pp_Revision.h"

#include "ap_Dialog_SplitCells.h"
#include "ev_Mouse.h"
#include "fv_View.h"

// RIVERA
#include "ap_Dialog_Annotation.h"
#include "xap_Dialog.h"
#include "xap_DialogFactory.h"
#include "xap_Zotero.h"
#include "ap_Dialog_Id.h"

// NB -- irrespective of this size, the piecetable will store
// at max BOOKMARK_NAME_LIMIT of chars as defined in pf_Frag_Bookmark.h
#define BOOKMARK_NAME_SIZE 30
#define CHECK_WINDOW_SIZE if(getWindowHeight() < 20) return;
#if BENCHLAYOUT
#include <time.h>
#endif

#include "pd_DocumentRDF.h"

/****************************************************************/

void FV_View::cmdUnselectSelection(void)
{
	_clearSelection();
}


/*!
  Move point a number of character positions
  \param bForward True if moving forward
  \param count Number of char positions to move

  \note Cursor movement while there's a selection has the effect of
		clearing the selection. And only that. See bug 993.
*/
void FV_View::cmdCharMotion(bool bForward, UT_uint32 count)
{
	if (!isSelectionEmpty())
	{
		_moveToSelectionEnd(bForward);
		_fixInsertionPointCoords();
		_ensureInsertionPointOnScreen();
		notifyListeners(AV_CHG_MOTION);
		return;
	}

	PT_DocPosition iPoint = getPoint();
	if (!_charMotion(bForward, count))
	{
		if(bForward)
		{
//
// Reached end of document.
//
			UT_DEBUGMSG(("SEVIOR: Reached end of document \n"));
			m_bPointEOL = true;
		}
		else
		{
		        if(m_bInsertAtTablePending)
			{
			      m_iInsPoint = iPoint;
			}
			else
			{
			      _setPoint(iPoint);
			}
		}

		bool bOK = true;
		while(bOK && !isPointLegal() && (getPoint() > 2))
		{
			bOK = _charMotion(false,1);
		}
	}
	else
	{
		PT_DocPosition iPoint1 = getPoint();
		if ( iPoint1 == iPoint )
		{
			if(!_charMotion(bForward, count))
			{
				_setPoint(iPoint);
				_fixInsertionPointCoords();
				_ensureInsertionPointOnScreen();
				notifyListeners(AV_CHG_MOTION);
				return;
			}
			if(!isPointLegal())
			{
				_setPoint(iPoint);
				_fixInsertionPointCoords();
				_ensureInsertionPointOnScreen();
				notifyListeners(AV_CHG_MOTION);
				return;
			}
		}
	}
	_fixInsertionPointCoords();
	_ensureInsertionPointOnScreen();
	notifyListeners(AV_CHG_MOTION);
}


/*!
 * Split the merged cells located at the current point in the way specified
 * by iSplitType
  */
bool FV_View::cmdSplitCells(AP_CellSplitType iSplitType)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	const pf_Frag_Strux* cellSDH,*tableSDH;
	const pf_Frag_Strux* curSDH;
	const pf_Frag_Strux* prevCellSDH1,*prevCellSDH2;
	PT_DocPosition posTable,posCell,posFirstInsert,posEndTable;
	posFirstInsert = 0;
	UT_sint32 iLeft,iRight,iTop,iBot;
	UT_sint32 jLeft,jRight,jTop,jBot;
	PT_DocPosition posCol = getPoint();
	if(!isInTable(posCol))
	{
		return false;
	}
	getCellParams(posCol, &iLeft, &iRight,&iTop,&iBot);
	std::string sCellProps;
	getCellFormat(posCol,sCellProps);
//
// Find the Row and column of the cell at the current point. The strategy
// will be insert a new cell with the same (row/col depending on the split)
// and to adjust the rest of the table past this point.
//
	UT_sint32 rowSpan = iBot - iTop;
	UT_sint32 colSpan = iRight - iLeft;
	bool bRes = m_pDoc->getStruxOfTypeFromPosition(posCol,PTX_SectionCell,&cellSDH);
	bRes = m_pDoc->getStruxOfTypeFromPosition(posCol,PTX_SectionTable,&tableSDH);
	UT_return_val_if_fail(bRes, false);

	posTable = m_pDoc->getStruxPosition(tableSDH) + 1;
	posCell = m_pDoc->getStruxPosition(cellSDH);
	const pf_Frag_Strux* endTableStrux = m_pDoc->getEndTableStruxFromTableStrux(tableSDH);
	posEndTable = m_pDoc->getStruxPosition(endTableStrux);
	fl_TableLayout * pTL = static_cast<fl_TableLayout*>(m_pDoc->getNthFmtHandle(tableSDH,m_pLayout->getLID()));
	UT_return_val_if_fail(pTL, false);
	// Get the attributes and properties of the current block. These attributes and properties
	// will be copied in the new cell.
	fl_BlockLayout * pBL = getBlockAtPosition(getPoint());
	const PP_AttrProp * pAP = nullptr;
	m_pDoc->getAttrProp(m_pDoc->getAPIFromStrux(pBL->getStruxDocHandle()), &pAP);
	UT_return_val_if_fail(pAP, false);

//
// Got all we need, now set things up to do the insert nicely
//
	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();

	// Turn off list updates

	m_pDoc->disableListUpdates();
	m_pDoc->beginUserAtomicGlob();
	if (!isSelectionEmpty())
	{
		_clearSelection();
	}
	m_pDoc->setDontImmediatelyLayout(true);
	//
	// Now trigger a rebuild of the whole table by sending a changeStrux to the table strux
	// with property table-wait-index incremented by 1 so that it is set to a value different from 0.
	//
	PP_PropertyVector tableProps = {
		"table-wait-index",	UT_std_string_sprintf("%d",pTL->getTableWaitIndex() + 1)
	};
	m_pDoc->changeStruxFmt(PTC_AddFmt, posTable, posTable, PP_NOPROPS, tableProps, PTX_SectionTable);

	UT_sint32 splitLeft,splitRight,splitTop,splitBot;
	splitLeft = splitRight = 0;
	UT_sint32 newLeft,newRight,newTop,newBot;
	newTop = newBot = 0;
	UT_sint32 numRows = 0;
	UT_sint32 numCols = 0;
	bool bDoSplitSolidHori = false;
	bool bDoSplitSolidVert = false;
//
// OK now insert the cell and do the update
//
	m_pDoc-> getRowsColsFromTableStrux(tableSDH, isShowRevisions(), getRevisionLevel(), &numRows, &numCols);

	if(iSplitType <= hori_right)
	{
//
// This is similar to "insert column"
//
		if(iSplitType ==  hori_left)
		{
			splitLeft = iLeft;
			splitRight = iLeft+1;
		}
		else if(iSplitType ==  hori_mid)
		{
			splitLeft = iLeft;
			if(colSpan == 1)
			{
				bDoSplitSolidHori = true;
				splitRight = iLeft+1;
			}
			else
			{
				splitRight = iLeft + colSpan/2;
			}
		}
		else if(iSplitType ==  hori_right)
		{
			splitLeft = iLeft;
			splitRight = iRight -1;
		}
		splitTop = iTop;
		splitBot = iBot;
		newTop = iTop;
		newBot = iBot;
		if(!bDoSplitSolidHori)
		{
			newLeft = splitRight;
			newRight = iRight;
		}
		else
		{
			newLeft = splitRight;
			newRight = newLeft+1;
		}

	}
	else
	{
		if(iSplitType ==  vert_above)
		{
			newTop = iTop;
			newBot = iTop +1;
		}
		else if(iSplitType ==  vert_mid)
		{
			newTop = iTop;
			if(rowSpan == 1)
			{
				bDoSplitSolidVert = true;
				newBot = newTop+1;
			}
			else
			{
				newBot = iTop + rowSpan/2;
			}
		}
		else if(iSplitType ==  vert_below)
		{
			newTop = iTop;
			newBot = iBot -1;
		}
//
// we need to get the location of where to place this cell.
//
		splitLeft = iLeft;
		splitRight = iRight;
		newLeft = iLeft;
		newRight = iRight;
		if(!bDoSplitSolidVert)
		{
			splitTop = newBot;
			splitBot = iBot;
		}
		else
		{
			newTop = iTop;
			newBot = newTop+1;
			splitTop = newBot;
			splitBot = splitTop+1;
		}
//
// OK now we have to find the place to insert this. It should be the cell
// immediately after (splitTop,splitLeft)
//
//(except if it's a splitSolidVert in which case it should be placed as the
// next next on the row in the first cell before (splitleft,splittop)
//
		if(bDoSplitSolidVert)
		{
//
// OK start with cellSDH and scan until we either reach the end of the table
// or we find a cell past where splitcell should be. Then we insert the cell
// at where cell just after splitcell is.
//
			bool bStop = false;
			curSDH = cellSDH;
			while(!bStop)
			{
				posCell = m_pDoc->getStruxPosition(curSDH)+1;
				bRes = getCellParams(posCell,&jLeft,&jRight,&jTop,&jBot);
				UT_ASSERT(bRes);
				if(jTop >= splitTop)
				{
//
// Found it!
//
					bStop = true;
					posCell = m_pDoc->getStruxPosition(curSDH);
					break;
				}
				bRes = m_pDoc->getNextStruxOfType(curSDH,PTX_SectionCell,&curSDH);
				if(!bRes)
				{
					bStop = true;
					posCell = m_pDoc->getStruxPosition(endTableStrux);
					break;
				}
				posCell = m_pDoc->getStruxPosition(curSDH);
				if(posCell > posEndTable)
				{
					bStop = true;
					posCell = m_pDoc->getStruxPosition(endTableStrux);
					break;
				}
			}
		}
		else
		{
			jTop = splitTop;
			jBot = jTop+1;
			jLeft = splitRight;
			if(jLeft >= numCols)
			{
				jLeft = 0;
				jTop += 1;
				jBot +=1;
			}	
			jRight = jLeft+1;
			if(jTop >= numRows)
			{
//
// Place right before endTable Strux
//
				if (endTableStrux == nullptr)
				{
					//
					// Disaster! the table structure in the piecetable is screwed.
					// we're totally stuffed now.
					UT_ASSERT(UT_SHOULD_NOT_HAPPEN);
					return false;
				}
				posCell = m_pDoc->getStruxPosition(endTableStrux);
			}
			else
			{
//
// now we have to loop until we find a cell precisely at jLeft,jTop
//
				bool bFound = false;
				while(!bFound)
				{
					curSDH = m_pDoc-> getCellStruxFromRowCol(tableSDH,isShowRevisions(), getRevisionLevel(), jTop,jLeft);
					if (curSDH == nullptr)
					{
						endTableStrux = m_pDoc->getEndTableStruxFromTableStrux(tableSDH);
						if(endTableStrux == nullptr)
						{
							//
							// Disaster! the table structure in the piecetable is screwed.
							// we're totally stuffed now.
							UT_ASSERT(UT_SHOULD_NOT_HAPPEN);
							return false;
						}
						posCell = m_pDoc->getStruxPosition(endTableStrux);
						bFound = true;
					}
					UT_sint32 kLeft,kRight,kTop,kBot;
					PT_DocPosition posTmp = m_pDoc->getStruxPosition(curSDH)+1;
					getCellParams(posTmp,&kLeft,&kRight,&kTop,&kBot);
					if((kLeft == jLeft) && (kTop == jTop))
					{
						bFound = true;
						posCell = m_pDoc->getStruxPosition(curSDH);
					}
					else
					{
						jLeft++;
						jRight++;
						if(jLeft >= numCols)
						{
							jLeft = 0;
							jTop++;
							jRight =1;
							jBot++;
						}
						if(jTop >= numRows)
						{
							endTableStrux = m_pDoc->getEndTableStruxFromTableStrux(tableSDH);
							if (endTableStrux == nullptr)
							{
								//
								// Disaster! the table structure in the piecetable is screwed.
								// we're totally stuffed now.
								UT_ASSERT(UT_SHOULD_NOT_HAPPEN);
								return false;
							}
							posCell = m_pDoc->getStruxPosition(endTableStrux);
							bFound = true;
						}
					}
				}
			}
		}
	}
//
// OK build the table properties
//
	std::string sRowTop = "top-attach";
	std::string sRowBot = "bot-attach";
	std::string sColLeft = "left-attach";
	std::string sColRight = "right-attach";
	std::string sTop = UT_std_string_sprintf("%d", splitTop);
	std::string sBot = UT_std_string_sprintf("%d", splitBot);
	std::string sLeft = UT_std_string_sprintf("%d", splitLeft);
	std::string sRight = UT_std_string_sprintf("%d", splitRight);
	UT_std_string_setProperty(sCellProps, sRowTop, sTop);
	UT_std_string_setProperty(sCellProps, sRowBot, sBot);
	UT_std_string_setProperty(sCellProps, sColLeft, sLeft);
	UT_std_string_setProperty(sCellProps, sColRight, sRight);
	UT_DEBUGMSG(("Cells props for new cell:\n  %s \n", sCellProps.c_str()));
//
// Insert the cell
//
	PP_PropertyVector atts = {
		"props", ""
	};
	atts[1] = sCellProps;
	bRes = m_pDoc->insertStrux(posCell, PTX_SectionCell, atts, PP_NOPROPS);
	bRes = m_pDoc->insertStrux(posCell+1,PTX_Block,pAP->getAttributes(),pAP->getProperties());
	posFirstInsert = posCell + 2;
//
// Save the cell SDH for later..
//
	m_pDoc->getStruxOfTypeFromPosition(posCell + 1, PTX_SectionCell, &prevCellSDH1);

	bRes = m_pDoc->insertStrux(posCell+2,PTX_EndCell);

// Changes the props of the new cell
	sTop = UT_std_string_sprintf("%d", newTop);
	sBot = UT_std_string_sprintf("%d", newBot);
	sLeft = UT_std_string_sprintf("%d", newLeft);
	sRight = UT_std_string_sprintf("%d", newRight);
	UT_std_string_setProperty(sCellProps, sRowTop, sTop);
	UT_std_string_setProperty(sCellProps, sRowBot, sBot);
	UT_std_string_setProperty(sCellProps, sColLeft, sLeft);
	UT_std_string_setProperty(sCellProps, sColRight, sRight);
	posCell = m_pDoc->getStruxPosition(cellSDH)+1;
	UT_DEBUGMSG(("New Cells props for old cell:\n  %s \n",sCellProps.c_str()));
	atts[1] = sCellProps;
	UT_DebugOnly<bool> bres = m_pDoc->changeStruxFmt(PTC_AddFmt, posCell, posCell, atts, PP_NOPROPS, PTX_SectionCell);
	UT_ASSERT(bres);
	m_pDoc->getStruxOfTypeFromPosition(posCell, PTX_SectionCell, &prevCellSDH2);
	if(bDoSplitSolidHori)
	{
//
// OK now we have to adjust all the cells with left or right >= splitleft
// If left of a given cell is < splitLeft it is not adjusted but the right
// of the cell if it's > splitleft is incremented. In this way our new cell
// span two columns
//
		UT_sint32 myleft,myright,mytop,mybot;
//
// start at the first cell and scan through the table adjusting each cell.
//
		bres = m_pDoc->getStruxOfTypeFromPosition(posTable+1,PTX_SectionCell,&cellSDH);
		UT_ASSERT(bres);
		bool bStop= false;
		while(!bStop)
		{
			posCell = m_pDoc->getStruxPosition(cellSDH)+1;
			bres = getCellParams(posCell,&myleft,&myright,&mytop,&mybot);
			UT_ASSERT(bres);
			bool bChange =false;
			if((cellSDH == prevCellSDH1) || (cellSDH == prevCellSDH2))
			{
//
// Igore me!
//
				bChange = false;
			}
			else 
			{
				if(myright> splitLeft)
				{
					myright++;
					bChange = true;
				}
				if(myleft>splitLeft)
				{
					myleft++;
					bChange = true;
				}
				if(bChange)
				{
// Changes the props of the cell
					sTop = UT_std_string_sprintf("%d", mytop);
					sBot = UT_std_string_sprintf("%d", mybot);
					sLeft = UT_std_string_sprintf("%d", myleft);
					sRight = UT_std_string_sprintf("%d", myright);
					UT_std_string_setProperty(sCellProps, sRowTop, sTop);
					UT_std_string_setProperty(sCellProps, sRowBot, sBot);
					UT_std_string_setProperty(sCellProps, sColLeft, sLeft);
					UT_std_string_setProperty(sCellProps, sColRight, sRight);
					atts[1] = sCellProps;
					m_pDoc->changeStruxFmt(PTC_AddFmt, posCell, posCell, atts, PP_NOPROPS, PTX_SectionCell);
				}
			}
			if(!m_pDoc->getNextStruxOfType(cellSDH,PTX_SectionCell,&cellSDH))
			{
				bStop = true;
				break;
			}
			posCell = m_pDoc->getStruxPosition(cellSDH);
			if(posCell > posEndTable)
			{
				bStop = true;
				break;
			}
		}
	}
	if(bDoSplitSolidVert)
	{
//
// OK now we have to adjust all the cells with top or bot >= newTop
// If top of a given cell is < newTop it is not adjusted but the bot
// of the cell if it's > newTop is incremented. In this way our new cell
// spans two rows
//
		UT_sint32 myleft,myright,mytop,mybot;
//
// start at the first cell and scan through the table adjusting each cell.
//
		m_pDoc->getStruxOfTypeFromPosition(posTable+1,PTX_SectionCell,&cellSDH);
		bool bStop= false;
		while(!bStop)
		{
			posCell = m_pDoc->getStruxPosition(cellSDH) +1;
			getCellParams(posCell,&myleft,&myright,&mytop,&mybot);
			bool bChange =false;
			if((cellSDH == prevCellSDH1) || (cellSDH == prevCellSDH2))
			{
//
// Igore me!
//
				bChange = false;
			}
			else 
			{
				if(mytop>newTop)
				{
					mytop++;
					bChange = true;
				}
				if(mybot>newTop)
				{
					mybot++;
					bChange = true;
				}
				if(bChange)
				{
// Changes the props of the cell
					sTop = UT_std_string_sprintf("%d", mytop);
					sBot = UT_std_string_sprintf("%d", mybot);
					sLeft = UT_std_string_sprintf("%d", myleft);
					sRight = UT_std_string_sprintf("%d", myright);
					UT_std_string_setProperty(sCellProps, sRowTop, sTop);
					UT_std_string_setProperty(sCellProps, sRowBot, sBot);
					UT_std_string_setProperty(sCellProps, sColLeft, sLeft);
					UT_std_string_setProperty(sCellProps, sColRight, sRight);
					atts[1] = sCellProps;
					m_pDoc->changeStruxFmt(PTC_AddFmt, posCell, posCell, atts, PP_NOPROPS, PTX_SectionCell);
				}
			}
			if(!m_pDoc->getNextStruxOfType(cellSDH,PTX_SectionCell,&cellSDH))
			{
				bStop = true;
				break;
			}
			posCell = m_pDoc->getStruxPosition(cellSDH);
			if(posCell > posEndTable)
			{
				bStop = true;
				break;
			}
		}
	}

	//
	// Now trigger a rebuild of the whole table by sending a changeStrux to the table strux
	// with the property table-wait-index decremented by 1 and removed if it is equal to 0.
	//
	if (pTL->getTableWaitIndex() == 1)
	{
		m_pDoc->changeStruxFmt(PTC_RemoveFmt, posTable, posTable, PP_NOPROPS, tableProps, PTX_SectionTable);
	}
	else
	{
		tableProps[1] =	UT_std_string_sprintf("%d", pTL->getTableWaitIndex() - 1);
		m_pDoc->changeStruxFmt(PTC_AddFmt, posTable, posTable, PP_NOPROPS, tableProps, PTX_SectionTable);
	}
//
// OK finish everything off with the various parameters which allow the formatter to
// be updated.
//
	m_pDoc->setDontImmediatelyLayout(false);

	// Signal PieceTable Changes have finished
	_restorePieceTableState();
	_generalUpdate();

	m_pDoc->endUserAtomicGlob();

	// restore updates and clean up dirty lists
	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();
// Put the insertion point in a legal position
//
	setPoint(posFirstInsert);
	_fixInsertionPointCoords();
	_ensureInsertionPointOnScreen();
	notifyListeners(AV_CHG_MOTION);
	return true;
}

/*!
 * Split the cell holding the point into nPieces along one axis, built on
 * top of the binary cmdSplitCells(): a mid split halves the piece at an
 * existing grid line, and on a unit-span piece it inserts a new grid
 * line so the piece can keep multiplying.  The mid split keeps the first
 * half on the original strux and lands the point inside the second
 * half, so the second half is always recursed first — grid-line inserts
 * during the first half's recursion would otherwise shift the second
 * half's attaches out from under it.
 */
static void s_splitCellAxis(FV_View * pView, PT_DocPosition posTable,
							UT_sint32 nPieces, bool bRows)
{
	if (nPieces <= 1)
	{
		return;
	}
	UT_sint32 iLeft, iRight, iTop, iBot;
	if (!pView->getCellParams(pView->getPoint(), &iLeft, &iRight, &iTop, &iBot))
	{
		return;
	}
	const UT_sint32 span = bRows ? (iBot - iTop) : (iRight - iLeft);
	if (span <= 1)
	{
		// a unit-span piece can only grow by inserting a grid line; the
		// mid split inserts one beside the point cell (the original
		// piece is then finished) and parks the point in the remainder
		pView->cmdSplitCells(bRows ? vert_mid : hori_mid);
		s_splitCellAxis(pView, posTable, nPieces - 1, bRows);
		return;
	}
	const UT_sint32 half = span / 2;
	// proportional piece quota per half keeps the split balanced
	UT_sint32 nFirst = static_cast<UT_sint32>(
		double(nPieces) * double(half) / double(span) + 0.5);
	nFirst = UT_MAX(1, UT_MIN(nPieces - 1, nFirst));
	const UT_sint32 nSecond = nPieces - nFirst;
	pView->cmdSplitCells(bRows ? vert_mid : hori_mid);
	s_splitCellAxis(pView, posTable, nSecond, bRows);
	// the first half keeps the original top/left attach
	const PT_DocPosition posFirst = pView->findCellPosAt(posTable, iTop, iLeft);
	if (posFirst > 0)
	{
		pView->setPoint(posFirst + 1);
		s_splitCellAxis(pView, posTable, nFirst, bRows);
	}
}

/*!
 * Word-style "Split Cells" dialog counts: split the cell under the
 * point into nRows x nCols pieces.  Rows are split first — column ops
 * never touch row attaches, so the per-piece relocation points stay
 * valid through the column pass.  One undo glob for the whole thing.
 */
bool FV_View::cmdSplitCellsInto(UT_sint32 nRows, UT_sint32 nCols)
{
	if (!isInTable(getPoint()))
	{
		return false;
	}
	nRows = UT_MAX(1, UT_MIN(64, nRows));
	nCols = UT_MAX(1, UT_MIN(64, nCols));
	if (nRows * nCols <= 1)
	{
		return true;
	}
	const pf_Frag_Strux * tableSDH = nullptr;
	if (!m_pDoc->getStruxOfTypeFromPosition(getPoint(), PTX_SectionTable, &tableSDH)
		|| !tableSDH)
	{
		return false;
	}
	const PT_DocPosition posTable = m_pDoc->getStruxPosition(tableSDH) + 1;
	UT_sint32 iLeft, iRight, iTop, iBot;
	getCellParams(getPoint(), &iLeft, &iRight, &iTop, &iBot);
	const UT_sint32 bandTop = iTop;
	const UT_sint32 bandLeft = iLeft;

	m_pDoc->beginUserAtomicGlob();
	s_splitCellAxis(this, posTable, nRows, true);
	// walk the row-band pieces: every piece still contains column
	// bandLeft and their top attaches partition the band contiguously
	std::vector<UT_sint32> rowTops;
	UT_sint32 cursor = bandTop;
	for (UT_sint32 i = 0; i < nRows; i++)
	{
		const PT_DocPosition posCell = findCellPosAt(posTable, cursor, bandLeft);
		if (posCell <= 0)
		{
			break;
		}
		UT_sint32 l, r, t, b;
		getCellParams(posCell + 1, &l, &r, &t, &b);
		rowTops.push_back(t);
		if (b <= cursor)
		{
			break;
		}
		cursor = b;
	}
	for (UT_sint32 top : rowTops)
	{
		const PT_DocPosition posCell = findCellPosAt(posTable, top, bandLeft);
		if (posCell <= 0)
		{
			continue;
		}
		setPoint(posCell + 1);
		s_splitCellAxis(this, posTable, nCols, false);
	}
	// park the point in the top-left piece
	const PT_DocPosition posFirst = findCellPosAt(posTable, bandTop, bandLeft);
	if (posFirst > 0)
	{
		setPoint(posFirst + 1);
	}
	m_pDoc->endUserAtomicGlob();
	updateScreen(false);
	return true;
}

/*!
 * Word-style Convert Text to Table: replace the current selection with
 * a table and distribute its text into cells.
 *   szSep:   "auto" | "tabs" | "commas" | "spaces" | "paras" |
 *            "other" | "all"      (""/unknown = auto)
 *   sepChar: the delimiter when szSep=="other" (first char used)
 *   nCols:   forced column count; <= 0 auto-detects.  Delimiter modes
 *            merge trailing cells back into the last column; "paras"
 *            lays one paragraph per cell out row-major.
 */
bool FV_View::cmdTextToTable(const char * szSep, UT_UCS4Char sepChar, UT_sint32 nCols)
{
	if (isSelectionEmpty())
	{
		return true;
	}
	PD_DocumentRange dr;
	getDocumentRangeOfCurrentSelection(&dr);
	UT_return_val_if_fail(dr.m_pos2 > dr.m_pos1, true);
	UT_UCS4Char * pSel = getTextBetweenPos(dr.m_pos1, dr.m_pos2);
	UT_return_val_if_fail(pSel, true);
	UT_UCS4String sSel(pSel);
	delete[] pSel;
	if (sSel.empty())
	{
		return true;
	}

	const std::string sMode = szSep ? szSep : "";
	bool bTabs = false, bCommas = false, bSpaces = false, bParas = false;
	if (sMode == "paras")
	{
		bParas = true;
	}
	else if (sMode == "commas")
	{
		bCommas = true;
	}
	else if (sMode == "spaces")
	{
		bSpaces = true;
	}
	else if (sMode == "tabs")
	{
		bTabs = true;
	}
	else if (sMode == "other" && sepChar)
	{ /* sepChar is the delimiter */ }
	else
	{
		// auto / "all": prefer tabs, then commas, then spaces
		const UT_UCS4Char * p = sSel.ucs4_str();
		for (size_t i = 0; i < sSel.size(); i++)
		{
			if (p[i] == UCS_TAB)
				bTabs = true;
			else if (p[i] == ',')
				bCommas = true;
			else if (p[i] == ' ')
				bSpaces = true;
		}
		if (sMode == "all")
		{ /* keep all three flags */ }
		else if (bTabs)
		{
			bCommas = bSpaces = false;
		}
		else if (bCommas)
		{
			bSpaces = false;
		}
	}
	auto isDelim = [&](UT_UCS4Char c) -> bool
	{
		if (sMode == "other")
			return c == sepChar;
		return (bTabs && c == UCS_TAB) || (bCommas && c == ',') ||
			(bSpaces && c == ' ');
	};

	// split into paragraphs
	std::vector<UT_UCS4String> paras;
	{
		const UT_UCS4Char * pBuf = sSel.ucs4_str();
		size_t iStart = 0;
		for (size_t i = 0; i <= sSel.size(); i++)
		{
			if (i < sSel.size() && pBuf[i] != '\n')
				continue;
			if (i > iStart)
				paras.push_back(sSel.substr(iStart, i - iStart));
			iStart = i + 1;
		}
	}
	if (paras.empty())
	{
		return true;
	}

	std::vector<std::vector<UT_UCS4String> > rows;
	if (bParas)
	{
		// one cell per paragraph, laid out row-major
		const size_t nPerRow = static_cast<size_t>(UT_MAX(1, nCols));
		for (size_t i = 0; i < paras.size(); i += nPerRow)
		{
			std::vector<UT_UCS4String> cells;
			for (size_t c = 0; c < nPerRow && i + c < paras.size(); c++)
			{
				cells.push_back(paras[i + c]);
			}
			rows.push_back(std::move(cells));
		}
	}
	else
	{
		// one row per paragraph, one cell per delimited field
		for (const auto & para : paras)
		{
			std::vector<UT_UCS4String> cells;
			const UT_UCS4Char * p = para.ucs4_str();
			size_t iCell = 0;
			for (size_t j = 0; j <= para.size(); j++)
			{
				if (j < para.size() && !isDelim(p[j]))
					continue;
				cells.push_back(para.substr(iCell, j - iCell));
				iCell = j + 1;
			}
			rows.push_back(std::move(cells));
		}
		if (nCols > 0)
		{
			// force the column count: cells past it merge into the last
			const UT_UCS4Char chSep = (sMode == "other") ? sepChar
				: bTabs ? UCS_TAB
				: bCommas ? ','
				: ' ';
			for (auto & r : rows)
			{
				if (static_cast<UT_sint32>(r.size()) <= nCols)
					continue;
				UT_UCS4String tail = r[nCols - 1];
				for (size_t k = nCols; k < r.size(); k++)
				{
					tail += chSep;
					tail += r[k];
				}
				r.resize(nCols);
				r[nCols - 1] = tail;
			}
		}
	}

	UT_uint32 nColsMax = 1;
	for (const auto & r : rows)
	{
		nColsMax = UT_MAX(nColsMax, static_cast<UT_uint32>(r.size()));
	}
	if (!bParas && nCols > 0)
	{
		nColsMax = static_cast<UT_uint32>(nCols);
	}
	const UT_uint32 nRows = static_cast<UT_uint32>(rows.size());

	PD_Document * pDoc = getDocument();
	UT_return_val_if_fail(pDoc, true);
	pDoc->beginUserAtomicGlob();
	// replaces the selection with the empty table
	cmdInsertTable(nRows, nColsMax, PP_NOPROPS);
	const pf_Frag_Strux * tableSDH = nullptr;
	if (pDoc->getStruxOfTypeFromPosition(getPoint(), PTX_SectionTable, &tableSDH))
	{
		PT_DocPosition posTable = pDoc->getStruxPosition(tableSDH) + 1;
		for (UT_uint32 r = 0; r < nRows; r++)
		{
			for (UT_uint32 c = 0; c < nColsMax && c < rows[r].size(); c++)
			{
				if (rows[r][c].empty())
					continue;
				PT_DocPosition posCell = findCellPosAt(posTable, r, c) + 1;
				if (posCell <= 0)
					continue;
				setPoint(posCell);
				cmdCharInsert(rows[r][c].ucs4_str(), static_cast<UT_uint32>(rows[r][c].size()));
			}
		}
	}
	pDoc->endUserAtomicGlob();
	updateScreen(false);
	return true;
}

void  FV_View::cmdSelectTOC(UT_sint32 x, UT_sint32 y)
{
	UT_sint32 xClick=0,yClick = 0;
	fp_Page* pPage = _getPageForXY(x,y,xClick,yClick);
	UT_return_if_fail(pPage);
	fl_TOCLayout * pTOCL = pPage->getLastMappedTOC();
	UT_return_if_fail(pTOCL);
	m_Selection.setTOCSelected(pTOCL);
	PT_DocPosition pos = pTOCL->getPosition();
	m_iInsPoint = pos+1;
	if(m_pG)
	{
		m_pG->allCarets()->disable();
	}
	m_countDisable++;
}

/*!
 * Ctrl+Click on a generated TOC entry: warp the caret to the source
 * heading the entry was generated from. Returns false when the click
 * was outside a TOC or the source could not be resolved (e.g. the
 * heading was deleted).
 */
bool FV_View::cmdGoToTOCEntry(UT_sint32 x, UT_sint32 y)
{
	UT_sint32 xClick = 0, yClick = 0;
	fp_Page* pPage = _getPageForXY(x, y, xClick, yClick);
	if(pPage == nullptr)
	{
		return false;
	}
	// mapXYToPosition records the TOC the click resolved to on the
	// page; generated TOC content all maps to one doc position, so
	// the clicked entry must be found by its on-screen line, not by
	// document position.
	getDocPositionFromXY(x, y);
	fl_TOCLayout * pTOCL = pPage->getLastMappedTOC();
	if(pTOCL == nullptr)
	{
		return false;
	}
	// find the fp_Line under the click inside this page's slice of
	// the TOC container
	fl_BlockLayout * pBL = nullptr;
	for(fp_Container * pCon = pTOCL->getFirstContainer(); pCon;
		pCon = static_cast<fp_Container *>(pCon->getNext()))
	{
		if(pCon->getPage() != pPage)
		{
			continue;
		}
		// container Y is parent-relative — accumulate up to the page
		UT_sint32 yCon = pCon->getY();
		for(fp_Container * pPar = pCon->getContainer(); pPar;
			pPar = pPar->getContainer())
		{
			yCon += pPar->getY();
		}
		UT_sint32 yLocal = yClick - yCon;
		for(UT_sint32 i = 0; i < pCon->countCons(); ++i)
		{
			fp_ContainerObject * pObj =
				static_cast<fp_ContainerObject *>(pCon->getNthCon(i));
			if(pObj == nullptr ||
			   pObj->getContainerType() != FP_CONTAINER_LINE)
			{
				continue;
			}
			fp_Line * pLine = static_cast<fp_Line *>(pObj);
			if(yLocal >= pLine->getY() &&
			   yLocal < pLine->getY() + pLine->getHeight())
			{
				pBL = pLine->getBlock();
				break;
			}
		}
		if(pBL)
		{
			break;
		}
	}
	if(pBL == nullptr)
	{
		return false;
	}
	PT_DocPosition posSource = 0;
	if(!pTOCL->getSourcePosForGenBlock(pBL, posSource))
	{
		return false;
	}
	if(!isSelectionEmpty())
	{
		_clearSelection();
	}
	_setPoint(posSource);
	_fixInsertionPointCoords();
	_ensureInsertionPointOnScreen();
	notifyListeners(AV_CHG_MOTION);
	return true;
}

// Word keeps the last few spots where the document was edited.
static const size_t FV_MAX_EDIT_POINTS = 4;

/*!
 * PL_EditPointTracker callback fired from PD_Document::notifyListeners
 * for every real change record.  Content edits push their position
 * onto the ring; the same records shift the remembered points so a
 * spot survives later inserts/deletes before it.
 */
void FV_View::recordEditPoint(const PX_ChangeRecord * pcr)
{
	UT_return_if_fail(pcr);
	const PT_DocPosition pos = pcr->getPosition();
	UT_uint32 iLen = 0;
	bool bInsert = false;
	switch(pcr->getType())
	{
	case PX_ChangeRecord::PXT_InsertSpan:
		iLen = static_cast<const PX_ChangeRecord_Span *>(pcr)->getLength();
		bInsert = true;
		break;
	case PX_ChangeRecord::PXT_InsertStrux:
	case PX_ChangeRecord::PXT_InsertObject:
		iLen = 1;
		bInsert = true;
		break;
	case PX_ChangeRecord::PXT_DeleteSpan:
		iLen = static_cast<const PX_ChangeRecord_Span *>(pcr)->getLength();
		break;
	case PX_ChangeRecord::PXT_DeleteStrux:
	case PX_ChangeRecord::PXT_DeleteObject:
		iLen = 1;
		break;
	default:
		// formatting, glob and list records don't move document positions
		return;
	}

	// the document has already been updated: shift remembered points
	// past inserted content and clamp points swallowed by a delete
	// onto the surviving edge.
	for(PT_DocPosition & e : m_vecEditPoints)
	{
		if(bInsert)
		{
			if(e > pos)
				e += iLen;
		}
		else if(e > pos)
		{
			e = (e >= pos + iLen) ? e - iLen : pos;
		}
	}
	m_vecEditPoints.erase(
		std::unique(m_vecEditPoints.begin(), m_vecEditPoints.end()),
		m_vecEditPoints.end());
	m_iGoBackIndex = -1;

	// continued typing at the burst edge moves the remembered point
	// instead of flooding the ring with one entry per character.
	if(!m_vecEditPoints.empty() && pos >= m_vecEditPoints.back()
	   && pos <= m_posEditBurstEnd)
	{
		m_vecEditPoints.back() = pos;
	}
	else if(m_vecEditPoints.empty() || pos != m_vecEditPoints.back())
	{
		m_vecEditPoints.push_back(pos);
		if(m_vecEditPoints.size() > FV_MAX_EDIT_POINTS)
			m_vecEditPoints.erase(m_vecEditPoints.begin());
	}
	m_posEditBurstEnd = bInsert ? pos + iLen : pos;
}

/*!
 * Word "Go Back" (Shift+F5): warp the caret to the most recent edit
 * point.  Repeated presses walk back through the remembered points
 * and finally return to where the cycle started.
 */
bool FV_View::cmdGoBack(void)
{
	if(m_vecEditPoints.empty())
	{
		return false;
	}
	const PT_DocPosition posCur = getPoint();
	if(m_iGoBackIndex < 0 || posCur != m_posGoBackLast)
	{
		// (re)start the cycle: the caret moved since the last jump
		// (or this is the first press) so this position becomes the
		// wrap-around entry.
		m_posGoBackAnchor = posCur;
		m_iGoBackIndex = 0;
	}
	const UT_uint32 n = static_cast<UT_uint32>(m_vecEditPoints.size());
	PT_DocPosition posTarget = (static_cast<UT_uint32>(m_iGoBackIndex) < n)
		? m_vecEditPoints[n - 1 - m_iGoBackIndex]
		: m_posGoBackAnchor;
	m_iGoBackIndex = (m_iGoBackIndex + 1) % static_cast<UT_sint32>(n + 1);

	// remembered points may be stale relative to the current story
	// bounds — clamp before the warp.
	const PT_DocPosition posBOD = _getDocPos(FV_DOCPOS_BOD);
	const PT_DocPosition posEOD = _getDocPos(FV_DOCPOS_EOD);
	if(posTarget < posBOD)
		posTarget = posBOD;
	else if(posTarget > posEOD)
		posTarget = posEOD;
	m_posGoBackLast = posTarget;

	if(!isSelectionEmpty())
	{
		_clearSelection();
	}
	_setPoint(posTarget);
	_fixInsertionPointCoords();
	_ensureInsertionPointOnScreen();
	notifyListeners(AV_CHG_MOTION);
	return true;
}

/*!
 * Select the column of the table  identified by the document position 
 * posOfColumn
 */
bool FV_View::cmdSelectColumn(PT_DocPosition posOfColumn)
{
	const pf_Frag_Strux* cellSDH, *tableSDH;
	PT_DocPosition posTable;
	UT_sint32 iLeft,iRight,iTop,iBot;
	UT_sint32 Left,Right,Top,Bot;
	bool bEOL = false; // added this stop compiler warning. Tomas
	if(!isInTable(posOfColumn))
	{
		return false;
	}
	if(!isSelectionEmpty())
	{
		_clearSelection();
		_resetSelection();
	}
	getCellParams(posOfColumn, &iLeft, &iRight,&iTop,&iBot);
	bool bRes = m_pDoc->getStruxOfTypeFromPosition(posOfColumn,PTX_SectionCell,&cellSDH);
	bRes = m_pDoc->getStruxOfTypeFromPosition(posOfColumn,PTX_SectionTable,&tableSDH);
	UT_return_val_if_fail(bRes, false);

	posTable = m_pDoc->getStruxPosition(tableSDH) + 1;

//
// Now find the number of rows and columns inthis table. 
//
	UT_sint32 numRows = 0;
	UT_sint32 numCols = 0;
	m_pDoc->getRowsColsFromTableStrux(tableSDH, isShowRevisions(), getRevisionLevel(), &numRows, &numCols);
//
// Ok set the selection type to that of a column
//
	m_Selection.setMode(FV_SelectionMode_TableColumn);

	fl_BlockLayout * pBlock = nullptr;
	fp_Run * pRun = nullptr;
	UT_sint32 xCaret, yCaret;
	UT_uint32 heightCaret;
	UT_sint32 xCaret2, yCaret2;
	bool bDirection;
	_findPositionCoords(posOfColumn, bEOL, xCaret, yCaret, xCaret2, yCaret2, heightCaret, bDirection, &pBlock, &pRun);
	UT_return_val_if_fail(pBlock,false);
	fl_ContainerLayout * pCL2 = pBlock->myContainingLayout();
	UT_return_val_if_fail(pCL2,false);
	pCL2 = pCL2->myContainingLayout();
	UT_return_val_if_fail(pCL2,false);
	UT_return_val_if_fail((pCL2->getContainerType() == FL_CONTAINER_TABLE),false);
	fl_TableLayout * pTL = static_cast<fl_TableLayout *>(pCL2);
	m_Selection.setTableLayout(pTL);
//
// Now loop through the column and collect all the cells.
//
	UT_sint32 j = 0;
	UT_sint32 jPrev = -1;
	for(j=0; j<numRows; j++)
	{
		PT_DocPosition posWork = findCellPosAt(posTable,j,iLeft) +1;
		getCellParams(posWork,&Left,&Right,&Top,&Bot);
		UT_DEBUGMSG(("Adding cell at left %d right %d top %d bot %d posWork %d \n",Left,Right,Top,Bot,posWork));
		if(Top == jPrev)
		{
			continue;
		}
		_findPositionCoords(posWork+1, bEOL, xCaret, yCaret, xCaret2, yCaret2, heightCaret, bDirection, &pBlock, &pRun);
		UT_return_val_if_fail(pBlock,false);
		UT_DEBUGMSG(("Block pos = %d \n",pBlock->getPosition(false)));
		fl_ContainerLayout * pCL = pBlock->myContainingLayout();
		UT_return_val_if_fail((pCL->getContainerType() == FL_CONTAINER_CELL),false);
		fl_CellLayout * pCell = static_cast<fl_CellLayout *>(pCL);
		m_Selection.addCellToSelection(pCell);
		jPrev = j;
	}
	PD_DocumentRange * pRange = getNthSelection(getNumSelections()-1);
	_setPoint(pRange->m_pos2);
	_drawSelection();
	notifyListeners(AV_CHG_MOTION);
	return true;
}

/*!
 * Convert a table to Text with each cell separated by commas, Tabs, 
 * or tabs and commas as follows:
 * iSepType == 0 Use Commas
 * iSepType == 1 Use Tabs
 * iSepType == 2 Use Tabs and Commas
 * We place a paragraph break at the end of of each row but otherwise we simply
 * extract just the text from each cell.
 */ 
bool FV_View::cmdTableToText(PT_DocPosition posSource,UT_sint32 iSepType)
{
	fl_TableLayout * pTL = getTableAtPos(posSource);
	UT_return_val_if_fail(pTL,false);
	if (!isSelectionEmpty())
	{
		_clearSelection();
	}

  	const pf_Frag_Strux* tableSDH;
	bool bRes = m_pDoc->getStruxOfTypeFromPosition(posSource,PTX_SectionTable,&tableSDH);
	UT_return_val_if_fail(bRes, false);
	PT_DocPosition posTable = m_pDoc->getStruxPosition(tableSDH) + 1;

//
// Now find the number of rows and columns inthis table. 
//
	UT_sint32 numRows = 0;
	UT_sint32 numCols = 0;
	m_pDoc->getRowsColsFromTableStrux(tableSDH, isShowRevisions(), getRevisionLevel(), &numRows, &numCols);
	PT_DocPosition posInsert = pTL->getPosition(true);

	// Signal PieceTable Changes
	_saveAndNotifyPieceTableChange();

	// Turn off list updates

	m_pDoc->disableListUpdates();
	m_pDoc->beginUserAtomicGlob();
	setPoint(posInsert);
	insertParagraphBreak();

	UT_sint32 i,j =0;
	fp_TableContainer * pTAB = static_cast<fp_TableContainer *>(pTL->getFirstContainer());
	fp_CellContainer * pCCell = nullptr;
	fl_CellLayout * pCellL = nullptr;
	UT_GrowBufElement iComma = static_cast<UT_GrowBufElement>(',');
	UT_GrowBufElement iTab = static_cast<UT_GrowBufElement>(UCS_TAB);
	for(i=0;i<numRows;i++)
	{
	  for(j=0; j< numCols;j++)
	  {
	    pCCell = pTAB->getCellAtRowColumn(i,j);
	    if(pCCell == nullptr)
	    {
	         continue;
	    }
	    pCellL = static_cast<fl_CellLayout *>(pCCell->getSectionLayout());
	    if(pCellL == nullptr)
	    {
	         continue;
	    }
	    UT_GrowBuf buf;
	    buf.truncate(0);
	    pCellL->appendTextToBuf(buf);
		if (j < numCols - 1)
		{
			switch (iSepType)
			{
			case 0:
				buf.append(&iComma,1);
				break;
			case 1:
				buf.append(&iTab,1);
				break;
			case 3:
				break; /* paragraph marks: handled below */
			default:
				buf.append(&iTab,1);
				buf.append(&iComma,1);
			}
		}
		if (buf.getPointer(0))
		{
			cmdCharInsert(reinterpret_cast<UT_UCS4Char *>(buf.getPointer(0)),buf.getLength());
		}
		if (iSepType == 3 && (i < numRows - 1 || j < numCols - 1))
		{
			insertParagraphBreak();
		}
	  }
	  if (iSepType != 3 && i < numRows - 1)
	  {
		  insertParagraphBreak();
	  }
	}
	posTable = pTL->getPosition(true) + 2;
	cmdDeleteTable(posTable, true);

	// Signal PieceTable Changes have finished
	_restorePieceTableState();
	_generalUpdate();
	m_pDoc->endUserAtomicGlob();


	// restore updates and clean up dirty lists
	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();
	_fixInsertionPointCoords();
	_ensureInsertionPointOnScreen();
	notifyListeners(AV_CHG_MOTION);
	return true;
}

/*!
 * Merge the cells located at posSource with posDestination by copying the data from 
 * source to destination. Then deleting source and expanding destination into it's location
 * in the table.
 */
bool FV_View::cmdMergeCells(PT_DocPosition posSource, PT_DocPosition posDestination)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	UT_sint32 sLeft,sRight,sTop,sBot;
	UT_sint32 dLeft,dRight,dTop,dBot;
	UT_sint32 Left,Right,Top,Bot; // need these for working variables.
	getCellParams(posSource,&sLeft,&sRight,&sTop,&sBot);
	getCellParams(posDestination,&dLeft,&dRight,&dTop,&dBot);

	PT_DocPosition posTable,posWork;
	const pf_Frag_Strux* tableSDH;
	bool bRes = m_pDoc->getStruxOfTypeFromPosition(posSource,PTX_SectionTable,&tableSDH);
	UT_return_val_if_fail(bRes, false);
	posTable = m_pDoc->getStruxPosition(tableSDH) + 1;

//
// Now find the number of rows and columns inthis table. 
//
	UT_sint32 numRows = 0;
	UT_sint32 numCols = 0;
	m_pDoc->getRowsColsFromTableStrux(tableSDH, isShowRevisions(), getRevisionLevel(), &numRows, &numCols);
	bool bChanged = false;

//
// Got all we need, now set things up to do the merge nicely
//
//
// OK that's done, now do the merge
//
// Have to worry about merging cell spanning multiple rows and columns. We do this
// by matching the  the widths and heights of the source and destination cells.	
//
	if((sLeft == dLeft) && (sTop == dTop))
	{
		UT_ASSERT(UT_SHOULD_NOT_HAPPEN);
		return false;
	}

	if(sLeft == dLeft)
	{
//
// Merge vertically
//
//  might have  d |  |  |  |
//                ----------
//             s  |        |
// To solve this merge all top cells horizontally then merge this combined set vertically
//
// First check that top row ends at bottom row boundary. We reject attempts to merge cells
// like this
//            d  |  |  |    |
//               ------------
//            s  |        |
		if(sRight >= dRight)
		{
			if(sRight < numCols -1)
			{
				posWork = findCellPosAt(posTable,dTop,sRight) +1;
				getCellParams(posWork,&Left,&Right,&Top,&Bot);
				if(Left != sRight)
				{
					// 
					// Right column of src cell doesn't match the row above it. Bail out.
					//
					// fixme: Put in a dialog to explain this to the user
					//
					return false;
				}
			}
			//
			// OK now merge all the cells in the destination cell together.
			//
			Left = dRight;
			while(Left < sRight)
			{
				posWork = findCellPosAt(posTable,dTop,Left) +1;
				getCellParams(posWork,&Left,&Right,&Top,&Bot);
//
// Do the merge without all the undo/update trimings
// append onto destination
				if(!bChanged)
				{
					bChanged = _changeCellParams(posTable, tableSDH);
				}
				_MergeCells(posDestination,posWork,false);
				Left = Right;
			}
//
// Now merge the merged destination into the source
//
			if(!bChanged)
			{
				bChanged = _changeCellParams(posTable, tableSDH);
			}
			posSource = findCellPosAt(posTable,sTop,sLeft) +1;
			posDestination = findCellPosAt(posTable,dTop,dLeft) +1;
			_MergeCells(posDestination,posSource,true);
		}
		else
		{
//
// Here we have this scenario:
//
//             d |          |
//               ------------
//            s  |  |  |    |
//
// ie destination is narrower than the source
//
//			check that the source column lines up with the destination column.
//
			if(dRight < numCols -1)
			{
				posWork = findCellPosAt(posTable,sTop,dRight) +1;
				getCellParams(posWork,&Left,&Right,&Top,&Bot);
				if(Left != dRight)
				{
					// 
					// Right column of src cell doesn't match the row above it. Bail out.
					// fixme: Put in a dialog to explain this to the user
					//
					return false;
				}
			}
			//
			// OK now merge all the cells in the src cell together.
			//
			Left = sRight;
			while(Left < dRight)
			{
				posWork = findCellPosAt(posTable,sTop,Left) +1;
				getCellParams(posWork,&Left,&Right,&Top,&Bot);
//
// Do the merge without all the undo/update trimings
//
				if(!bChanged)
				{
					bChanged = _changeCellParams(posTable, tableSDH);
				}
				_MergeCells(posSource,posWork,false);
				Left = Right;
			}
//
// Now merge the merged destination into the source
//
			if(!bChanged)
			{
				bChanged = _changeCellParams(posTable, tableSDH);
			}
			posSource = findCellPosAt(posTable,sTop,sLeft) +1;
			posDestination = findCellPosAt(posTable,dTop,dLeft) +1;
			_MergeCells(posDestination,posSource,true);
		}
	}
	else if(sTop == dTop)
	{
//
// Merge horizontally
//
//  might have  rows spanning several columns
//      d    s
//     ---------
//     |   |   |
//     |   -----
//     |   |   |
//     |   -----
//     |   |   |
//     ---------
// To solve this merge all cells vertically then merge this combined set horizontally
//
// First check that left column ends at right column boundary. 
// We reject attempts to merge cells that don't have this condition.
// ie this:
//      d    s
//     ---------
//     |   |   |
//     |   -----
//     |   |   |
//     |   -----
//     |   |   |
//     |   -----
//     |---|   |
//     |   -----
//
		if(dBot >= sBot)
		{
			if(dBot < numRows -1)
			{
				posWork = findCellPosAt(posTable,dBot,sLeft) +1;
				getCellParams(posWork,&Left,&Right,&Top,&Bot);
				if(Top != dBot)
				{
					// 
					// Bot col of src cell doesn't match the column before. Bail out.
					//
					// fixme: Put in a dialog to explain this to the user
					//
					return false;
				}
			}
			//
			// OK now merge all the cells right of the src cell together.
			//
			Bot	 = sBot;
			Top = sBot;
			while(Top < dBot)
			{
				posWork = findCellPosAt(posTable,Top,sLeft) +1;
				getCellParams(posWork,&Left,&Right,&Top,&Bot);
//
// Do the merge without all the undo/update trimings
//
				if(!bChanged)
				{
					bChanged = _changeCellParams(posTable, tableSDH);
				}
				_MergeCells(posSource,posWork,false);
				UT_ASSERT(Bot > Top);
				if(Bot <= Top)
				{
					break;
				}
				Top = Bot;
			}
//
// Now merge the merged destination into the source
//
			if(!bChanged)
			{
				bChanged = _changeCellParams(posTable, tableSDH);
			}
			posSource = findCellPosAt(posTable,sTop,sLeft) +1;
			posDestination = findCellPosAt(posTable,dTop,dLeft) +1;
			_MergeCells(posDestination,posSource,true);
		}
		else
		{
//
// Here we have this scenario:
//
//
//  might have  rows spanning several columns
//      d    s
//     ---------
//     |   |   |
//     -----   |
//     |   |   |
//     -----   |
//     |   |   |
//     ---------
// To solve this merge all cells vertically then merge this combined set horizontally
//
// First check that left column ends at right column boundary. 
// We reject attempts to merge cells that don't have this condition.
// ie this:
//      d    s
//     ---------
//     |   |   |
//     ----|   |
//     |   |   |
//     ----|   |
//     |   |   |
//     |   |   |
//     |---|   |
//     |   -----
//

			if(sBot < numRows -1)
			{
				posWork = findCellPosAt(posTable,sBot,dLeft) +1;
				getCellParams(posWork,&Left,&Right,&Top,&Bot);
				if(Top != sBot)
				{
					// 
					// Right column of src cell doesn't match the row above it. Bail out.
					//
					// fixme: Put in a dialog to explain this to the user
					//
					return false;
				}
			}
			//
			// OK now merge all the cells above the src cell together.
			//
			Top = dBot;
			while(Top < sBot)
			{
				posWork = findCellPosAt(posTable,Top,dLeft) + 1;
				getCellParams(posWork,&Left,&Right,&Top,&Bot);
//
// Do the merge without all the undo/update trimings
//
				if(!bChanged)
				{
					bChanged = _changeCellParams(posTable, tableSDH);
				}
				_MergeCells(posDestination,posWork,false);
				Top = Bot;
			}
//
// Now merge the source into the merged destination
//
			if(!bChanged)
			{
				bChanged = _changeCellParams(posTable, tableSDH);
			}
			posSource = findCellPosAt(posTable,sTop,sLeft) +1;
			posDestination = findCellPosAt(posTable,dTop,dLeft) +1;
			_MergeCells(posDestination,posSource,true);
		}
	}
	else
	{
//
// Neight left or top align of the cells to be merged.
// bali out

		return false;
	}
//
// Now check if we've merged a whole row of height 2 or a whole col of width two//
// Start with whole row.
//
	posDestination = findCellPosAt(posTable,dTop,dLeft) +2;
	getCellParams(posDestination,&dLeft,&dRight,&dTop,&dBot);
	UT_sint32 origTop = dTop;
	if((dLeft==0) && (dRight== numCols))
	{
//
// Yep one whole row merged.
//
// Look for the number of rows spanned now
//
		if(dBot > (dTop+1))
		{
//
// Yep we have problem, we'll fix it. Subtract this number from all the cells
// top and Bottom attach
//
			UT_sint32 diff = dBot - dTop -1;
			const pf_Frag_Strux* sdhCell = nullptr;
			const pf_Frag_Strux* sdhNextCell = nullptr;
			PT_DocPosition posEndTable = 0;
			PT_DocPosition posCell = 0;
			bRes = m_pDoc->getStruxOfTypeFromPosition(posDestination,PTX_SectionCell,&sdhCell);
			UT_return_val_if_fail(bRes,false);
			const pf_Frag_Strux* struxEndTable = m_pDoc->getEndTableStruxFromTableStrux(tableSDH);
			UT_return_val_if_fail(struxEndTable, false);
			posEndTable = m_pDoc->getStruxPosition(struxEndTable);
			bool bKeepGoing = true;
			while(bKeepGoing)
			{
				posCell = m_pDoc->getStruxPosition(sdhCell)+1;
				getCellParams(posCell,&dLeft,&dRight,&dTop,&dBot);
				dBot -= diff;
				UT_sint32 row = dTop;
				if(dTop != origTop)
				{
					dTop -= diff;
				}
				_changeCellTo(posTable,row,dLeft,dLeft,dRight,dTop,dBot); 

				bRes = m_pDoc->getNextStruxOfType(sdhCell,PTX_SectionCell,&sdhNextCell);
				PT_DocPosition posNextCell = 0;
				if(bRes)
				{
					posNextCell = m_pDoc->getStruxPosition(sdhNextCell);
					if(posNextCell > posEndTable)
					{
						posNextCell = 0;
						bKeepGoing = false;
						break;
					}
				}
				else
				{
					bKeepGoing = false;
					break;
				}
				sdhCell = sdhNextCell;
			}

		}
	}
//
// Look for a whole merged column
//
	if((dTop==0) && (dBot == numRows))
	{
//
// Yep one whole col merged.
//
// Look for the number of cols spanned now
//
		if(dRight > (dLeft+1))
		{
//
// Yep we have problem, we'll fix it. Subtract this number from all the cells
// Right attach from this cell and left and right for all cells to the right
// of it
// This is a bit tricky
// because we don't want to subtract the difference twice so we'll make a 
// vector of unique cell sdh's and only do our thing one those that aren't in 
// it
//
			UT_sint32 diff = dRight - dLeft -1;
			UT_sint32 origLeft = dLeft;
			UT_sint32 origRight = dRight;
			const pf_Frag_Strux* sdhCell = nullptr;
			PT_DocPosition posCell = 0;
			std::vector<const pf_Frag_Strux*> vecCells;
			posCell = findCellPosAt(posTable, dTop, dLeft)+1;
			m_pDoc->getStruxOfTypeFromPosition(posCell,PTX_SectionCell,&sdhCell);
			vecCells.push_back(sdhCell);
			getCellParams(posCell,&dLeft,&dRight,&dTop,&dBot);
			dRight -= diff;
			_changeCellTo(posTable,dTop,dLeft,dLeft,dRight,dTop,dBot); 
			UT_sint32 row,col=0;
			for (col = 0; col < numCols; col++)
			{
				for(row =0; row < numRows;row++)
				{
					posCell = findCellPosAt(posTable, row, col)+1;
					m_pDoc->getStruxOfTypeFromPosition(posCell,PTX_SectionCell,&sdhCell);
					if((sdhCell==nullptr) || (std::find(vecCells.begin(), vecCells.end(), sdhCell) != vecCells.end()))
					{
						continue;
					}
					getCellParams(posCell,&dLeft,&dRight,&dTop,&dBot);
					bool bDoIt = false;
					if(dLeft > origLeft)
					{
						dLeft -= diff;
						bDoIt = true;
					}
					if(dRight >= origRight)
					{
						dRight -= diff;
						bDoIt = true;
					}
					if(bDoIt)
					{
						vecCells.push_back(sdhCell);
						_changeCellTo(posTable,row,col,dLeft,dRight,dTop,dBot); 
					}
				}
			}
		}
	}
//
// Now trigger a rebuild of the whole table by sending a changeStrux to the table strux
//
	if (bChanged)
	{
		_restoreCellParams(posTable, tableSDH);
	}
	setPoint(posDestination);
	_fixInsertionPointCoords();
	_ensureInsertionPointOnScreen();
	notifyListeners(AV_CHG_MOTION);
	return true;
}

/*!
 * Merge the cell at the insertion point with the neighbour in the given
 * direction (0 = left, 1 = right, 2 = above, 3 = below). This is the
 * directional merge the Merge Cells dialog performs, packaged for the
 * ribbon popover so it can run anchored under the button.
 */
bool FV_View::cmdMergeCellsDir(UT_sint32 iDir)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	if (!isInTable())
	{
		return false;
	}
	PT_DocPosition posSrc = getPoint();
	UT_sint32 iLeft = 0, iRight = 0, iTop = 0, iBot = 0;
	getCellParams(posSrc, &iLeft, &iRight, &iTop, &iBot);

	const pf_Frag_Strux* tableSDH = nullptr;
	if (!m_pDoc->getStruxOfTypeFromPosition(posSrc, PTX_SectionTable, &tableSDH) ||
		!tableSDH)
	{
		return false;
	}
	UT_sint32 iNumRows = 0, iNumCols = 0;
	m_pDoc->getRowsColsFromTableStrux(tableSDH, isShowRevisions(),
									getRevisionLevel(), &iNumRows, &iNumCols);

	PT_DocPosition posDest = 0;
	switch (iDir)
	{
	case 0: // left
		if (iLeft <= 0) return false;
		posDest = findCellPosAt(posSrc, iTop, iLeft - 1) + 1;
		break;
	case 1: // right
		if (iRight >= iNumCols) return false;
		posDest = findCellPosAt(posSrc, iTop, iRight) + 1;
		break;
	case 2: // above
		if (iTop <= 0) return false;
		posDest = findCellPosAt(posSrc, iTop - 1, iLeft) + 1;
		break;
	case 3: // below
		if (iBot >= iNumRows) return false;
		posDest = findCellPosAt(posSrc, iBot, iLeft) + 1;
		break;
	default:
		return false;
	}
	if (!posDest)
	{
		return false;
	}
	PT_DocPosition posSource = posSrc;
	if (posDest > posSource)
	{
		PT_DocPosition swap = posSource;
		posSource = posDest;
		posDest = swap;
	}
	return cmdMergeCells(posSource, posDest);
}


/*!
 * Move the caret to the next or previous cell in a table. If at either end
 * insert a new row.
 */
bool FV_View::cmdAdvanceNextPrevCell(bool bGoNext)
{
	if(!isInTable())
	{
		return false;
	}

	const pf_Frag_Strux* sdhCell = nullptr;
	const pf_Frag_Strux* sdhNextPrevCell = nullptr;
	bool bRes = m_pDoc->getStruxOfTypeFromPosition(getPoint(),PTX_SectionCell,&sdhCell);
	UT_return_val_if_fail(bRes,false);
	fl_CellLayout * pCL = static_cast<fl_CellLayout *>(m_pDoc->getNthFmtHandle(sdhCell,m_pLayout->getLID()));
	UT_return_val_if_fail(pCL,false);
	if (bGoNext && pCL->getNext())
	{
		sdhNextPrevCell = pCL->getNext()->getStruxDocHandle();
		UT_return_val_if_fail(sdhNextPrevCell && (sdhNextPrevCell->getPos() > sdhCell->getPos()),false);
	}
	else if (!bGoNext && pCL->getPrev())
	{
		sdhNextPrevCell = pCL->getPrev()->getStruxDocHandle();
		UT_return_val_if_fail(sdhNextPrevCell && (sdhNextPrevCell->getPos() < sdhCell->getPos()),false);
	}
	else
	{
		return cmdInsertRow(getPoint(),!bGoNext);
	}

	setPoint(sdhNextPrevCell->getPos()+2);
	_fixInsertionPointCoords();
	_ensureInsertionPointOnScreen();
	notifyListeners(AV_CHG_MOTION);
	return true;
}

/*!
 * Convert a text fragment to a table to Text.
 * The column delimiters are tabs, commas and spaces as follows:
 * iDelim == 0 Use tabs
 * iDelim == 1 Use commas
 * iDelim == 2 Use spaces
 * iDelim == 3 Use tabs, commas and spaces as delemiters
 * Paragraph breaks are the row delimiters.
 */
/*!
 * Make a table columns autosizing by removing all the column properties.
 */
bool FV_View::cmdAutoSizeCols(void)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

//
// Got all we need, now set things up to do the delete nicely
//
	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();

	// Turn off list updates

	m_pDoc->disableListUpdates();
	m_pDoc->beginUserAtomicGlob();
	PP_PropertyVector tableProps = {
		"table-column-props", "1"
	};
	m_pDoc->changeStruxFmt(PTC_RemoveFmt, getPoint(), getPoint(), PP_NOPROPS, tableProps, PTX_SectionTable);
	tableProps[0] = "table-column-leftpos";
	m_pDoc->changeStruxFmt(PTC_RemoveFmt, getPoint(), getPoint(), PP_NOPROPS, tableProps, PTX_SectionTable);
	m_pDoc->setDontImmediatelyLayout(false);

	// Signal PieceTable Changes have finished
	_restorePieceTableState();
	_generalUpdate();
	m_pDoc->endUserAtomicGlob();


	// restore updates and clean up dirty lists
	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();
	_fixInsertionPointCoords();
	_ensureInsertionPointOnScreen();
	notifyListeners(AV_CHG_MOTION);
	return true;
}


/*!
 * Make a table Rows autosizing by removing all the row properties.
 */
bool FV_View::cmdAutoSizeRows(void)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

//
// Got all we need, now set things up to do the delete nicely
//
	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();

	// Turn off list updates

	m_pDoc->disableListUpdates();
	m_pDoc->beginUserAtomicGlob();
	PP_PropertyVector tableProps = {
		"table-row-heights", "1"
	};
	m_pDoc->changeStruxFmt(PTC_RemoveFmt, getPoint(), getPoint(), PP_NOPROPS, tableProps, PTX_SectionTable);
	tableProps[0] = "table-column-leftpos";
	m_pDoc->changeStruxFmt(PTC_RemoveFmt, getPoint(), getPoint(), PP_NOPROPS, tableProps, PTX_SectionTable);
	m_pDoc->setDontImmediatelyLayout(false);

	// Signal PieceTable Changes have finished
	_restorePieceTableState();
	_generalUpdate();
	m_pDoc->endUserAtomicGlob();


	// restore updates and clean up dirty lists
	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();
	_fixInsertionPointCoords();
	_ensureInsertionPointOnScreen();
	notifyListeners(AV_CHG_MOTION);
	return true;
}


/*!
 * Make a table Rows autosizing by removing all the row and col properties.
 */
bool FV_View::cmdAutoFitTable(void)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

//
// Got all we need, now set things up to do the delete nicely
//
	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();

	// Turn off list updates

	m_pDoc->disableListUpdates();
	m_pDoc->beginUserAtomicGlob();
	PP_PropertyVector tableProps = {
		"table-row-heights", "1",
		"table-column-leftpos", "1",
		"table-column-props", "1"
	};

	m_pDoc->changeStruxFmt(PTC_RemoveFmt, getPoint(), getPoint(), PP_NOPROPS, tableProps, PTX_SectionTable);

	tableProps.resize(2);
	tableProps[0] = "homogeneous";
	tableProps[1] = "1";

	m_pDoc->changeStruxFmt(PTC_AddFmt, getPoint(), getPoint(), PP_NOPROPS, tableProps, PTX_SectionTable);
	m_pDoc->setDontImmediatelyLayout(false);

	// Signal PieceTable Changes have finished
	_restorePieceTableState();
	_generalUpdate();
	m_pDoc->endUserAtomicGlob();


	// restore updates and clean up dirty lists
	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();
	_fixInsertionPointCoords();
	_ensureInsertionPointOnScreen();
	notifyListeners(AV_CHG_MOTION);
	return true;
}


/*!
 * Grow or shrink the width of the column containing the insertion
 * point by 0.1 inch. Provides a keyboard-driven equivalent to
 * dragging a table border with the mouse.
 */
bool FV_View::cmdTableColResize(bool bWider)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	PT_DocPosition posCol = getPoint();
	if(!isInTable(posCol))
	{
		return false;
	}

	const pf_Frag_Strux* tableSDH;
	bool bRes = m_pDoc->getStruxOfTypeFromPosition(posCol,PTX_SectionTable,&tableSDH);
	UT_return_val_if_fail(bRes, false);
	PT_DocPosition posTable = m_pDoc->getStruxPosition(tableSDH) + 1;

	UT_sint32 iLeft,iRight,iTop,iBot;
	getCellParams(posCol, &iLeft, &iRight,&iTop,&iBot);

	fl_TableLayout * pTL = static_cast<fl_TableLayout*>(m_pDoc->getNthFmtHandle(tableSDH,m_pLayout->getLID()));
	UT_return_val_if_fail(pTL,false);
	fp_TableContainer * pTab = static_cast<fp_TableContainer*>(pTL->getFirstContainer());
	UT_return_val_if_fail(pTab,false);
	UT_sint32 iNumCols = pTab->getNumCols();
	UT_return_val_if_fail(iNumCols > 0 && iLeft >= 0 && iLeft < iNumCols, false);

	UT_sint32 iDelta = UT_convertToLogicalUnits("0.1in");
	if(!bWider)
	{
		iDelta = -iDelta;
	}
	UT_sint32 iMinWidth = UT_convertToLogicalUnits("0.05in");

	// the column that absorbs the change so the overall table width stays
	// constant: the column immediately right of the cell, or the column to
	// its left if the cell ends at the table edge
	UT_sint32 iSlack = iRight;
	if(iSlack >= iNumCols || (iSlack >= iLeft && iSlack < iRight))
	{
		iSlack = iLeft - 1;
	}

	std::string sColWidth;
	for(UT_sint32 i = 0; i < iNumCols; i++)
	{
		fp_TableRowColumn * pCol = pTab->getNthCol(i);
		UT_sint32 iWidth = pCol ? pCol->allocation : 0;
		if(iWidth <= 0)
		{
			iWidth = UT_convertToLogicalUnits("1.0in");
		}
		if(i >= iLeft && i < iRight)
		{
			iWidth += iDelta;
		}
		else if(i == iSlack)
		{
			iWidth -= iDelta;
		}
		if(iWidth < iMinWidth)
		{
			iWidth = iMinWidth;
		}
		sColWidth += UT_formatDimensionString(DIM_IN,static_cast<double>(iWidth)/UT_LAYOUT_RESOLUTION,nullptr);
		sColWidth += "/";
	}

	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();

	m_pDoc->disableListUpdates();
	m_pDoc->beginUserAtomicGlob();
	if (!isSelectionEmpty())
	{
		_clearSelection();
	}
	m_pDoc->setDontImmediatelyLayout(true);
	PP_PropertyVector tableProps = {
		"table-column-props", sColWidth.c_str()
	};
	m_pDoc->changeStruxFmt(PTC_AddFmt, posTable, posTable, PP_NOPROPS, tableProps, PTX_SectionTable);
	m_pDoc->setDontImmediatelyLayout(false);

	// Signal PieceTable Changes have finished
	_restorePieceTableState();
	_generalUpdate();
	m_pDoc->endUserAtomicGlob();

	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();
	_fixInsertionPointCoords();
	_ensureInsertionPointOnScreen();
	notifyListeners(AV_CHG_MOTION);
	return true;
}


/*!
 * Grow or shrink the height of the row containing the insertion
 * point by 0.1 inch.
 */
bool FV_View::cmdTableRowResize(bool bTaller)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	PT_DocPosition posCol = getPoint();
	if(!isInTable(posCol))
	{
		return false;
	}

	const pf_Frag_Strux* tableSDH;
	bool bRes = m_pDoc->getStruxOfTypeFromPosition(posCol,PTX_SectionTable,&tableSDH);
	UT_return_val_if_fail(bRes, false);
	PT_DocPosition posTable = m_pDoc->getStruxPosition(tableSDH) + 1;

	UT_sint32 iLeft,iRight,iTop,iBot;
	getCellParams(posCol, &iLeft, &iRight,&iTop,&iBot);

	fl_TableLayout * pTL = static_cast<fl_TableLayout*>(m_pDoc->getNthFmtHandle(tableSDH,m_pLayout->getLID()));
	UT_return_val_if_fail(pTL,false);
	fp_TableContainer * pTab = static_cast<fp_TableContainer*>(pTL->getFirstContainer());
	UT_return_val_if_fail(pTab,false);
	UT_sint32 iNumRows = pTab->getNumRows();
	UT_return_val_if_fail(iNumRows > 0 && iTop >= 0 && iTop < iNumRows, false);

	UT_sint32 iDelta = UT_convertToLogicalUnits("0.1in");
	if(!bTaller)
	{
		iDelta = -iDelta;
	}
	UT_sint32 iMinHeight = UT_convertToLogicalUnits("0.1in");

	std::string sRowHeight;
	for(UT_sint32 i = 0; i < iNumRows; i++)
	{
		fp_TableRowColumn * pRow = pTab->getNthRow(i);
		UT_sint32 iHeight = pRow ? pRow->allocation : 0;
		if(iHeight <= 0)
		{
			iHeight = UT_convertToLogicalUnits("0.25in");
		}
		if(i >= iTop && i < iBot)
		{
			iHeight += iDelta;
		}
		if(iHeight < iMinHeight)
		{
			iHeight = iMinHeight;
		}
		sRowHeight += UT_formatDimensionString(DIM_IN,static_cast<double>(iHeight)/UT_LAYOUT_RESOLUTION,nullptr);
		sRowHeight += "/";
	}

	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();

	m_pDoc->disableListUpdates();
	m_pDoc->beginUserAtomicGlob();
	if (!isSelectionEmpty())
	{
		_clearSelection();
	}
	m_pDoc->setDontImmediatelyLayout(true);
	PP_PropertyVector tableProps = {
		"table-row-heights", sRowHeight.c_str()
	};
	m_pDoc->changeStruxFmt(PTC_AddFmt, posTable, posTable, PP_NOPROPS, tableProps, PTX_SectionTable);
	m_pDoc->setDontImmediatelyLayout(false);

	// Signal PieceTable Changes have finished
	_restorePieceTableState();
	_generalUpdate();
	m_pDoc->endUserAtomicGlob();

	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();
	_fixInsertionPointCoords();
	_ensureInsertionPointOnScreen();
	notifyListeners(AV_CHG_MOTION);
	return true;
}


/*!
 * Split the table containing the insertion point into two tables at the
 * row containing the point.  All rows from that row down form the second
 * table, which keeps the original table's properties; an empty paragraph
 * is left between the two halves.  Splitting at the first row instead
 * pushes the whole table down by one empty paragraph.
 */
bool FV_View::cmdSplitTable(void)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	if (!isInTable())
	{
		return false;
	}

	const pf_Frag_Strux* tableSDH;
	bool bRes = m_pDoc->getStruxOfTypeFromPosition(getPoint(), PTX_SectionTable, &tableSDH);
	UT_return_val_if_fail(bRes, false);
	PT_DocPosition posTableStrux = m_pDoc->getStruxPosition(tableSDH);
	PT_DocPosition posTable = posTableStrux + 1;

	UT_sint32 numRows = 0;
	UT_sint32 numCols = 0;
	bRes = m_pDoc->getRowsColsFromTableStrux(tableSDH, isShowRevisions(), getRevisionLevel(),
										   &numRows, &numCols);
	UT_return_val_if_fail(bRes && numRows > 1, false);

	UT_sint32 iLeft, iRight, iTop, iBot;
	getCellParams(getPoint(), &iLeft, &iRight, &iTop, &iBot);
	if (iTop < 0 || iTop >= numRows)
	{
		return false;
	}

	_saveAndNotifyPieceTableChange();
	m_pDoc->disableListUpdates();
	m_pDoc->beginUserAtomicGlob();
	if (!isSelectionEmpty())
	{
		_clearSelection();
	}

	if (iTop == 0)
	{
		// first row: leave an empty paragraph above the table
		m_pDoc->insertStrux(posTableStrux, PTX_Block);
		_restorePieceTableState();
		_generalUpdate();
		m_pDoc->endUserAtomicGlob();
		m_pDoc->enableListUpdates();
		m_pDoc->updateDirtyLists();
		_fixInsertionPointCoords();
		_ensureInsertionPointOnScreen();
		notifyListeners(AV_CHG_MOTION);
		return true;
	}

	/* The table layout only picks up fl_CellLayouts for cell struxes
	 * that arrive through insert change-records, so a cell cannot be
	 * renumbered into a brand-new table strux: the new table would end
	 * up with an empty layout.  Instead, snapshot the lower rows,
	 * delete them (proper delete CRs tear down the layouts) and build
	 * a fresh second table from the snapshot. */

	struct SavedBlock
	{
		PP_PropertyVector atts;
		PP_PropertyVector props;
		UT_UCS4String    text;
	};
	struct SavedCell
	{
		PP_PropertyVector props;
		std::vector<SavedBlock> blocks;
	};

	std::vector<SavedCell> saved;
	std::vector<const pf_Frag_Strux*> seen;
	std::vector<const pf_Frag_Strux*> spanners;
	for (UT_sint32 r = iTop; r < numRows; ++r)
	{
		for (UT_sint32 c = 0; c < numCols; ++c)
		{
			const pf_Frag_Strux* cell = m_pDoc->getCellStruxFromRowCol(
				tableSDH, isShowRevisions(), getRevisionLevel(), r, c);
			if (!cell || cell->getStruxType() != PTX_SectionCell ||
				std::find(seen.begin(), seen.end(), cell) != seen.end())
			{
				continue;
			}
			seen.push_back(cell);

			// a cell spanning the split boundary stays in the first
			// table; its bottom edge is clamped to the split row later
			UT_sint32 cL, cR, cT, cB;
			getCellParams(m_pDoc->getStruxPosition(cell) + 1,
						  &cL, &cR, &cT, &cB);
			if (cT < iTop)
			{
				spanners.push_back(cell);
				continue;
			}

			SavedCell sc;
			const PP_AttrProp * pAP = nullptr;
			if (m_pDoc->getAttrProp(cell->getIndexAP(), &pAP) && pAP)
			{
				sc.props = pAP->getProperties();
			}
			// renumber the row attaches into the new table's 0-based space
			for (size_t k = 0; k + 1 < sc.props.size(); k += 2)
			{
				if (sc.props[k] == "top-attach" || sc.props[k] == "bot-attach")
				{
					sc.props[k + 1] =
						UT_std_string_sprintf("%d", atoi(sc.props[k + 1].c_str()) - iTop);
				}
			}

			// every block inside the cell keeps its own format + text
			const pf_Frag_Strux* endCell =
				m_pDoc->getEndCellStruxFromCellStrux(cell);
			for (pf_Frag* pf = cell->getNext();
				 pf && pf != endCell; pf = pf->getNext())
			{
				if (pf->getType() != pf_Frag::PFT_Strux ||
					static_cast<pf_Frag_Strux*>(pf)->getStruxType() != PTX_Block)
				{
					continue;
				}
				pf_Frag_Strux* blk = static_cast<pf_Frag_Strux*>(pf);
				SavedBlock sb;
				const PP_AttrProp * pBAP = nullptr;
				if (m_pDoc->getAttrProp(blk->getIndexAP(), &pBAP) && pBAP)
				{
					sb.atts  = pBAP->getAttributes();
					sb.props = pBAP->getProperties();
				}
				PT_DocPosition posB = m_pDoc->getStruxPosition(blk) + 1;
				// the block's text runs up to the next strux frag
				pf_Frag* pNext = pf->getNext();
				while (pNext && pNext->getType() != pf_Frag::PFT_Strux)
				{
					pNext = pNext->getNext();
				}
				if (pNext)
				{
					UT_UCS4Char * pText = getTextBetweenPos(posB, pNext->getPos());
					if (pText)
					{
						sb.text = pText;
						delete [] pText;
					}
				}
				sc.blocks.push_back(sb);
			}
			saved.push_back(sc);
		}
	}

	// copy the table's own attr/prop so the second half keeps borders etc.
	const PP_AttrProp * pTableAP = nullptr;
	PP_PropertyVector tableAtts;
	PP_PropertyVector tableProps;
	if (m_pDoc->getAttrProp(tableSDH->getIndexAP(), &pTableAP) && pTableAP)
	{
		tableAtts = pTableAP->getAttributes();
		tableProps = pTableAP->getProperties();
	}
	for (int i = static_cast<int>(tableProps.size()) - 2; i >= 0; i -= 2)
	{
		if (tableProps[i] == "table-row-heights" ||
			tableProps[i] == "table-column-props" ||
			tableProps[i] == "table-wait-index")
		{
			tableProps.erase(tableProps.begin() + i, tableProps.begin() + i + 2);
		}
	}

	// clamp the bottom edge of cells spanning the split so they stay
	// entirely inside the first table
	m_pDoc->setDontImmediatelyLayout(true);
	const bool bBumped = !spanners.empty();
	if (bBumped)
	{
		_changeCellParams(posTable, tableSDH);
		const PP_PropertyVector clampProps = {
			"bot-attach", UT_std_string_sprintf("%d", iTop)
		};
		for (UT_sint32 k = 0; k < static_cast<UT_sint32>(spanners.size()); ++k)
		{
			PT_DocPosition posCell =
				m_pDoc->getStruxPosition(spanners[k]) + 1;
			m_pDoc->changeStruxFmt(PTC_AddFmt, posCell, posCell,
								   PP_NOPROPS, clampProps, PTX_SectionCell);
		}
	}

	// delete the lower rows from the first table; clamped spanners
	// are skipped via the top-attach check
	for (UT_sint32 r = numRows - 1; r >= iTop; --r)
	{
		for (UT_sint32 c = 0; c < numCols; ++c)
		{
			const pf_Frag_Strux* cell = m_pDoc->getCellStruxFromRowCol(
				tableSDH, isShowRevisions(), getRevisionLevel(), r, c);
			if (!cell)
			{
				continue;
			}
			UT_sint32 cL, cR, cT, cB;
			getCellParams(m_pDoc->getStruxPosition(cell) + 1,
						  &cL, &cR, &cT, &cB);
			if (cT < iTop)
			{
				continue;
			}
			_deleteCellAt(posTable, r, c);
		}
	}
	m_pDoc->setDontImmediatelyLayout(false);

	// insert the gap paragraph + the new table right after it.  Every
	// insert is anchored on the position of the strux just created --
	// struxes occupy one document position each -- so the sequence is
	// independent of where the view's insertion point happens to be.
	const pf_Frag_Strux* endTable =
		m_pDoc->getEndTableStruxFromTableStrux(tableSDH);
	PT_DocPosition posAfter = endTable
		? m_pDoc->getStruxPosition(endTable) + 1
		: posTable + 1;

	pf_Frag_Strux * pfsNew = nullptr;
	m_pDoc->insertStrux(posAfter, PTX_Block, PP_NOPROPS, PP_NOPROPS, &pfsNew);
	PT_DocPosition pos = pfsNew
		? m_pDoc->getStruxPosition(pfsNew) + 1 : posAfter + 1;
	UT_return_val_if_fail(pfsNew, false);

	m_pDoc->insertStrux(pos, PTX_SectionTable, tableAtts, tableProps, &pfsNew);
	UT_return_val_if_fail(pfsNew, false);
	pos = m_pDoc->getStruxPosition(pfsNew) + 1;
	for (const SavedCell & sc : saved)
	{
		m_pDoc->insertStrux(pos, PTX_SectionCell, PP_NOPROPS, sc.props,
							&pfsNew);
		UT_return_val_if_fail(pfsNew, false);
		pos = m_pDoc->getStruxPosition(pfsNew) + 1;
		if (sc.blocks.empty())
		{
			const PP_PropertyVector atts = { "style", "Normal" };
			m_pDoc->insertStrux(pos, PTX_Block, atts, PP_NOPROPS, &pfsNew);
			UT_return_val_if_fail(pfsNew, false);
			pos = m_pDoc->getStruxPosition(pfsNew) + 1;
		}
		else
		{
			for (const SavedBlock & sb : sc.blocks)
			{
				m_pDoc->insertStrux(pos, PTX_Block, sb.atts, sb.props,
									&pfsNew);
				UT_return_val_if_fail(pfsNew, false);
				pos = m_pDoc->getStruxPosition(pfsNew) + 1;
				if (sb.text.length() > 0)
				{
					m_pDoc->insertSpan(pos, sb.text.ucs4_str(),
									   static_cast<UT_uint32>(sb.text.length()));
					pos += sb.text.length();
				}
			}
		}
		m_pDoc->insertStrux(pos, PTX_EndCell, PP_NOPROPS, PP_NOPROPS,
							&pfsNew);
		UT_return_val_if_fail(pfsNew, false);
		pos = m_pDoc->getStruxPosition(pfsNew) + 1;
	}
	m_pDoc->insertStrux(pos, PTX_EndTable, PP_NOPROPS, PP_NOPROPS, &pfsNew);
	UT_return_val_if_fail(pfsNew, false);

	/* balance the spanner-clamp bump and rebuild; _restoreCellParams
	 * performs the whole tail (glob end, general update, dirty lists) */
	if (bBumped)
	{
		_restoreCellParams(posTable, tableSDH);
	}
	else
	{
		_restorePieceTableState();
		_generalUpdate();
		m_pDoc->endUserAtomicGlob();
		m_pDoc->enableListUpdates();
		m_pDoc->updateDirtyLists();
	}

	// caret goes into the gap paragraph between the tables
	setPoint(m_pDoc->getStruxPosition(endTable) + 2);
	_fixInsertionPointCoords();
	_ensureInsertionPointOnScreen();
	notifyListeners(AV_CHG_MOTION);
	return true;
}

/*!
 * Ctrl+Enter page break (Word parity): a plain caret gets a UCS_FF break
 * char.  Inside a table the table is split at the caret row and the
 * break lands in the empty paragraph cmdSplitTable leaves between the
 * halves, so the lower half starts on a fresh page; splitting at the
 * top row -- or a single-row table that cannot split -- only leaves an
 * empty paragraph above the table, which takes the break instead.  The
 * whole operation is one atomic glob so a single undo restores it.
 */
bool FV_View::cmdInsertPageBreak(void)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	if (!isInTable())
	{
		UT_UCS4Char c = UCS_FF;
		cmdCharInsert(&c, 1);
		return true;
	}

	m_pDoc->beginUserAtomicGlob();
	if (cmdSplitTable())
	{
		if (isInTable())
		{
			/* top-row split leaves the caret inside the first cell;
			 * the empty paragraph just created above the table takes
			 * the break -- its caret position coincides with the
			 * table strux position */
			const pf_Frag_Strux * tableSDH = nullptr;
			if (m_pDoc->getStruxOfTypeFromPosition(getPoint(),
												   PTX_SectionTable,
												   &tableSDH) && tableSDH)
			{
				setPoint(m_pDoc->getStruxPosition(tableSDH));
			}
		}
		/* a raw span, not cmdCharInsert: that one appends a paragraph
		 * break after UCS_FF, which would leave a stray empty
		 * paragraph between the halves — Word keeps just the single
		 * break paragraph */
		PT_DocPosition posIns = getPoint();
		_saveAndNotifyPieceTableChange();
		UT_UCS4Char c = UCS_FF;
		m_pDoc->insertSpan(posIns, &c, 1);
		_restorePieceTableState();
		_generalUpdate();
		m_pDoc->endUserAtomicGlob();
		m_pDoc->updateDirtyLists();
		// caret follows the break char, at the paragraph end before the
		// next table half
		setPoint(posIns + 1);
		_fixInsertionPointCoords();
		_ensureInsertionPointOnScreen();
		notifyListeners(AV_CHG_MOTION);
		return true;
	}

	/* single-row table: split is impossible -- leave an empty
	 * paragraph holding the break above the table */
	const pf_Frag_Strux * tableSDH = nullptr;
	if (!m_pDoc->getStruxOfTypeFromPosition(getPoint(), PTX_SectionTable,
										  &tableSDH) || !tableSDH)
	{
		m_pDoc->endUserAtomicGlob();
		return false;
	}
	PT_DocPosition posPoint = getPoint();
	PT_DocPosition posTable = m_pDoc->getStruxPosition(tableSDH);

	_saveAndNotifyPieceTableChange();
	pf_Frag_Strux * pfsNew = nullptr;
	m_pDoc->insertStrux(posTable, PTX_Block, PP_NOPROPS, PP_NOPROPS,
						&pfsNew);
	UT_UCS4Char c = UCS_FF;
	m_pDoc->insertSpan(posTable + 1, &c, 1);
	_restorePieceTableState();
	_generalUpdate();
	m_pDoc->endUserAtomicGlob();
	m_pDoc->updateDirtyLists();
	// the two inserts pushed the caret's content right by two positions
	setPoint(posPoint + 2);
	_fixInsertionPointCoords();
	_ensureInsertionPointOnScreen();
	notifyListeners(AV_CHG_MOTION);
	return true;
}

/*!
 * Apply cell alignment to the cell(s) under the selection (or the current
 * cell): iVert is the cell "vert-align" percentage (0 top, 50 middle,
 * 100 bottom) and szAlign is the paragraph "text-align" value applied to
 * every block inside the affected cells.
 */
bool FV_View::cmdTableCellAlign(UT_sint32 iVert, const char * szAlign)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	if (!isInTable())
	{
		return false;
	}
	if (iVert != 0 && iVert != 50 && iVert != 100)
	{
		return false;
	}

	// collect the unique cells covered by the selection (or the caret cell)
	std::vector<const pf_Frag_Strux*> vCells;
	PT_DocPosition posStart = getPoint();
	PT_DocPosition posEnd = posStart;
	if (!isSelectionEmpty())
	{
		PT_DocPosition posAnchor = m_Selection.getSelectionAnchor();
		if (posAnchor < posStart)
		{
			posStart = posAnchor;
		}
		else
		{
			posEnd = posAnchor;
		}
	}
	if (posStart == posEnd)
	{
		const pf_Frag_Strux* cellSDH = nullptr;
		if (m_pDoc->getStruxOfTypeFromPosition(posStart, PTX_SectionCell, &cellSDH) && cellSDH)
		{
			vCells.push_back(cellSDH);
		}
	}
	else
	{
		std::vector<fl_BlockLayout*> vBlock;
		getBlocksInSelection(&vBlock);
		for (UT_sint32 i = 0; i < static_cast<UT_sint32>(vBlock.size()); ++i)
		{
			const pf_Frag_Strux* cellSDH = nullptr;
			PT_DocPosition pos = vBlock[i]->getPosition(true);
			if (m_pDoc->getStruxOfTypeFromPosition(pos, PTX_SectionCell, &cellSDH) &&
				cellSDH && std::find(vCells.begin(), vCells.end(), cellSDH) == vCells.end())
			{
				vCells.push_back(cellSDH);
			}
		}
	}
	UT_return_val_if_fail(!vCells.empty(), false);

	/* vertical alignment goes through the proven Format-Table path:
	 * it bumps the table's change index so the cached row/column
	 * geometry is rebuilt before the cell strux changes — a bare
	 * changeStruxFmt on the cell crashes the subsequent relayout */
	const PP_PropertyVector cellProps = {
		"vert-align", UT_std_string_sprintf("%d", iVert)
	};
	setCellFormat(cellProps, FORMAT_TABLE_SELECTION, nullptr, "");

	_saveAndNotifyPieceTableChange();
	m_pDoc->disableListUpdates();
	m_pDoc->beginUserAtomicGlob();
	m_pDoc->setDontImmediatelyLayout(true);

	const PP_PropertyVector blockProps = {
		"text-align", szAlign
	};

	for (UT_sint32 i = 0; i < static_cast<UT_sint32>(vCells.size()); ++i)
	{
		const pf_Frag_Strux* cellSDH = vCells[i];

		// every block inside the cell gets the horizontal alignment
		const pf_Frag_Strux* endSDH = m_pDoc->getEndCellStruxFromCellStrux(cellSDH);
		for (pf_Frag* pf = cellSDH->getNext();
			 pf && pf != endSDH; pf = pf->getNext())
		{
			if (pf->getType() == pf_Frag::PFT_Strux &&
				static_cast<pf_Frag_Strux*>(pf)->getStruxType() == PTX_Block)
			{
				PT_DocPosition posB = m_pDoc->getStruxPosition(
					static_cast<pf_Frag_Strux*>(pf)) + fl_BLOCK_STRUX_OFFSET;
				m_pDoc->changeStruxFmt(PTC_AddFmt, posB, posB,
									   PP_NOPROPS, blockProps, PTX_Block);
			}
		}
	}

	m_pDoc->setDontImmediatelyLayout(false);
	_restorePieceTableState();
	_generalUpdate();
	m_pDoc->endUserAtomicGlob();
	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();
	_fixInsertionPointCoords();
	notifyListeners(AV_CHG_MOTION);
	return true;
}

/*!
 * Collect the cell struxes covered by the selection, or the cell
 * containing the caret when the selection is empty.
 */
UT_sint32 FV_View::_cellsInSelection(std::vector<const pf_Frag_Strux*> & vCells) const
{
	vCells.clear();
	if (!isInTable())
	{
		return 0;
	}
	PT_DocPosition posStart = getPoint();
	PT_DocPosition posEnd = posStart;
	if (!isSelectionEmpty())
	{
		PT_DocPosition posAnchor = m_Selection.getSelectionAnchor();
		if (posAnchor < posStart)
		{
			posStart = posAnchor;
		}
		else
		{
			posEnd = posAnchor;
		}
	}
	if (posStart == posEnd)
	{
		const pf_Frag_Strux* cellSDH = nullptr;
		if (m_pDoc->getStruxOfTypeFromPosition(posStart, PTX_SectionCell, &cellSDH) && cellSDH)
		{
			vCells.push_back(cellSDH);
		}
	}
	else
	{
		std::vector<fl_BlockLayout*> vBlock;
		getBlocksInSelection(&vBlock);
		for (UT_sint32 i = 0; i < static_cast<UT_sint32>(vBlock.size()); ++i)
		{
			const pf_Frag_Strux* cellSDH = nullptr;
			PT_DocPosition pos = vBlock[i]->getPosition(true);
			if (m_pDoc->getStruxOfTypeFromPosition(pos, PTX_SectionCell, &cellSDH) &&
				cellSDH && std::find(vCells.begin(), vCells.end(), cellSDH) == vCells.end())
			{
				vCells.push_back(cellSDH);
			}
		}
	}
	return static_cast<UT_sint32>(vCells.size());
}

/*!
 * Set the text direction on the cells covered by the selection (or the
 * caret's cell).  "ltr"/"rtl" set the dominant paragraph direction on
 * every block; "tbRl"/"btLr" set the cell-text-direction strux property
 * (OOXML w:textDirection top-to-bottom / bottom-to-top), which rotates
 * the cell contents in fp_CellContainer.
 */
bool FV_View::cmdCellTextDirection(const char * szDir)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	UT_return_val_if_fail(szDir, false);
	const bool bVert = !strcmp(szDir, "tbRl") || !strcmp(szDir, "btLr");
	if (!bVert && strcmp(szDir, "ltr") != 0 && strcmp(szDir, "rtl") != 0)
	{
		return false;
	}
	if (!isInTable())
	{
		return false;
	}

	const pf_Frag_Strux* tableSDH = nullptr;
	UT_return_val_if_fail(
		m_pDoc->getStruxOfTypeFromPosition(getPoint(), PTX_SectionTable,
										 &tableSDH) && tableSDH, false);

	std::vector<const pf_Frag_Strux*> vCells;
	UT_return_val_if_fail(_cellsInSelection(vCells) > 0, false);

	/* _changeCellParams/_restoreCellParams are the complete glob +
	 * wait-index pair (they do _saveAndNotifyPieceTableChange,
	 * beginUserAtomicGlob, the layout freeze and the unwind) */
	PT_DocPosition posTable = m_pDoc->getStruxPosition(tableSDH) + 1;
	_changeCellParams(posTable, tableSDH);

	if (bVert)
	{
		const PP_PropertyVector props = { "cell-text-direction", szDir };
		for (UT_sint32 i = 0; i < static_cast<UT_sint32>(vCells.size()); ++i)
		{
			PT_DocPosition posCell =
				m_pDoc->getStruxPosition(vCells[i]) + 1;
			m_pDoc->changeStruxFmt(PTC_AddFmt, posCell, posCell,
								   PP_NOPROPS, props, PTX_SectionCell);
		}
		_restoreCellParams(posTable, tableSDH);
		notifyListeners(AV_CHG_MOTION);
		return true;
	}

	/* back to horizontal: drop any vertical direction on the cells */
	const PP_PropertyVector clrProps = { "cell-text-direction", "" };
	for (UT_sint32 i = 0; i < static_cast<UT_sint32>(vCells.size()); ++i)
	{
		PT_DocPosition posCell =
			m_pDoc->getStruxPosition(vCells[i]) + 1;
		m_pDoc->changeStruxFmt(PTC_RemoveFmt, posCell, posCell,
							   PP_NOPROPS, clrProps, PTX_SectionCell);
	}

	const PP_PropertyVector blockProps = {
		"dom-dir", szDir
	};
	const UT_BidiCharType iNewDir =
		!strcmp(szDir, "rtl") ? UT_BIDI_RTL : UT_BIDI_LTR;
	for (UT_sint32 i = 0; i < static_cast<UT_sint32>(vCells.size()); ++i)
	{
		const pf_Frag_Strux* cellSDH = vCells[i];
		const pf_Frag_Strux* endSDH = m_pDoc->getEndCellStruxFromCellStrux(cellSDH);
		for (pf_Frag* pf = cellSDH->getNext();
			 pf && pf != endSDH; pf = pf->getNext())
		{
			if (pf->getType() == pf_Frag::PFT_Strux &&
				static_cast<pf_Frag_Strux*>(pf)->getStruxType() == PTX_Block)
			{
				PT_DocPosition posB = m_pDoc->getStruxPosition(
					static_cast<pf_Frag_Strux*>(pf)) + fl_BLOCK_STRUX_OFFSET;
				/* force the EndOfParagraph run to the opposite
				 * direction, as setBlockFormat() does for dom-dir */
				fl_BlockLayout * pBL = _findBlockAtPosition(posB);
				if (pBL && pBL->getLastContainer())
				{
					fp_Run * pLast = static_cast<fp_Line *>(
						pBL->getLastContainer())->getLastRun();
					if (pLast)
					{
						pLast->setDirection(iNewDir == UT_BIDI_RTL
											? UT_BIDI_LTR
											: UT_BIDI_RTL);
					}
				}
				m_pDoc->changeStruxFmt(PTC_AddFmt, posB, posB,
									   PP_NOPROPS, blockProps, PTX_Block);
			}
		}
	}

	_restoreCellParams(posTable, tableSDH);
	_fixInsertionPointCoords();
	notifyListeners(AV_CHG_MOTION);
	return true;
}

/*!
 * Apply cell margins (padding) to the cells covered by the selection,
 * or the caret's cell.  The arguments are dimension strings such as
 * "0.05in"; an empty string clears that edge back to the default.
 */
bool FV_View::cmdSetCellMargins(const char * szTop, const char * szRight,
								const char * szBottom, const char * szLeft)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	if (!isInTable())
	{
		return false;
	}
	const pf_Frag_Strux* tableSDH = nullptr;
	UT_return_val_if_fail(
		m_pDoc->getStruxOfTypeFromPosition(getPoint(), PTX_SectionTable,
										 &tableSDH) && tableSDH, false);
	std::vector<const pf_Frag_Strux*> vCells;
	UT_return_val_if_fail(_cellsInSelection(vCells) > 0, false);

	PT_DocPosition posTable = m_pDoc->getStruxPosition(tableSDH) + 1;
	_changeCellParams(posTable, tableSDH);

	const char * names[4] = { "cell-margin-top", "cell-margin-right",
							  "cell-margin-bottom", "cell-margin-left" };
	const char * vals[4] = { szTop, szRight, szBottom, szLeft };
	for (UT_sint32 i = 0; i < static_cast<UT_sint32>(vCells.size()); ++i)
	{
		PT_DocPosition posCell = m_pDoc->getStruxPosition(vCells[i]) + 1;
		for (int e = 0; e < 4; ++e)
		{
			if (!vals[e])
			{
				continue;
			}
			const PP_PropertyVector props = { names[e], vals[e] };
			m_pDoc->changeStruxFmt(
				(vals[e][0] ? PTC_AddFmt : PTC_RemoveFmt),
				posCell, posCell, PP_NOPROPS, props, PTX_SectionCell);
		}
	}

	_restoreCellParams(posTable, tableSDH);
	notifyListeners(AV_CHG_MOTION);
	return true;
}

/*!
 * Row/column counts of the table containing the caret - the Sort
 * dialog needs them to bound its column spinner.
 */
bool FV_View::getTableRowsCols(UT_sint32 * numRows, UT_sint32 * numCols) const
{
	if (!isInTable())
	{
		return false;
	}
	const pf_Frag_Strux* tableSDH = nullptr;
	if (!m_pDoc->getStruxOfTypeFromPosition(getPoint(), PTX_SectionTable,
										  &tableSDH) || !tableSDH)
	{
		return false;
	}
	return m_pDoc->getRowsColsFromTableStrux(tableSDH, isShowRevisions(),
										   getRevisionLevel(),
										   numRows, numCols);
}

/* common tail for the table-geometry writers below */
static void s_finishTableGeomChange(FV_View * pView)
{
	pView->_generalUpdate();
	pView->notifyListeners(AV_CHG_MOTION);
}

/*!
 * Stretch the table proportionally so it fills the width of its
 * containing column ("AutoFit Window").
 */
bool FV_View::cmdAutoFitWindow(void)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	if (!isInTable())
	{
		return false;
	}
	const pf_Frag_Strux* tableSDH;
	bool bRes = m_pDoc->getStruxOfTypeFromPosition(getPoint(), PTX_SectionTable, &tableSDH);
	UT_return_val_if_fail(bRes, false);
	PT_DocPosition posTable = m_pDoc->getStruxPosition(tableSDH) + 1;
	fl_TableLayout * pTL = static_cast<fl_TableLayout*>(
		m_pDoc->getNthFmtHandle(tableSDH, m_pLayout->getLID()));
	UT_return_val_if_fail(pTL, false);
	fp_TableContainer * pTab = static_cast<fp_TableContainer*>(pTL->getFirstContainer());
	UT_return_val_if_fail(pTab, false);
	UT_sint32 iNumCols = pTab->getNumCols();
	UT_return_val_if_fail(iNumCols > 0, false);

	// usable width = the enclosing column's allocation
	fp_Container * pCon = static_cast<fp_Container *>(pTab);
	while (pCon && !pCon->isColumnType())
	{
		pCon = pCon->getContainer();
	}
	UT_sint32 iUsable = pCon ? pCon->getWidth() : UT_convertToLogicalUnits("6.0in");
	if (iUsable <= 0)
	{
		return false;
	}

	UT_sint32 iTotal = 0;
	for (UT_sint32 i = 0; i < iNumCols; ++i)
	{
		fp_TableRowColumn * pCol = pTab->getNthCol(i);
		iTotal += pCol ? pCol->allocation : UT_convertToLogicalUnits("1.0in");
	}
	if (iTotal <= 0)
	{
		return false;
	}

	std::string sColWidth;
	UT_sint32 iUsed = 0;
	for (UT_sint32 i = 0; i < iNumCols; ++i)
	{
		fp_TableRowColumn * pCol = pTab->getNthCol(i);
		UT_sint32 iWidth = pCol ? pCol->allocation : UT_convertToLogicalUnits("1.0in");
		// proportional scale; last column absorbs rounding slack
		iWidth = (i == iNumCols - 1) ? (iUsable - iUsed)
			: static_cast<UT_sint32>(iWidth * static_cast<double>(iUsable )/ iTotal);
		iUsed += iWidth;
		if (iWidth < UT_convertToLogicalUnits("0.05in"))
		{
			iWidth = UT_convertToLogicalUnits("0.05in");
		}
		sColWidth += UT_formatDimensionString(DIM_IN,
			static_cast<double>(iWidth) / UT_LAYOUT_RESOLUTION, nullptr);
		sColWidth += "/";
	}

	_saveAndNotifyPieceTableChange();
	m_pDoc->disableListUpdates();
	m_pDoc->beginUserAtomicGlob();
	if (!isSelectionEmpty())
	{
		_clearSelection();
	}
	m_pDoc->setDontImmediatelyLayout(true);
	const PP_PropertyVector props = {
		"table-column-props", sColWidth.c_str(),
		"homogeneous", "0"
	};
	m_pDoc->changeStruxFmt(PTC_AddFmt, posTable, posTable, PP_NOPROPS, props, PTX_SectionTable);
	m_pDoc->setDontImmediatelyLayout(false);
	_restorePieceTableState();
	s_finishTableGeomChange(this);
	m_pDoc->endUserAtomicGlob();
	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();
	_fixInsertionPointCoords();
	_ensureInsertionPointOnScreen();
	return true;
}

/*!
 * Freeze the columns at their current on-screen widths ("Fixed Column
 * Width"): writes the live allocations into table-column-props.
 */
bool FV_View::cmdFixColumnWidths(void)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	if (!isInTable())
	{
		return false;
	}
	const pf_Frag_Strux* tableSDH;
	bool bRes = m_pDoc->getStruxOfTypeFromPosition(getPoint(), PTX_SectionTable, &tableSDH);
	UT_return_val_if_fail(bRes, false);
	PT_DocPosition posTable = m_pDoc->getStruxPosition(tableSDH) + 1;
	fl_TableLayout * pTL = static_cast<fl_TableLayout*>(
		m_pDoc->getNthFmtHandle(tableSDH, m_pLayout->getLID()));
	UT_return_val_if_fail(pTL, false);
	fp_TableContainer * pTab = static_cast<fp_TableContainer*>(pTL->getFirstContainer());
	UT_return_val_if_fail(pTab, false);
	UT_sint32 iNumCols = pTab->getNumCols();
	UT_return_val_if_fail(iNumCols > 0, false);

	std::string sColWidth;
	for (UT_sint32 i = 0; i < iNumCols; ++i)
	{
		fp_TableRowColumn * pCol = pTab->getNthCol(i);
		UT_sint32 iWidth = pCol ? pCol->allocation : UT_convertToLogicalUnits("1.0in");
		if (iWidth < UT_convertToLogicalUnits("0.05in"))
		{
			iWidth = UT_convertToLogicalUnits("0.05in");
		}
		sColWidth += UT_formatDimensionString(DIM_IN,
			static_cast<double>(iWidth) / UT_LAYOUT_RESOLUTION, nullptr);
		sColWidth += "/";
	}

	_saveAndNotifyPieceTableChange();
	m_pDoc->disableListUpdates();
	m_pDoc->beginUserAtomicGlob();
	m_pDoc->setDontImmediatelyLayout(true);
	const PP_PropertyVector props = {
		"table-column-props", sColWidth.c_str(),
		"homogeneous", "0"
	};
	m_pDoc->changeStruxFmt(PTC_AddFmt, posTable, posTable, PP_NOPROPS, props, PTX_SectionTable);
	m_pDoc->setDontImmediatelyLayout(false);
	_restorePieceTableState();
	s_finishTableGeomChange(this);
	m_pDoc->endUserAtomicGlob();
	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();
	_fixInsertionPointCoords();
	return true;
}

/*!
 * Make every column the same width, preserving the total table width.
 */
bool FV_View::cmdDistributeCols(void)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	if (!isInTable())
	{
		return false;
	}
	const pf_Frag_Strux* tableSDH;
	bool bRes = m_pDoc->getStruxOfTypeFromPosition(getPoint(), PTX_SectionTable, &tableSDH);
	UT_return_val_if_fail(bRes, false);
	PT_DocPosition posTable = m_pDoc->getStruxPosition(tableSDH) + 1;
	fl_TableLayout * pTL = static_cast<fl_TableLayout*>(
		m_pDoc->getNthFmtHandle(tableSDH, m_pLayout->getLID()));
	UT_return_val_if_fail(pTL, false);
	fp_TableContainer * pTab = static_cast<fp_TableContainer*>(pTL->getFirstContainer());
	UT_return_val_if_fail(pTab, false);
	UT_sint32 iNumCols = pTab->getNumCols();
	UT_return_val_if_fail(iNumCols > 0, false);

	UT_sint32 iTotal = 0;
	for (UT_sint32 i = 0; i < iNumCols; ++i)
	{
		fp_TableRowColumn * pCol = pTab->getNthCol(i);
		iTotal += pCol ? pCol->allocation : UT_convertToLogicalUnits("1.0in");
	}
	if (iTotal <= 0)
	{
		return false;
	}
	UT_sint32 iEach = iTotal / iNumCols;
	if (iEach < UT_convertToLogicalUnits("0.05in"))
	{
		iEach = UT_convertToLogicalUnits("0.05in");
	}

	std::string sColWidth;
	for (UT_sint32 i = 0; i < iNumCols; ++i)
	{
		UT_sint32 iWidth = (i == iNumCols - 1) ? iTotal - iEach * (iNumCols - 1) : iEach;
		sColWidth += UT_formatDimensionString(DIM_IN,
			static_cast<double>(iWidth) / UT_LAYOUT_RESOLUTION, nullptr);
		sColWidth += "/";
	}

	_saveAndNotifyPieceTableChange();
	m_pDoc->disableListUpdates();
	m_pDoc->beginUserAtomicGlob();
	m_pDoc->setDontImmediatelyLayout(true);
	const PP_PropertyVector props = {
		"table-column-props", sColWidth.c_str(),
		"homogeneous", "0"
	};
	m_pDoc->changeStruxFmt(PTC_AddFmt, posTable, posTable, PP_NOPROPS, props, PTX_SectionTable);
	m_pDoc->setDontImmediatelyLayout(false);
	_restorePieceTableState();
	s_finishTableGeomChange(this);
	m_pDoc->endUserAtomicGlob();
	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();
	_fixInsertionPointCoords();
	return true;
}

/*!
 * Make every row the same height, preserving the total table height.
 */
bool FV_View::cmdDistributeRows(void)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	if (!isInTable())
	{
		return false;
	}
	const pf_Frag_Strux* tableSDH;
	bool bRes = m_pDoc->getStruxOfTypeFromPosition(getPoint(), PTX_SectionTable, &tableSDH);
	UT_return_val_if_fail(bRes, false);
	PT_DocPosition posTable = m_pDoc->getStruxPosition(tableSDH) + 1;
	fl_TableLayout * pTL = static_cast<fl_TableLayout*>(
		m_pDoc->getNthFmtHandle(tableSDH, m_pLayout->getLID()));
	UT_return_val_if_fail(pTL, false);
	fp_TableContainer * pTab = static_cast<fp_TableContainer*>(pTL->getFirstContainer());
	UT_return_val_if_fail(pTab, false);
	UT_sint32 iNumRows = pTab->getNumRows();
	UT_return_val_if_fail(iNumRows > 0, false);

	UT_sint32 iTotal = 0;
	for (UT_sint32 i = 0; i < iNumRows; ++i)
	{
		fp_TableRowColumn * pRow = pTab->getNthRow(i);
		iTotal += pRow ? pRow->allocation : UT_convertToLogicalUnits("0.25in");
	}
	if (iTotal <= 0)
	{
		return false;
	}
	UT_sint32 iEach = iTotal / iNumRows;
	if (iEach < UT_convertToLogicalUnits("0.1in"))
	{
		iEach = UT_convertToLogicalUnits("0.1in");
	}

	std::string sRowHeight;
	for (UT_sint32 i = 0; i < iNumRows; ++i)
	{
		sRowHeight += UT_formatDimensionString(DIM_IN,
			static_cast<double>(iEach) / UT_LAYOUT_RESOLUTION, nullptr);
		sRowHeight += "/";
	}

	_saveAndNotifyPieceTableChange();
	m_pDoc->disableListUpdates();
	m_pDoc->beginUserAtomicGlob();
	m_pDoc->setDontImmediatelyLayout(true);
	const PP_PropertyVector props = {
		"table-row-heights", sRowHeight.c_str()
	};
	m_pDoc->changeStruxFmt(PTC_AddFmt, posTable, posTable, PP_NOPROPS, props, PTX_SectionTable);
	m_pDoc->setDontImmediatelyLayout(false);
	_restorePieceTableState();
	s_finishTableGeomChange(this);
	m_pDoc->endUserAtomicGlob();
	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();
	_fixInsertionPointCoords();
	return true;
}

/*!
 * Set an exact width (e.g. "5cm") on the columns spanned by the
 * selection, or the column containing the caret.
 */
bool FV_View::cmdTableColWidth(const char * szDim, PT_DocPosition posCell)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	UT_return_val_if_fail(szDim && *szDim, false);
	double dNew = UT_convertToInches(szDim);
	if (dNew <= 0.0)
	{
		return false;
	}
	UT_sint32 iNewWidth = static_cast<UT_sint32>(
		dNew * UT_LAYOUT_RESOLUTION + 0.5);
	const PT_DocPosition posRef = posCell ? posCell : getPoint();
	if (!isInTable(posRef))
	{
		return false;
	}
	const pf_Frag_Strux* tableSDH;
	bool bRes = m_pDoc->getStruxOfTypeFromPosition(posRef, PTX_SectionTable, &tableSDH);
	UT_return_val_if_fail(bRes, false);
	PT_DocPosition posTable = m_pDoc->getStruxPosition(tableSDH) + 1;
	fl_TableLayout * pTL = static_cast<fl_TableLayout*>(
		m_pDoc->getNthFmtHandle(tableSDH, m_pLayout->getLID()));
	UT_return_val_if_fail(pTL, false);
	fp_TableContainer * pTab = static_cast<fp_TableContainer*>(pTL->getFirstContainer());
	UT_return_val_if_fail(pTab, false);
	UT_sint32 iNumCols = pTab->getNumCols();
	UT_return_val_if_fail(iNumCols > 0, false);

	// columns covered by the selection, else the caret cell's column
	UT_sint32 c0, cR0, t0, b0, c1, cR1, t1, b1;
	getCellParams(posRef, &c0, &cR0, &t0, &b0);
	c1 = cR0 - 1;
	if (!isSelectionEmpty())
	{
		PT_DocPosition posAnchor = m_Selection.getSelectionAnchor();
		if (isInTable(posAnchor))
		{
			getCellParams(posAnchor, &c1, &cR1, &t1, &b1);
			if (c0 > c1) { UT_sint32 t = c0; c0 = c1; c1 = t; }
			if (c1 < cR1 - 1) { c1 = cR1 - 1; }
		}
	}
	if (c0 < 0) { c0 = 0; }
	if (c1 >= iNumCols) { c1 = iNumCols - 1; }

	std::string sColWidth;
	for (UT_sint32 i = 0; i < iNumCols; ++i)
	{
		fp_TableRowColumn * pCol = pTab->getNthCol(i);
		UT_sint32 iWidth = pCol ? pCol->allocation : UT_convertToLogicalUnits("1.0in");
		if (i >= c0 && i <= c1)
		{
			iWidth = iNewWidth;
		}
		if (iWidth < UT_convertToLogicalUnits("0.05in"))
		{
			iWidth = UT_convertToLogicalUnits("0.05in");
		}
		sColWidth += UT_formatDimensionString(DIM_IN,
			static_cast<double>(iWidth) / UT_LAYOUT_RESOLUTION, nullptr);
		sColWidth += "/";
	}

	_saveAndNotifyPieceTableChange();
	m_pDoc->disableListUpdates();
	m_pDoc->beginUserAtomicGlob();
	m_pDoc->setDontImmediatelyLayout(true);
	const PP_PropertyVector props = {
		"table-column-props", sColWidth.c_str(),
		"homogeneous", "0"
	};
	m_pDoc->changeStruxFmt(PTC_AddFmt, posTable, posTable, PP_NOPROPS, props, PTX_SectionTable);
	m_pDoc->setDontImmediatelyLayout(false);
	_restorePieceTableState();
	s_finishTableGeomChange(this);
	m_pDoc->endUserAtomicGlob();
	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();
	_fixInsertionPointCoords();
	return true;
}

/*!
 * Report the current row height and column width of the caret cell,
 * converted to the requested display unit. Used by the Table Layout
 * Cell Size spin fields. Returns false when the caret is not in a
 * table or the layout has not produced a table container yet.
 */
bool FV_View::getTableCellDims(UT_Dimension unit,
							   double & dHeight, double & dWidth)
{
	dHeight = 0.0;
	dWidth = 0.0;
	if (!isInTable())
	{
		return false;
	}
	const pf_Frag_Strux* tableSDH;
	if (!m_pDoc->getStruxOfTypeFromPosition(getPoint(), PTX_SectionTable, &tableSDH))
	{
		return false;
	}
	fl_TableLayout * pTL = static_cast<fl_TableLayout*>(
		m_pDoc->getNthFmtHandle(tableSDH, m_pLayout->getLID()));
	UT_return_val_if_fail(pTL, false);
	fp_TableContainer * pTab = static_cast<fp_TableContainer*>(pTL->getFirstContainer());
	UT_return_val_if_fail(pTab, false);

	UT_sint32 iLeft, iRight, iTop, iBot;
	getCellParams(getPoint(), &iLeft, &iRight, &iTop, &iBot);
	fp_TableRowColumn * pRow = pTab->getNthRow(iTop);
	fp_TableRowColumn * pCol = pTab->getNthCol(iLeft);
	if (pRow)
	{
		dHeight = UT_convertInchesToDimension(
			static_cast<double>(pRow->allocation) / UT_LAYOUT_RESOLUTION,
			unit);
	}
	if (pCol)
	{
		dWidth = UT_convertInchesToDimension(
			static_cast<double>(pCol->allocation) / UT_LAYOUT_RESOLUTION,
			unit);
	}
	return pRow || pCol;
}

/*!
 * Set an exact height (e.g. "2cm") on the rows spanned by the
 * selection, or the row containing the caret.
 */
bool FV_View::cmdTableRowHeight(const char * szDim, PT_DocPosition posCell)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	UT_return_val_if_fail(szDim && *szDim, false);
	double dNew = UT_convertToInches(szDim);
	if (dNew <= 0.0)
	{
		return false;
	}
	UT_sint32 iNewHeight = static_cast<UT_sint32>(
		dNew * UT_LAYOUT_RESOLUTION + 0.5);
	const PT_DocPosition posRef = posCell ? posCell : getPoint();
	if (!isInTable(posRef))
	{
		return false;
	}
	const pf_Frag_Strux* tableSDH;
	bool bRes = m_pDoc->getStruxOfTypeFromPosition(posRef, PTX_SectionTable, &tableSDH);
	UT_return_val_if_fail(bRes, false);
	PT_DocPosition posTable = m_pDoc->getStruxPosition(tableSDH) + 1;
	fl_TableLayout * pTL = static_cast<fl_TableLayout*>(
		m_pDoc->getNthFmtHandle(tableSDH, m_pLayout->getLID()));
	UT_return_val_if_fail(pTL, false);
	fp_TableContainer * pTab = static_cast<fp_TableContainer*>(pTL->getFirstContainer());
	UT_return_val_if_fail(pTab, false);
	UT_sint32 iNumRows = pTab->getNumRows();
	UT_return_val_if_fail(iNumRows > 0, false);

	UT_sint32 c0, cR0, t0, b0, c1, cR1, t1, b1;
	getCellParams(posRef, &c0, &cR0, &t0, &b0);
	UT_sint32 r0 = t0, r1 = b0 - 1;
	if (!isSelectionEmpty())
	{
		PT_DocPosition posAnchor = m_Selection.getSelectionAnchor();
		if (isInTable(posAnchor))
		{
			getCellParams(posAnchor, &c1, &cR1, &t1, &b1);
			if (t1 < r0) { r0 = t1; }
			if (b1 - 1 > r1) { r1 = b1 - 1; }
		}
	}
	if (r0 < 0) { r0 = 0; }
	if (r1 >= iNumRows) { r1 = iNumRows - 1; }

	std::string sRowHeight;
	for (UT_sint32 i = 0; i < iNumRows; ++i)
	{
		fp_TableRowColumn * pRow = pTab->getNthRow(i);
		UT_sint32 iHeight = pRow ? pRow->allocation : UT_convertToLogicalUnits("0.25in");
		if (i >= r0 && i <= r1)
		{
			iHeight = iNewHeight;
		}
		if (iHeight < UT_convertToLogicalUnits("0.1in"))
		{
			iHeight = UT_convertToLogicalUnits("0.1in");
		}
		sRowHeight += UT_formatDimensionString(DIM_IN,
			static_cast<double>(iHeight) / UT_LAYOUT_RESOLUTION, nullptr);
		sRowHeight += "/";
	}

	_saveAndNotifyPieceTableChange();
	m_pDoc->disableListUpdates();
	m_pDoc->beginUserAtomicGlob();
	m_pDoc->setDontImmediatelyLayout(true);
	const PP_PropertyVector props = {
		"table-row-heights", sRowHeight.c_str()
	};
	m_pDoc->changeStruxFmt(PTC_AddFmt, posTable, posTable, PP_NOPROPS, props, PTX_SectionTable);
	m_pDoc->setDontImmediatelyLayout(false);
	_restorePieceTableState();
	s_finishTableGeomChange(this);
	m_pDoc->endUserAtomicGlob();
	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();
	_fixInsertionPointCoords();
	return true;
}

/* sort-key comparison for cmdSortTableRows: type gates which parser
 * runs; keys that don't parse for a typed sort fall back to text and
 * sort after keys that did (Word puts numbers/dates before text) */
static int s_sortKeyCmp(const char * sa, const char * sb, UT_sint32 iType)
{
	char * ea = nullptr;
	char * eb = nullptr;
	double da = strtod(sa, &ea);
	double db = strtod(sb, &eb);
	const bool bNumA = (ea != sa && *ea == 0);
	const bool bNumB = (eb != sb && *eb == 0);
	if (iType == FV_View::TABLE_SORT_DATE)
	{
		GDate gda, gdb;
		g_date_clear(&gda, 1);
		g_date_clear(&gdb, 1);
		g_date_set_parse(&gda, sa);
		g_date_set_parse(&gdb, sb);
		const bool bDa = g_date_valid(&gda);
		const bool bDb = g_date_valid(&gdb);
		if (bDa && bDb)
		{
			return g_date_compare(&gda, &gdb);
		}
		if (bDa != bDb)
		{
			return bDa ? -1 : 1;
		}
	}
	else if (iType == FV_View::TABLE_SORT_NUMBER)
	{
		if (bNumA && bNumB)
		{
			return (da < db) ? -1 : (da > db ? 1 : 0);
		}
		if (bNumA != bNumB)
		{
			return bNumA ? -1 : 1;
		}
	}
	else if (bNumA && bNumB)
	{
		/* AUTO: numeric when both keys parse fully, TEXT never */
		if (iType == FV_View::TABLE_SORT_TEXT)
		{
			return g_utf8_collate(sa, sb);
		}
		return (da < db) ? -1 : (da > db ? 1 : 0);
	}
	return g_utf8_collate(sa, sb);
}

/*!
 * Sort the rows of the table by the text in column iSortCol (the caret
 * column when negative).  Rows move as a whole: each target row's cells
 * are refilled with the source row's text, keeping cell/paragraph
 * formatting.  With bSkipHeader the first row stays put.  iSortType is
 * one of TABLE_SORT_AUTO/TEXT/NUMBER/DATE (Word's Sort "Type" list).
 */
bool FV_View::cmdSortTableRows(bool bAsc, UT_sint32 iSortCol, bool bSkipHeader,
							   UT_sint32 iSortType)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	if (!isInTable())
	{
		return false;
	}
	const pf_Frag_Strux* tableSDH;
	bool bRes = m_pDoc->getStruxOfTypeFromPosition(getPoint(), PTX_SectionTable, &tableSDH);
	UT_return_val_if_fail(bRes, false);
	fl_TableLayout * pTL = static_cast<fl_TableLayout*>(
		m_pDoc->getNthFmtHandle(tableSDH, m_pLayout->getLID()));
	UT_return_val_if_fail(pTL, false);
	fp_TableContainer * pTab = static_cast<fp_TableContainer*>(pTL->getFirstContainer());
	UT_return_val_if_fail(pTab, false);
	UT_sint32 iNumRows = pTab->getNumRows();
	UT_sint32 iNumCols = pTab->getNumCols();
	UT_return_val_if_fail(iNumRows > 1 && iNumCols > 0, false);

	if (iSortCol < 0)
	{
		UT_sint32 cL, cR, cT, cB;
		getCellParams(getPoint(), &cL, &cR, &cT, &cB);
		iSortCol = cL;
	}
	if (iSortCol < 0 || iSortCol >= iNumCols)
	{
		return false;
	}
	const UT_sint32 iFirst = bSkipHeader ? 1 : 0;
	if (iNumRows - iFirst < 2)
	{
		return false;
	}

	// snapshot every cell's text (merged cells share a strux; the same
	// text is fine at each covered slot)
	std::vector<std::vector<UT_UTF8String>> texts(
		iNumRows, std::vector<UT_UTF8String>(iNumCols));
	for (UT_sint32 r = 0; r < iNumRows; ++r)
	{
		for (UT_sint32 c = 0; c < iNumCols; ++c)
		{
			fp_CellContainer * pCC = pTab->getCellAtRowColumn(r, c);
			if (!pCC)
			{
				continue;
			}
			fl_CellLayout * pCellL =
				static_cast<fl_CellLayout *>(pCC->getSectionLayout());
			if (!pCellL)
			{
				continue;
			}
			UT_GrowBuf buf;
			buf.truncate(0);
			pCellL->appendTextToBuf(buf);
			if (buf.getLength() > 0)
			{
				texts[r][c].appendUCS4(reinterpret_cast<const UT_UCS4Char *>(
										   buf.getPointer(0)), buf.getLength());
			}
		}
	}

	// sort the row order through the requested key type
	std::vector<UT_sint32> order(iNumRows);
	for (UT_sint32 i = 0; i < iNumRows; ++i)
	{
		order[i] = i;
	}
	std::stable_sort(order.begin() + iFirst, order.end(),
		[&texts, iSortCol, bAsc, iSortType](UT_sint32 a, UT_sint32 b)
		{
			int cmp = s_sortKeyCmp(texts[a][iSortCol].utf8_str(),
								   texts[b][iSortCol].utf8_str(),
								   iSortType);
			return bAsc ? (cmp < 0) : (cmp > 0);
		});

	bool bSame = true;
	for (UT_sint32 i = iFirst; i < iNumRows; ++i)
	{
		if (order[i] != i)
		{
			bSame = false;
			break;
		}
	}
	if (bSame)
	{
		return true;
	}

	_saveAndNotifyPieceTableChange();
	m_pDoc->disableListUpdates();
	m_pDoc->beginUserAtomicGlob();
	if (!isSelectionEmpty())
	{
		_clearSelection();
	}
	m_pDoc->setDontImmediatelyLayout(true);

	// rewrite each target row's cells with the source row's text;
	// strux positions are looked up fresh for every cell because the
	// document shifts as we edit
	for (UT_sint32 r = iFirst; r < iNumRows; ++r)
	{
		for (UT_sint32 c = 0; c < iNumCols; ++c)
		{
			const pf_Frag_Strux* cellSDH = m_pDoc->getCellStruxFromRowCol(
				tableSDH, isShowRevisions(), getRevisionLevel(), r, c);
			if (!cellSDH)
			{
				continue;
			}
			const UT_UTF8String & sNew = texts[order[r]][c];
			UT_UCS4String sUCS = sNew.ucs4_str();

			PT_DocPosition posCell = m_pDoc->getStruxPosition(cellSDH);
			const pf_Frag_Strux* endSDH =
				m_pDoc->getEndCellStruxFromCellStrux(cellSDH);
			if (!endSDH)
			{
				continue;
			}
			PT_DocPosition posEnd = m_pDoc->getStruxPosition(endSDH);
			if (posEnd > posCell + 2)
			{
				PP_AttrProp attrBefore;
				UT_uint32 iDel = 0;
				m_pDoc->deleteSpan(posCell + 2, posEnd,
								   &attrBefore, iDel);
			}
			if (sUCS.length() > 0)
			{
				m_pDoc->insertSpan(posCell + 2, sUCS.ucs4_str(),
								   static_cast<UT_uint32>(sUCS.length()));
			}
		}
	}

	m_pDoc->setDontImmediatelyLayout(false);
	_restorePieceTableState();
	_generalUpdate();
	m_pDoc->endUserAtomicGlob();
	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();
	_fixInsertionPointCoords();
	_ensureInsertionPointOnScreen();
	notifyListeners(AV_CHG_MOTION);
	return true;
}

/*!
 * Toggle the "header-row" property on the cells of the row containing
 * the caret.  Rows marked this way are treated as heading rows (to be
 * repeated at the top of each page the table breaks onto); the property
 * also round-trips through the document format.
 */
bool FV_View::cmdToggleRepeatHeader(void)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	if (!isInTable())
	{
		return false;
	}
	const pf_Frag_Strux* tableSDH;
	bool bRes = m_pDoc->getStruxOfTypeFromPosition(getPoint(), PTX_SectionTable, &tableSDH);
	UT_return_val_if_fail(bRes, false);

	bool bOn = !isRepeatHeaderOn();
	UT_sint32 iLeft, iRight, iTop, iBot;
	getCellParams(getPoint(), &iLeft, &iRight, &iTop, &iBot);
	UT_sint32 numRows = 0, numCols = 0;
	m_pDoc->getRowsColsFromTableStrux(tableSDH, isShowRevisions(), getRevisionLevel(),
									&numRows, &numCols);
	UT_return_val_if_fail(numRows > 0 && numCols > 0, false);

	/* _changeCellParams is the complete glob + wait-index pair opener
	 * (an extra beginUserAtomicGlob here would leak a nesting level) */
	PT_DocPosition posTable = m_pDoc->getStruxPosition(tableSDH) + 1;
	_changeCellParams(posTable, tableSDH);

	std::vector<const pf_Frag_Strux*> done;
	for (UT_sint32 i = 0; i < numCols; ++i)
	{
		const pf_Frag_Strux* cell = m_pDoc->getCellStruxFromRowCol(
			tableSDH, isShowRevisions(), getRevisionLevel(), iTop, i);
		if (!cell || std::find(done.begin(), done.end(), cell) != done.end())
		{
			continue;
		}
		done.push_back(cell);
		PT_DocPosition posCell = m_pDoc->getStruxPosition(cell) + 1;
		if (bOn)
		{
			const PP_PropertyVector props = { "header-row", "1" };
			m_pDoc->changeStruxFmt(PTC_AddFmt, posCell, posCell,
								   PP_NOPROPS, props, PTX_SectionCell);
		}
		else
		{
			const PP_PropertyVector props = { "header-row", "" };
			m_pDoc->changeStruxFmt(PTC_RemoveFmt, posCell, posCell,
								   PP_NOPROPS, props, PTX_SectionCell);
		}
	}

	/* balance the _changeCellParams bump; also performs the full
	 * update tail (rebuild, glob end, list updates) */
	_restoreCellParams(posTable, tableSDH);
	notifyListeners(AV_CHG_MOTION);
	return true;
}

/* is the caret's row marked as a repeating header row? */
bool FV_View::isRepeatHeaderOn(void) const
{
	if (!isInTable())
	{
		return false;
	}
	const pf_Frag_Strux* cellSDH = nullptr;
	if (!m_pDoc->getStruxOfTypeFromPosition(getPoint(), PTX_SectionCell, &cellSDH) ||
		!cellSDH)
	{
		return false;
	}
	const char * szVal = nullptr;
	m_pDoc->getPropertyFromStrux(cellSDH, isShowRevisions(), getRevisionLevel(),
								 "header-row", &szVal);
	return szVal && szVal[0] && strcmp(szVal, "0") != 0;
}

/*!
 * Eraser: clicking near a cell border merges the cell with the neighbour
 * across that border (vertical edge merges left/right, horizontal edge
 * merges above/below).  Returns false when the click lands deep inside a
 * cell or outside a table.
 */
bool FV_View::cmdEraseTableBorder(UT_sint32 xPos, UT_sint32 yPos)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	PT_DocPosition pos = getDocPositionFromXY(xPos, yPos);
	if (!isInTable(pos))
	{
		return false;
	}
	fp_CellContainer * pCell = getCellAtPos(pos);
	UT_return_val_if_fail(pCell, false);

	// cell bounds on screen: accumulate container offsets up to the
	// column, then add the page's screen origin
	fp_TableContainer * pTab =
		static_cast<fp_TableContainer *>(pCell->getTopmostTable());
	fp_TableContainer * pBroke = pTab ? pTab->getFirstBrokenTable() : nullptr;
	UT_return_val_if_fail(pBroke && pBroke->getPage(), false);

	UT_sint32 xoff = 0, yoff = 0;
	fp_Page * pPage = pBroke->getPage();
	getPageScreenOffsets(pPage, xoff, yoff);
	fp_Container * pCon = static_cast<fp_Container *>(pCell);
	while (pCon && !pCon->isColumnType())
	{
		xoff += pCon->getX();
		yoff += pCon->getY();
		pCon = pCon->getContainer();
	}
	if (pCon)
	{
		xoff += pCon->getX();
		yoff += pCon->getY();
	}
	yoff -= pBroke->getYBreak();

	UT_Rect r;
	r.left = xoff;
	r.top = yoff;
	r.width = getGraphics()->tdu(pCell->getFullWidth());
	r.height = getGraphics()->tdu(pCell->getFullHeight());
	r.left = getGraphics()->tdu(r.left);
	r.top = getGraphics()->tdu(r.top);

	UT_sint32 dL = static_cast<UT_sint32>(labs(xPos - r.left));
	UT_sint32 dR = static_cast<UT_sint32>(labs(xPos - (r.left + r.width)));
	UT_sint32 dT = static_cast<UT_sint32>(labs(yPos - r.top));
	UT_sint32 dB = static_cast<UT_sint32>(labs(yPos - (r.top + r.height)));
	UT_sint32 dMin = UT_MIN(UT_MIN(dL, dR), UT_MIN(dT, dB));
	const UT_sint32 iSlop = 12; /* pixels */
	if (dMin > iSlop)
	{
		return false;
	}

	UT_sint32 iLeft, iRight, iTop, iBot;
	getCellParams(pos, &iLeft, &iRight, &iTop, &iBot);
	const pf_Frag_Strux* tableSDH;
	bool bRes = m_pDoc->getStruxOfTypeFromPosition(pos, PTX_SectionTable, &tableSDH);
	UT_return_val_if_fail(bRes, false);
	PT_DocPosition posTable = m_pDoc->getStruxPosition(tableSDH) + 1;
	UT_sint32 numRows = 0, numCols = 0;
	m_pDoc->getRowsColsFromTableStrux(tableSDH, isShowRevisions(), getRevisionLevel(),
									&numRows, &numCols);

	PT_DocPosition posOther = 0;
	if (dMin == dL && iLeft > 0)
	{
		posOther = findCellPosAt(posTable, iTop, iLeft - 1);
	}
	else if (dMin == dR && iRight < numCols)
	{
		posOther = findCellPosAt(posTable, iTop, iRight);
	}
	else if (dMin == dT && iTop > 0)
	{
		posOther = findCellPosAt(posTable, iTop - 1, iLeft);
	}
	else if (dMin == dB && iBot < numRows)
	{
		posOther = findCellPosAt(posTable, iBot, iLeft);
	}
	if (posOther == 0)
	{
		return false; // outer edge: nothing to merge across
	}
	return cmdMergeCells(pos, posOther);
}


/*!
 * Insert a column containing the position posCol, insert the column before the
 * current column.
 */
bool FV_View::cmdInsertCol(PT_DocPosition posCol, bool bBefore)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	UT_sint32 numColsForInsertion = getNumColumnsInSelection();
	if(numColsForInsertion == 0)
	{
		return false;
	}

	const pf_Frag_Strux* cellSDH,*tableSDH;
	bool bRes = m_pDoc->getStruxOfTypeFromPosition(posCol,PTX_SectionCell,&cellSDH);
	UT_return_val_if_fail(bRes, false);
	bRes = m_pDoc->getStruxOfTypeFromPosition(posCol,PTX_SectionTable,&tableSDH);
	UT_return_val_if_fail(bRes, false);
	PT_DocPosition posTable = m_pDoc->getStruxPosition(tableSDH) + 1;
	PT_DocPosition posCell = posCol;
	UT_sint32 iLeft,iRight,iTop,iBot;
	getCellParams(posCell, &iLeft, &iRight,&iTop,&iBot);

	//
	// Now find the number of rows and columns in this table. This is easiest to
	// get from the table container
	//
	fl_TableLayout * pTL = static_cast<fl_TableLayout*>(m_pDoc->getNthFmtHandle(tableSDH,m_pLayout->getLID()));
	UT_return_val_if_fail(pTL,false);
	fp_TableContainer *pTab = static_cast <fp_TableContainer*>(pTL->getFirstContainer());
	UT_return_val_if_fail(pTab,false);
	bool bInsertEnd = (!bBefore && iRight == pTab->getNumCols());

	// Get the attributes and properties of the block containing posCol. These attributes and properties
	// will be copied in the new cells.
	fl_BlockLayout * pBL = getBlockAtPosition(posCol);
	const PP_AttrProp * pAP = nullptr;
	m_pDoc->getAttrProp(m_pDoc->getAPIFromStrux(pBL->getStruxDocHandle()), &pAP);
	UT_return_val_if_fail(pAP, false);

	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();

	// Turn off list updates

	m_pDoc->disableListUpdates();
	m_pDoc->beginUserAtomicGlob();
	if (!isSelectionEmpty())
	{
		_clearSelection();
	}
	m_pDoc->setDontImmediatelyLayout(true);
	//
	// Now trigger a rebuild of the whole table by sending a changeStrux to the table strux
	// with property table-wait-index incremented by 1 so that it is set to a value different from 0.
	//
	PP_PropertyVector tableProps = {
		"table-wait-index", UT_std_string_sprintf("%d", pTL->getTableWaitIndex() + 1)
	};
	m_pDoc->changeStruxFmt(PTC_AddFmt, posTable, posTable, PP_NOPROPS, tableProps, PTX_SectionTable);

	//
	// Loop trough the whole table creating new cells where necessary to add a column.
	// Also shift the left and right attach of the existing cells to make place for
	// the new cells.
	//
	fl_CellLayout* pCL = static_cast<fl_CellLayout*>(pTL->getFirstLayout());
	UT_sint32 iLeftInsert = (bBefore ? iLeft:iRight);
	PT_DocPosition posFirstInsert = 0;
	UT_sint32 iCurLeft, iCurRight, iCurTop, iCurBot;
	UT_sint32 iRow = 0;
	while (pCL)
	{
		if (!bInsertEnd && (pCL->getLeftAttach() < iLeftInsert) && (pCL->getRightAttach() > iLeftInsert))
		{
			// There is a merged cell. Do not add cells
			iRow += pCL->getBottomAttach() - pCL->getTopAttach();
		}
		else if ((!bInsertEnd && (pCL->getTopAttach() == iRow) && (pCL->getLeftAttach() >= iLeftInsert)) ||
				 (bInsertEnd && (pCL->getTopAttach() == iRow + 1)))
		{
			// add cells before pCL
			posCell = pCL->getPosition(true);
			if (posFirstInsert == 0)
			{
				posFirstInsert = posCell + 2;
			}
			iCurLeft = iLeftInsert;
			for (UT_sint32 k = 0; k < numColsForInsertion; k++)
			{
				bRes |= _insertCellAt(posCell, iCurLeft, iCurLeft + 1, iRow, iRow + 1, 
									  pAP->getAttributes(), pAP->getProperties());
				UT_ASSERT(bRes);
				posCell += 3;
				iCurLeft++;
			}
			iRow++;  // this variable is incremented when the cells on a given row have been added.
		}

		if (pCL->getRightAttach() > iLeftInsert)
		{
			// shift left and right attach
			iCurLeft = pCL->getLeftAttach();
			iCurRight = pCL->getRightAttach();
			iCurTop = pCL->getTopAttach();
			iCurBot = pCL->getBottomAttach();
			if (pCL->getLeftAttach() >= iLeftInsert)
			{
				iCurLeft += numColsForInsertion;
			}
			iCurRight += numColsForInsertion;
			posCell = m_pDoc->getStruxPosition(pCL->getStruxDocHandle());
			bRes |= _changeCellAttach(posCell+1, iCurLeft, iCurRight, iCurTop, iCurBot);
			UT_ASSERT(bRes);
		}
		pCL = static_cast<fl_CellLayout*>(pCL->getNext());
	}

	if (bInsertEnd)
	{
		// Add cells at the end of the table
		posCell = m_pDoc->getStruxPosition(pTL->getEndStruxDocHandle());
		if (posFirstInsert == 0)
		{
			posFirstInsert = posCell + 2;
		}
		iCurLeft = iLeftInsert;
		for (UT_sint32 k = 0; k < numColsForInsertion; k++)
		{
			bRes |= _insertCellAt(posCell, iCurLeft, iCurLeft + 1, iRow, iRow + 1, 
								  pAP->getAttributes(), pAP->getProperties());
			UT_ASSERT(bRes);
			posCell += 3;
			iCurLeft++;
		}
		iRow++;  // this variable is incremented when the cells on a given row have been added.
	}
	//
	// Now trigger a rebuild of the whole table by sending a changeStrux to the table strux
	// with the property table-wait-index decremented by 1 and removed if it is equal to 0.
	//
	if (pTL->getTableWaitIndex() == 1)
	{
		m_pDoc->changeStruxFmt(PTC_RemoveFmt, posTable, posTable, PP_NOPROPS, tableProps, PTX_SectionTable);
	}
	else
	{
		tableProps[1] = UT_std_string_sprintf("%d", pTL->getTableWaitIndex() - 1);
		m_pDoc->changeStruxFmt(PTC_AddFmt, posTable, posTable, PP_NOPROPS, tableProps, PTX_SectionTable);
	}
	//
	// OK finish everything off with the various parameters which allow the formatter to
	// be updated.
	//
	m_pDoc->setDontImmediatelyLayout(false);

	// Signal PieceTable Changes have finished
	_restorePieceTableState();
	_generalUpdate();
	m_pDoc->endUserAtomicGlob();

	// restore updates and clean up dirty lists
	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();
	// Put the insertion point in a legal position
	//
	setPoint(posFirstInsert);
	_fixInsertionPointCoords();
	_ensureInsertionPointOnScreen();
	notifyListeners(AV_CHG_MOTION);
	return bRes;
}

/*!
 * posRow is the position of the start of the selection in the table.
 * insert rows into the table.
 */
bool FV_View::cmdInsertRow(PT_DocPosition posRow, bool bBefore)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	UT_sint32 numRowsForInsertion = getNumRowsInSelection();
	if(numRowsForInsertion == 0)
	{
		if(isSelectionEmpty() && isInTable(posRow))
		{
			numRowsForInsertion = 1;
		}
		else
		{
			return false;
		}
	}

	const pf_Frag_Strux* cellSDH,*tableSDH;
	bool bRes = m_pDoc->getStruxOfTypeFromPosition(posRow,PTX_SectionCell,&cellSDH);
	UT_return_val_if_fail(bRes, false);
	bRes = m_pDoc->getStruxOfTypeFromPosition(posRow,PTX_SectionTable,&tableSDH);
	UT_return_val_if_fail(bRes, false);
	PT_DocPosition posTable = m_pDoc->getStruxPosition(tableSDH) + 1;
	PT_DocPosition posCell = posRow;
	UT_sint32 iLeft,iRight,iTop,iBot;
	getCellParams(posCell, &iLeft, &iRight,&iTop,&iBot);

	//
	// Now find the number of rows and columns in this table. This is easiest to
	// get from the table container
	//
	fl_TableLayout * pTL = static_cast<fl_TableLayout*>(m_pDoc->getNthFmtHandle(tableSDH,m_pLayout->getLID()));
	UT_return_val_if_fail(pTL,false);
	fp_TableContainer *pTab = static_cast <fp_TableContainer*>(pTL->getFirstContainer());
	UT_return_val_if_fail(pTab,false);
	UT_sint32 numCols = pTab->getNumCols();
	UT_sint32 numRows = pTab->getNumRows();

	// Get the attributes and properties of the block containing posRow. These attributes and properties
	// will be copied in the new cell. 
	fl_BlockLayout * pBL = getBlockAtPosition(posRow);
	const PP_AttrProp * pAP = nullptr;
	m_pDoc->getAttrProp(m_pDoc->getAPIFromStrux(pBL->getStruxDocHandle()), &pAP);
	UT_return_val_if_fail(pAP, false);

	//
	// Find the position in the piece table to insert the row.
	// Have to handle table with merged cells. Find out if a merged cell
	// interferes with the insert cmd and set bComplexInsert to true in that case.
	// Then create a vector of columns where a new cell should be inserted

	fl_CellLayout* pCL = nullptr;
	fp_CellContainer* pCell = nullptr;
	bool bComplexInsert = false;
	UT_sint32 iTopInsert = (bBefore ? iTop:iBot);
	UT_sint32 prevTop = iTopInsert;
	std::vector<UT_sint32> vColInsert;
	if (bBefore || (iBot < numRows))
	{
		pCell = pTab->getCellAtRowColumn(iTopInsert,0);
		UT_return_val_if_fail(pCell,false);
		UT_sint32 iPrevRight = 0;
		while (pCell && pCell->getTopAttach() < iTopInsert)
		{
			pCell = static_cast<fp_CellContainer*>(pCell->getNext());
		}
		UT_return_val_if_fail(pCell,false);
		pCL = static_cast<fl_CellLayout *>(pCell->getSectionLayout());
		UT_return_val_if_fail(pCL,false);
		posCell = pCL->getPosition(true);
		while (pCell && pCell->getTopAttach() == iTopInsert)
		{
			if (pCell->getLeftAttach() != iPrevRight)
			{
				bComplexInsert = true;
			}
			iPrevRight = pCell->getRightAttach();
			for (UT_sint32 k = pCell->getLeftAttach(); k < pCell->getRightAttach(); k++)
			{
				vColInsert.push_back(k);
			}
			pCell = static_cast<fp_CellContainer*>(pCell->getNext());
		}
		if (iPrevRight != numCols)
		{
			bComplexInsert = true;
		}
	}
	else
	{
		// insert cells at the end of the table
		pf_Frag_Strux* endTableSDH = pTL->getEndStruxDocHandle();
		UT_return_val_if_fail(endTableSDH,false);
		posCell = m_pDoc->getStruxPosition(endTableSDH);
		for (UT_sint32 k = 0; k < numCols; k++)
		{
			vColInsert.push_back(k);
		}
	}

	//
	// Got all we need, now set things up to do the delete nicely
	//

	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();

	// Turn off list updates
	m_pDoc->disableListUpdates();
	m_pDoc->beginUserAtomicGlob();
	if (!isSelectionEmpty())
	{
		_clearSelection();
	}
	m_pDoc->setDontImmediatelyLayout(true);

	//
	// Now trigger a rebuild of the whole table by sending a changeStrux to the table strux
	// with property table-wait-index incremented by 1 so that it is set to a value different from 0.
	//
	PP_PropertyVector tableProps = {
		"table-wait-index", UT_std_string_sprintf("%d", pTL->getTableWaitIndex() + 1)
	};
	m_pDoc->changeStruxFmt(PTC_AddFmt, posTable, posTable, PP_NOPROPS, tableProps, PTX_SectionTable);

	//
	// Now insert rows.
	//

	PT_DocPosition posInsert = posCell + 2;

	UT_sint32 j = 0;
	for(j=0; j< numRowsForInsertion; j++)
	{
		std::vector<UT_sint32>::iterator it = vColInsert.begin();
		for(; it != vColInsert.end(); ++it)
		{
			bRes |= _insertCellAt(posCell, (*it), (*it)+1, prevTop, prevTop+1, 
								 pAP->getAttributes(), pAP->getProperties());
			UT_ASSERT(bRes);
			posCell += 3;
		}
		prevTop++;
	}
	//
	// OK! starting immediately after this insert loop through the table adding 1 to top and bottom
	//
	UT_sint32 iCurLeft,iCurRight,iCurTop,iCurBot;
	bRes = m_pDoc->getStruxOfTypeFromPosition(posCell-2,PTX_SectionCell,&cellSDH);
	pCL = static_cast<fl_CellLayout*>(m_pDoc->getNthFmtHandle(cellSDH,m_pLayout->getLID()));
	pCL = static_cast<fl_CellLayout*>(pCL->getNext());
    while(pCL)
	{
		iCurLeft = pCL->getLeftAttach();
		iCurRight = pCL->getRightAttach();
		iCurTop = pCL->getTopAttach() + numRowsForInsertion;
		iCurBot = pCL->getBottomAttach() + numRowsForInsertion;
		posCell = m_pDoc->getStruxPosition(pCL->getStruxDocHandle());
		bRes |= _changeCellAttach(posCell+1,iCurLeft,iCurRight,iCurTop,iCurBot);
		UT_ASSERT(bRes);
		pCL = static_cast<fl_CellLayout*>(pCL->getNext());
	}

	if (bComplexInsert)
	{
		// We also need to modify bot-Attach of the merged cells that interfere with the inserted rows
		pTab = static_cast <fp_TableContainer*>(pTL->getFirstContainer());
		std::vector<UT_sint32>::iterator it = vColInsert.begin();
		for (UT_sint32 k = 0; k < numCols;)
		{
			if (it != vColInsert.end() && k == (*it))
			{
				++k;
				++it;
				continue;
			}
			pCell = pTab->getCellAtRowColumn(iTopInsert,k);
			pCL = static_cast<fl_CellLayout*>(pCell->getSectionLayout());
			UT_ASSERT(pCL);
			posCell = pCL->getPosition(true);
			iCurLeft = pCL->getLeftAttach();
			iCurRight = pCL->getRightAttach();
			iCurTop = pCL->getTopAttach();
			iCurBot = pCL->getBottomAttach() + numRowsForInsertion;
			bRes |= _changeCellAttach(posCell+1,iCurLeft,iCurRight,iCurTop,iCurBot);
			UT_ASSERT(bRes);
			k = iCurRight;
		}
	}

	//
	// Now trigger a rebuild of the whole table by sending a changeStrux to the table strux
	// with the property table-wait-index decremented by 1 and removed if it is equal to 0.
	//
	if (pTL->getTableWaitIndex() == 1)
	{
		m_pDoc->changeStruxFmt(PTC_RemoveFmt, posTable, posTable, PP_NOPROPS, tableProps, PTX_SectionTable);
	}
	else
	{
		tableProps[1] = UT_std_string_sprintf("%d", pTL->getTableWaitIndex() - 1);
		m_pDoc->changeStruxFmt(PTC_AddFmt, posTable, posTable, PP_NOPROPS, tableProps, PTX_SectionTable);
	}

	//
	// OK finish everything off with the various parameters which allow the formatter to
	// be updated.
	//
	setPoint(posInsert);
	m_pDoc->setDontImmediatelyLayout(false);

	// Signal PieceTable Changes have finished
	_restorePieceTableState();
	_generalUpdate();
	m_pDoc->endUserAtomicGlob();

	// restore updates and clean up dirty lists
	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();
	_fixInsertionPointCoords();
	_ensureInsertionPointOnScreen();
	notifyListeners(AV_CHG_MOTION);
	return bRes;
}

/*!
 * Delete the column containing the position posCol
 */
bool FV_View::cmdDeleteCol(PT_DocPosition posCol)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	const pf_Frag_Strux* cellSDH, *tableSDH;
	PT_DocPosition posTable,posCell2;
	UT_sint32 iLeft,iRight,iTop,iBot;
	getCellParams(posCol, &iLeft, &iRight,&iTop,&iBot);

	bool bRes = m_pDoc->getStruxOfTypeFromPosition(posCol,PTX_SectionCell,&cellSDH);
	bRes = m_pDoc->getStruxOfTypeFromPosition(posCol,PTX_SectionTable,&tableSDH);
	UT_return_val_if_fail(bRes, false);

	posTable = m_pDoc->getStruxPosition(tableSDH) + 1;
	fl_TableLayout * pTL = static_cast<fl_TableLayout*>(m_pDoc->getNthFmtHandle(tableSDH,m_pLayout->getLID()));
	UT_return_val_if_fail(pTL,false);
//
// Now find the number of rows and columns inthis table. This is easiest to
// get from the table container
//
	fl_BlockLayout * pBL =	m_pLayout->findBlockAtPosition(posCol);
	fp_Run * pRun;
	UT_sint32 xPoint,yPoint,xPoint2,yPoint2,iPointHeight;
	bool bDirection;
	pRun = pBL->findPointCoords(posCol, false, xPoint,
							    yPoint, xPoint2, yPoint2,
							    iPointHeight, bDirection);

	UT_return_val_if_fail(pRun, false);

	fp_Line * pLine = pRun->getLine();
	UT_return_val_if_fail(pLine, false);

	fp_Container * pCon = pLine->getContainer();
	UT_return_val_if_fail(pCon, false);

	fp_TableContainer * pTab = static_cast<fp_TableContainer *>(pCon->getContainer());
	UT_return_val_if_fail(pTab, false);

	UT_sint32 numRows = pTab->getNumRows();
//
// If we delete the last column we're actually deleteing the table. So let's
// do it.
//
	if(pTab->getNumCols() ==1)
	{
		cmdDeleteTable(posCol);
		return true;
	}
//
// Got all we need, now set things up to do the delete nicely
//
	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();

	// Turn off list updates

	m_pDoc->disableListUpdates();
	m_pDoc->beginUserAtomicGlob();
	if (!isSelectionEmpty() && !m_FrameEdit.isActive())
	{
		m_pDoc->beginUserAtomicGlob();
		PP_AttrProp AttrProp_Before;
		_deleteSelection(&AttrProp_Before);
		m_pDoc->endUserAtomicGlob();
	}
	else if(m_FrameEdit.isActive())
	{
	       m_FrameEdit.setPointInside();
	}
	m_pDoc->setDontImmediatelyLayout(true);
	//
	// Now trigger a rebuild of the whole table by sending a changeStrux to the table strux
	// with property table-wait-index incremented by 1 so that it is set to a value different from 0.
	//
	PP_PropertyVector tableProps = {
		"table-wait-index",	UT_std_string_sprintf("%d", pTL->getTableWaitIndex() + 1)
	};
	m_pDoc->changeStruxFmt(PTC_AddFmt, posTable, posTable, PP_NOPROPS, tableProps, PTX_SectionTable);
//
// OK loop through all the rows in this column and delete the entries in the specified
// column if the cell spans just the width of the column..
//
	UT_sint32 i =0;
	for(i=0; i <numRows; i++)
	{
		PT_DocPosition posCell = findCellPosAt(posTable,i,iLeft);
		UT_sint32 Left,Right,Top,Bot;
		getCellParams(posCell+1,&Left,&Right,&Top,&Bot);
		UT_DEBUGMSG(("SEVIOR: Before delete left %d right %d top %d bot %d \n",Left,Right,Top,Bot));
		if((Right - Left) == 1)
		{
			_deleteCellAt(posTable,i, iLeft);
		}
	}
//
// OK now subtract one from all the column coordinates in the table with iLeft > iLeft
// do this by running through the linked list of SectionCell fragments in the piecetable
//
// We stop when the position of the endCell strux is just before the position of
// the endTable strux. So lets's get that now.
//
	const pf_Frag_Strux* endTableSDH;
	bRes = m_pDoc->getNextStruxOfType(tableSDH,PTX_EndTable,&endTableSDH);
	if(!bRes)
	{
		//
		// Disaster! the table structure in the piecetable is screwed.
		// we're totally stuffed now.
		UT_ASSERT(UT_SHOULD_NOT_HAPPEN);
	}
	PT_DocPosition posEndTable = m_pDoc->getStruxPosition(endTableSDH);
	PT_DocPosition posEndCell;
	bool bEnd = false;
	UT_sint32 iCurLeft,iCurRight,iCurTop,iCurBot,iNewLeft,iNewRight;
	cellSDH = tableSDH;
    while(!bEnd)
	{
		bRes = m_pDoc->getNextStruxOfType(cellSDH,PTX_SectionCell,&cellSDH);
		if(!bRes)
		{
			bEnd = true;
			break;
		}
		posCell2 =  m_pDoc->getStruxPosition(cellSDH);
		getCellParams(posCell2+1, &iCurLeft, &iCurRight,&iCurTop,&iCurBot);
		UT_DEBUGMSG(("SEVIOR: Looking at cell left %d right %d top %d bot %d \n",iCurLeft,iCurRight,iCurTop,iCurBot));
		bool bChange = false;
		iNewLeft = iCurLeft;
		iNewRight = iCurRight;
		if(iCurLeft > iLeft)
		{
			bChange = true;
			iNewLeft--;
		}
		if(iCurRight > iLeft)
		{
			bChange = true;
			iNewRight--;
		}
		if(bChange)
		{
			UT_DEBUGMSG(("SEVIOR: changing cell to left %d right %d top %d bot %d \n",iNewLeft,iNewRight,iCurTop,iCurBot));
			PP_PropertyVector props = {
				"left-attach", UT_std_string_sprintf("%d", iNewLeft),
				"right-attach",	UT_std_string_sprintf("%d", iNewRight),
				"top-attach", UT_std_string_sprintf("%d", iCurTop),
				"bot-attach", UT_std_string_sprintf("%d",iCurBot)
			};
			bRes = m_pDoc->changeStruxFmt(PTC_AddFmt, posCell2 + 1, posCell2 + 1, PP_NOPROPS, props, PTX_SectionCell);
		}
		const pf_Frag_Strux* endCellStrux = m_pDoc->getEndCellStruxFromCellStrux(cellSDH);
		posEndCell =  m_pDoc->getStruxPosition(endCellStrux);
		if(posEndCell+1 >= posEndTable)
		{
			bEnd = true;
		}
	}
	//
	// Now trigger a rebuild of the whole table by sending a changeStrux to the table strux
	// with the property table-wait-index decremented by 1 and removed if it is equal to 0.
	//
	if (pTL->getTableWaitIndex() == 1)
	{
		m_pDoc->changeStruxFmt(PTC_RemoveFmt, posTable, posTable, PP_NOPROPS, tableProps, PTX_SectionTable);
	}
	else
	{
		tableProps[1] = UT_std_string_sprintf("%d", pTL->getTableWaitIndex() - 1);
		m_pDoc->changeStruxFmt(PTC_AddFmt, posTable, posTable, PP_NOPROPS, tableProps, PTX_SectionTable);
	}
//
// OK finish everything off with the various parameters which allow the formatter to
// be updated.
//
	m_pDoc->setDontImmediatelyLayout(false);

	// Signal PieceTable Changes have finished
	_restorePieceTableState();
	_generalUpdate();
	m_pDoc->endUserAtomicGlob();


	// restore updates and clean up dirty lists
	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();
	_fixInsertionPointCoords();

	_ensureInsertionPointOnScreen();
    notifyListeners(AV_CHG_MOTION);
	return true;
}


/*!
 * Delete the table containing the position posRow
 */
bool FV_View::cmdDeleteTable(PT_DocPosition posTable, bool bDontNotify)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	const pf_Frag_Strux* tableSDH;
	PT_DocPosition posStartTable,posEndTable;
	bool bRes = m_pDoc->getStruxOfTypeFromPosition(posTable,PTX_SectionTable,&tableSDH);
	if(!bRes)
	{
		return false;
	}
	posStartTable = m_pDoc->getStruxPosition(tableSDH);
	const pf_Frag_Strux* endTableStrux = m_pDoc->getEndTableStruxFromTableStrux(tableSDH);
	posEndTable = m_pDoc->getStruxPosition(endTableStrux) + 1;
//
// Got all we need, now set things up to do the delete nicely
//
	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();

	// Turn off list updates

	m_pDoc->disableListUpdates();
	m_pDoc->beginUserAtomicGlob();
	if (!isSelectionEmpty())
	{
		_clearSelection();
		_resetSelection();
	}
	m_pDoc->setDontImmediatelyLayout(true);
//
// OK do the delete
//
	UT_uint32 iRealDeleteCount;
	//	if(m_pDoc->isFrameAtPos(posStartTable-1))
	//   posStartTable--;
	m_pDoc->deleteSpan( posStartTable, posEndTable, nullptr,iRealDeleteCount,true);
//
// OK finish everything off with the various parameters which allow the formatter to
// be updated.
//
	m_pDoc->setDontImmediatelyLayout(false);

	// Signal PieceTable Changes have finished
	_restorePieceTableState();
	_generalUpdate();
	m_pDoc->endUserAtomicGlob();

	// restore updates and clean up dirty lists
	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();
	setPoint(getPoint());
	//
	// This method could be called from text to tablein which case
	// we don't want to do this.
	//
	if(!bDontNotify)
	{
	     notifyListeners(AV_CHG_ALL);
	     _fixInsertionPointCoords();
	     _ensureInsertionPointOnScreen();
	}
	return true;
}

/*!
 * Delete the row containing the position posRow
 */
bool FV_View::cmdDeleteRow(PT_DocPosition posRow)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	const pf_Frag_Strux *tableSDH;
	PT_DocPosition posTable,posCell2;
	UT_sint32 iLeft,iRight,iTop,iBot;
	getCellParams(posRow, &iLeft, &iRight,&iTop,&iBot);

	const pf_Frag_Strux* cellSDH;
	bool bRes = m_pDoc->getStruxOfTypeFromPosition(posRow,PTX_SectionCell,&cellSDH);
	bRes = m_pDoc->getStruxOfTypeFromPosition(posRow,PTX_SectionTable,&tableSDH);
	UT_return_val_if_fail(bRes, false);

	posTable = m_pDoc->getStruxPosition(tableSDH) + 1;
	fl_TableLayout * pTL = static_cast<fl_TableLayout*>(m_pDoc->getNthFmtHandle(tableSDH,m_pLayout->getLID()));
	UT_return_val_if_fail(pTL,false);
//
// Now find the number of rows and columns inthis table. This is easiest to
// get from the table container
//
	fl_TableLayout * pTabL = getTableAtPos(posRow);
	if(pTabL == nullptr)
	{
	    pTabL = getTableAtPos(posRow+1);
	    if(pTabL == nullptr)
	    {
		pTabL = getTableAtPos(posRow+2);
		UT_return_val_if_fail(pTabL, false);
	    }
	}
	fp_TableContainer * pTab = static_cast<fp_TableContainer *>(pTabL->getFirstContainer());
	UT_return_val_if_fail(pTab, false);
	UT_sint32 numCols = pTab->getNumCols();
//
// If we delete the last row we're actually deleting the table, so do that 
// instead.
//
	UT_sint32 nRows = getNumRowsInSelection();
	if(pTab->getNumRows() == 1 || (nRows == pTab->getNumRows()))
	{
		cmdDeleteTable(posRow);
		return true;
	}
//
// Got all we need, now set things up to do the delete nicely
//
	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();

	// Turn off list updates

	m_pDoc->disableListUpdates();
	m_pDoc->beginUserAtomicGlob();
	UT_sint32 numRows = getNumRowsInSelection();
	if (!isSelectionEmpty() && !m_FrameEdit.isActive())
	{
		m_pDoc->beginUserAtomicGlob();
		PP_AttrProp AttrProp_Before;
		_deleteSelection(&AttrProp_Before);
		m_pDoc->endUserAtomicGlob();
	}
	else if(m_FrameEdit.isActive())
	{
	       m_FrameEdit.setPointInside();
	}
	m_pDoc->setDontImmediatelyLayout(true);
	//
	// Now trigger a rebuild of the whole table by sending a changeStrux to the table strux
	// with property table-wait-index incremented by 1 so that it is set to a value different from 0.
	//
	PP_PropertyVector tableProps = {
		"table-wait-index", UT_std_string_sprintf("%d", pTL->getTableWaitIndex() + 1)
	};
	m_pDoc->changeStruxFmt(PTC_AddFmt, posTable, posTable, PP_NOPROPS, tableProps, PTX_SectionTable);
//
// OK loop through all the rows in this column and delete the entries in the specified
// column if the cell spans just the width of the column..
//
	UT_sint32 i =0;
	UT_sint32 j = 0;
	for(j=numRows-1; j>=0; j--)
	{
		for(i=numCols-1; i >=0; i--)
		{
			PT_DocPosition posCell = findCellPosAt(posTable,iTop+j,i);
			UT_sint32 Left,Right,Top,Bot;
			getCellParams(posCell+1,&Left,&Right,&Top,&Bot);
			UT_DEBUGMSG(("SEVIOR: Before delete left %d right %d top %d bot %d \n",Left,Right,Top,Bot));
			if((Bot - Top) == 1)
			{
				_deleteCellAt(posTable,iTop+j, i);
			}
		}
	}
//
// OK now subtract numRows from all the row coordinates in the table with iTop,iBot > iTop
// do this by running through the linked list of SectionCell fragments in the piecetable
//
// We stop when the position of the endCell strux is just before the position of
// the endTable strux. So lets's get that now.
//
	const pf_Frag_Strux* endTableStrux = m_pDoc->getEndTableStruxFromTableStrux(tableSDH);
	if (!bRes || (endTableStrux == nullptr))
	{
		//
		// Disaster! the table structure in the piecetable is screwed.
		// we're totally stuffed now.
		UT_ASSERT(UT_SHOULD_NOT_HAPPEN);
		m_pDoc->setDontImmediatelyLayout(false);
	
		// Signal PieceTable Changes have finished
		_restorePieceTableState();
		m_pDoc->endUserAtomicGlob();
		return false;
	}
	PT_DocPosition posEndTable = m_pDoc->getStruxPosition(endTableStrux);
	PT_DocPosition posEndCell;
	bool bEnd = false;
	UT_sint32 iCurLeft,iCurRight,iCurTop,iCurBot,iNewTop,iNewBot;
	cellSDH = tableSDH;
    while(!bEnd)
	{
		bRes = m_pDoc->getNextStruxOfType(cellSDH,PTX_SectionCell,&cellSDH);
		if(!bRes)
		{
			bEnd = true;
			break;
		}
		posCell2 =  m_pDoc->getStruxPosition(cellSDH);
		getCellParams(posCell2+1, &iCurLeft, &iCurRight,&iCurTop,&iCurBot);
		UT_DEBUGMSG(("SEVIOR: Looking at cell left %d right %d top %d bot %d \n",iCurLeft,iCurRight,iCurTop,iCurBot));
		bool bChange = false;
		iNewTop = iCurTop;
		iNewBot = iCurBot;
		if(iCurTop > iTop)
		{
			bChange = true;
			iNewTop -= numRows;
		}
		if(iCurBot > iTop)
		{
			bChange = true;
			iNewBot -= numRows;
		}
		if(bChange)
		{
			UT_DEBUGMSG(("SEVIOR: changing cell to left %d right %d top %d bot %d \n",iCurLeft,iCurRight,iNewTop,iNewBot));
			PP_PropertyVector props = {
				"left-attach", UT_std_string_sprintf("%d", iCurLeft),
				"right-attach", UT_std_string_sprintf("%d", iCurRight),
				"top-attach", UT_std_string_sprintf("%d", iNewTop),
				"bot-attach", UT_std_string_sprintf("%d", iNewBot),
			};
			bRes = m_pDoc->changeStruxFmt(PTC_AddFmt, posCell2 + 1, posCell2 + 1, PP_NOPROPS, props, PTX_SectionCell);
		}
		const pf_Frag_Strux* endCellStrux = m_pDoc->getEndCellStruxFromCellStrux(cellSDH);
		posEndCell =  m_pDoc->getStruxPosition(endCellStrux);
		if(posEndCell+1 >= posEndTable)
		{
			bEnd = true;
		}
	}
	//
	// Now trigger a rebuild of the whole table by sending a changeStrux to the table strux
	// with the property table-wait-index decremented by 1 and removed if it is equal to 0.
	//
	if (pTL->getTableWaitIndex() == 1)
	{
		m_pDoc->changeStruxFmt(PTC_RemoveFmt, posTable, posTable, PP_NOPROPS, tableProps, PTX_SectionTable);
	}
	else
	{
		tableProps[1] =	UT_std_string_sprintf("%d", pTL->getTableWaitIndex() - 1);
		m_pDoc->changeStruxFmt(PTC_AddFmt, posTable, posTable, PP_NOPROPS, tableProps, PTX_SectionTable);
	}
//
// OK finish everything off with the various parameters which allow the formatter to
// be updated.
//
	m_pDoc->setDontImmediatelyLayout(false);

	// Signal PieceTable Changes have finished
	_restorePieceTableState();
	_generalUpdate();
	m_pDoc->endUserAtomicGlob();


	// restore updates and clean up dirty lists
	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();
	_fixInsertionPointCoords();

	_ensureInsertionPointOnScreen();
    notifyListeners(AV_CHG_MOTION);
	return true;
}


/*!
 * Delete the cell at the specified position
 */
bool FV_View::cmdDeleteCell(PT_DocPosition /*cellPos*/ )
{
#if 1
  UT_ASSERT(UT_NOT_IMPLEMENTED);
  return true ;
#else
	pf_Frag_Strux* cellSDH;
	const char * pszLeftAttach =nullptr;
	const char * pszTopAttach = nullptr;
	UT_sint32 iLeft =-999;
	UT_sint32 iTop = -999;
	bool bRes = m_pDoc->getStruxOfTypeFromPosition(cellPos,PTX_SectionCell,&cellSDH);
	if(!bRes)
	{
		return false;
	}
	m_pDoc->getPropertyFromStrux(cellSDH,"left-attach",&pszLeftAttach);
	m_pDoc->getPropertyFromStrux(cellSDH,"top-attach",&pszTopAttach);
	if(pszLeftAttach && *pszLeftAttach)
	{
		iLeft = atoi(pszLeftAttach);
	}
	if(pszTopAttach && *pszTopAttach)
	{
		iTop = atoi(pszTopAttach);
	}
//
// Got all we need, now set things up to do the delete nicely
//
	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();

	// Turn off list updates

	m_pDoc->disableListUpdates();
	m_pDoc->beginUserAtomicGlob();
	if (!isSelectionEmpty() && !m_FrameEdit.isActive())
	{
		m_pDoc->beginUserAtomicGlob();
		PP_AttrProp AttrProp_Before;
		_deleteSelection(&AttrProp_Before);
		m_pDoc->endUserAtomicGlob();
	}
	else if(m_FrameEdit.isActive())
	{
	       m_FrameEdit.setPointInside();
	}
	m_pDoc->setDontImmediatelyLayout(true);
//
// delete the cell.
//
	_deleteCellAt(cellPos,iTop, iLeft);
//
// OK do all the piecetable finished changing business
//
	m_pDoc->setDontImmediatelyLayout(false);

	// Signal PieceTable Changes have finished
	_restorePieceTableState();
	_generalUpdate();
	m_pDoc->endUserAtomicGlob();


	// restore updates and clean up dirty lists
	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();
	_fixInsertionPointCoords();

	_ensureInsertionPointOnScreen();
    notifyListeners(AV_CHG_MOTION);
	return true;
#endif
}


/*!
 * Insert a table of the  number of rows and columns given.
 */
UT_Error FV_View::cmdInsertTable(UT_sint32 numRows, UT_sint32 numCols, const PP_PropertyVector & pPropsArray)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	// TODO -- why does this function return UT_Error? If bool is
	// sufficient, it should return bool, and if not, than the
	// UT_Error & bool operations below are probably not safe
	UT_Error e = UT_OK;
	if(numRows == 0 || numCols==0)
	{
		return 0; 
	}
	if(isInTable(getPoint()-1) && isInTable() && isHdrFtrEdit())
	{
		return 0;
	}
	if(isInTable(getPoint()) && !isSelectionEmpty() && isHdrFtrEdit())
	{
		return 0;
	}
#if BENCHLAYOUT
	printf("Doing Insert Table \n");
	timespec t1;
	clock_gettime(CLOCK_REALTIME, &t1);
#endif


//
// Do all the stuff we need to make this go smoothly and to undo in a single step.
//
	// Signal PieceTable Changes
	_saveAndNotifyPieceTableChange();

	// Turn off list updates

	m_pDoc->disableListUpdates();
	m_pDoc->beginUserAtomicGlob();
	if (!isSelectionEmpty() && !m_FrameEdit.isActive())
	{
		m_pDoc->setDontImmediatelyLayout(true);
		m_pDoc->beginUserAtomicGlob();
		PP_AttrProp AttrProp_Before;
		_deleteSelection(&AttrProp_Before);
		m_pDoc->endUserAtomicGlob();
	}
	else if(m_FrameEdit.isActive())
	{
	       m_FrameEdit.setPointInside();
	}
	else
	{
		m_pDoc->setDontImmediatelyLayout(true);
	}
	if(getHyperLinkRun(getPoint()) != nullptr)
	{

	// Signal PieceTable Changes have finished
	// restore updates and clean up dirty lists
		m_pDoc->enableListUpdates();
		m_pDoc->updateDirtyLists();
		_restorePieceTableState();
		return 0;
	}
//
// Handle corner case of point at endTOC
//
	if(m_pDoc->isTOCAtPos(getPoint()-1))
	{
	 		setPoint(getPoint()-1);
	}
//
// insert a block to terminate the text before this.
//
	PT_DocPosition pointBreak = getPoint();
	PT_DocPosition pointTable = 0;
	//
	// Don't do this if there is a block at pointBreak already.
	//
	bool bInsert = false;
	if((!m_pDoc->isBlockAtPos(getPoint()) && !m_pDoc->isTableAtPos(getPoint()) && !(m_pDoc->isEndFrameAtPos(getPoint()) && m_pDoc->isBlockAtPos(getPoint()-1) )) || m_pDoc->isTOCAtPos(getPoint()-2) )
	{
	         e = m_pDoc->insertStrux(getPoint(),PTX_Block);
		 bInsert = true;
	}
	bool bPointBreak = false;
	if(!bInsert && !m_pDoc->isTableAtPos(getPoint()) && !m_pDoc->isEndFootnoteAtPos(getPoint()-2) && !m_pDoc->isEndFootnoteAtPos(getPoint()-1) && !m_pDoc->isBlockAtPos(getPoint()))
	{
	         pointBreak--;
		 bPointBreak = true;
	}
	if(!bPointBreak && m_pDoc->isBlockAtPos(getPoint()))
	{
	         PT_DocPosition posEnd = 0;
		 getEditableBounds(true,posEnd);
		 if(posEnd == getPoint())
		 {
		         pointBreak--;
			 bPointBreak = true;
		 }
		 else if(m_pDoc->isSectionAtPos(getPoint()-1) || m_pDoc->isEndTableAtPos(getPoint()-1) || m_pDoc->isEndFrameAtPos(getPoint() - 1))
		 {
		         pointBreak--;
			 bPointBreak = true;
		 }
		 else if(m_pDoc->isSectionAtPos(getPoint()-2))
		 {
		         pointBreak--;
			 bPointBreak = true;
		 }
		 if(m_pDoc->isEndFootnoteAtPos(pointBreak))
		 {
		         pointBreak++;
			 bPointBreak = false;
		 }
		 if(bPointBreak && !m_pDoc->isBlockAtPos(pointBreak))
		 {
		         pointBreak++;
			 bPointBreak = false;
		 }

	}
//
// Insert the table strux at the same spot. This will make the table link correctly in the
// middle of the broken text.
//
// Handle special case of not putting a table immediately after a section break
//
	const pf_Frag_Strux* secSDH = nullptr;
	UT_DebugOnly<bool> bres = m_pDoc->getStruxOfTypeFromPosition(pointBreak-1,PTX_Section,&secSDH);
#if DEBUG
	UT_ASSERT(bres);
	PT_DocPosition secPos2 = m_pDoc->getStruxPosition(secSDH);
	UT_DEBUGMSG(("SEVIOR: SecPos %d pointBreak %d \n",secPos2,pointBreak));
#endif
	secSDH = nullptr;
	bres = m_pDoc->getStruxOfTypeFromPosition(pointBreak,PTX_SectionCell,&secSDH);
#if DEBUG
	if(secSDH != nullptr)
	{
		PT_DocPosition secPos = m_pDoc->getStruxPosition(secSDH);
		UT_DEBUGMSG(("SEVIOR: Cell Pos %d pointBreak %d \n",secPos,pointBreak));	
	}
#endif
//
// Handle special case of not putting a table immediately after an end text box 
//
	if(m_pDoc->isEndFrameAtPos(pointBreak-1))
	{
		pointBreak--;
	}
	//
	// Handle special case of not putting a table in a TOC
	//
	if(m_pDoc->isTOCAtPos(pointBreak-1))
	{
		pointBreak++;
	}

	setPoint(pointBreak);
	// Get the current attributes and properties. The user likely does not want the block properties as
	// the margins and indents might not be right for a much narrower container (the cell).
	// This is a ugly hack. We will only copy 2 fonts properties, font-family and font-size.
	PP_PropertyVector props_in;
	const char* normalStyleName = "Normal";
	PP_PropertyVector attrsBlock = {
		"style", normalStyleName
	};
	const gchar * propFamily = "font-family";
	const gchar * propSize = "font-size";
	std::string szFamily;
	std::string szSize;
	const gchar * szNormalFamily = nullptr;
	const gchar * szNormalSize = nullptr;
	getCharFormat(props_in);
	if (!props_in.empty())
	{
		szFamily = PP_getAttribute(propFamily, props_in);
		szSize = PP_getAttribute(propSize, props_in);
	}
	m_pDoc->getStyleProperty(normalStyleName, propFamily, szNormalFamily);
	m_pDoc->getStyleProperty(normalStyleName, propSize, szNormalSize);

	bool bFamily = (!szFamily.empty() && (!szNormalFamily || szFamily != szNormalFamily));
	bool bSize = (!szSize.empty() && (!szNormalSize || szSize != szNormalSize));
	PP_PropertyVector propsBlock;
	if (bFamily)
	{
		propsBlock.push_back(propFamily);
		propsBlock.push_back(szFamily);
	}
	if (bSize)
	{
		propsBlock.push_back(propSize);
		propsBlock.push_back(szSize);
	}

	e |= static_cast<UT_sint32>(m_pDoc->insertStrux(getPoint(), PTX_SectionTable, PP_NOPROPS, pPropsArray));
//
// stuff for cell insertion.
//
	UT_sint32 i,j;
	PP_PropertyVector props = {
		"top-attach", "",
		"bot-attach", "",
		"left-attach", "",
		"right-attach", ""
	};
	for(i = 0; i < numRows; i++)
	{
		props[1] = UT_std_string_sprintf("%d", i);
		props[3] = UT_std_string_sprintf("%d", i + 1);
		for(j = 0; j < numCols; j++)
		{
			props[5] = UT_std_string_sprintf("%d", j);
			props[7] = UT_std_string_sprintf("%d", j + 1);
			e |= static_cast<UT_sint32>(m_pDoc->insertStrux(getPoint(), PTX_SectionCell, PP_NOPROPS, props));
			pointBreak = getPoint();
			e |= static_cast<UT_sint32>(m_pDoc->insertStrux(getPoint(), PTX_Block, attrsBlock, propsBlock));
			UT_DEBUGMSG(("SEVIOR: 4  cur point %d \n",getPoint()));
			if(getPoint() == pointBreak)
			{
				setPoint(pointBreak+1);
			}
			if(i == 0 && j==0)
			{
				pointTable = getPoint();
			}
			e |= static_cast<UT_sint32>(m_pDoc->insertStrux(getPoint(),PTX_EndCell));
		}
	}
	m_pDoc->setDontImmediatelyLayout(false);

#if BENCHLAYOUT
	timespec t2;
	clock_gettime(CLOCK_REALTIME, &t2);	
	double millidiff = (t2.tv_sec-t1.tv_sec)*1e3 + (t2.tv_nsec-t1.tv_nsec)/1e6;
	printf("Insert TIME: %lf milliseconds\n", millidiff);  
#endif
	e |= static_cast<UT_sint32>(m_pDoc->insertStrux(getPoint(),PTX_EndTable));

	// restore updates and clean up dirty lists
	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();

	// Signal PieceTable Changes have finished
	_restorePieceTableState();
	_generalUpdate();

	m_pDoc->endUserAtomicGlob();
	setPoint(pointTable);
	_makePointLegal();
	_fixInsertionPointCoords();
	focusChange(AV_FOCUS_HERE);
	_fixInsertionPointCoords();
	_ensureInsertionPointOnScreen();
	AV_View::notifyListeners (AV_CHG_ALL);
	return e;
}

/*!
 * Markdown-style table autoformat. If the block ending at the
 * insertion point consists solely of a "+---...---+" pattern (at
 * least two '+' separators with a non-empty dash run between each
 * pair), replace it with a single-row table whose columns are
 * proportional to the dash-run widths.  Called from
 * insertParagraphBreak() while a user atomic glob and disabled list
 * updates are already in effect.
 */
bool FV_View::_autoFormatTableOnEnter(void)
{
	if (!isSelectionEmpty() || m_FrameEdit.isActive() ||
		isHdrFtrEdit() || isInTable(getPoint()) || isInTable(getPoint()-1))
	{
		return false;
	}
	fl_BlockLayout * pBlock = getCurrentBlock();
	UT_return_val_if_fail(pBlock, false);
	PT_DocPosition posBlock = pBlock->getPosition(true);
	UT_GrowBuf buf;
	if (!pBlock->getBlockBuf(&buf))
	{
		return false;
	}
	UT_uint32 len = buf.getLength();
	if (len < 4 || len > 512)
	{
		return false;
	}
	// the pattern only triggers when the caret is at end-of-line:
	// posBlock is the block's strux, text occupies posBlock+1 .. +len
	if (getPoint() != posBlock + len + 1)
	{
		return false;
	}
	const UT_UCS4Char * pText =
		reinterpret_cast<const UT_UCS4Char *>(buf.getPointer(0));
	UT_return_val_if_fail(pText, false);
	if (pText[0] != '+' || pText[len-1] != '+')
	{
		return false;
	}

	std::vector<UT_uint32> vecDashes;
	UT_uint32 run = 0;
	for (UT_uint32 i = 1; i < len; i++)
	{
		if (pText[i] == '-')
		{
			run++;
		}
		else if (pText[i] == '+')
		{
			if (run == 0)
			{
				return false;
			}
			vecDashes.push_back(run);
			run = 0;
		}
		else
		{
			return false;
		}
	}
	UT_uint32 nCols = static_cast<UT_uint32>(vecDashes.size());
	if (nCols == 0 || nCols > 64)
	{
		return false;
	}

	// column widths proportional to the dash-run widths, spanning the
	// text column
	fl_DocSectionLayout * pDSL = pBlock->getDocSectionLayout();
	double dTotalIn = 6.0;
	if (pDSL)
	{
		UT_sint32 iAvail = pDSL->getActualColumnWidth();
		if (iAvail > 0)
		{
			dTotalIn = static_cast<double>(iAvail) / UT_LAYOUT_RESOLUTION;
		}
	}
	UT_uint32 iSum = 0;
	for (UT_uint32 i = 0; i < nCols; i++)
	{
		iSum += vecDashes[i];
	}
	if (iSum == 0)
	{
		return false;
	}

	std::string sColProps;
	UT_LocaleTransactor t(LC_NUMERIC, "C");
	double dUsed = 0.0;
	for (UT_uint32 i = 0; i < nCols; i++)
	{
		double dW = (i + 1 == nCols) ? dTotalIn - dUsed
			: dTotalIn * vecDashes[i] / iSum;
		dW = UT_MAX(dW, 0.3);
		dUsed += dW;
		sColProps += UT_std_string_sprintf("%.2fin/", dW);
	}

	// replace the pattern line with the table: delete the text, then
	// insert at the first character position of the now-empty block
	setPoint(posBlock + len + 1);
	cmdCharDelete(false, len);
	setPoint(posBlock + 1);
	const PP_PropertyVector props = {
		"table-column-props", sColProps,
	};
	cmdInsertTable(1, nCols, props);
	return true;
}

/*!
 * Word-style "=rand(p,s)" / "=lorem(p,s)" sample-text expansion. If the
 * block ending at the insertion point consists solely of one of those
 * commands — "=rand()" / "=lorem()" with optional paragraph and
 * sentence counts — replace it with that many sample paragraphs,
 * consume the Enter and leave the caret in a following empty
 * paragraph. Counts accept 1-200; an invalid or out-of-range count
 * reverts both to the bare-formula default of 5 paragraphs of 3
 * sentences (#1067). Called from
 * insertParagraphBreak() while a user atomic glob and disabled list
 * updates are already in effect.
 */
bool FV_View::_expandSampleTextOnEnter(void)
{
	if (!isSelectionEmpty() || m_FrameEdit.isActive())
	{
		return false;
	}
	fl_BlockLayout * pBlock = getCurrentBlock();
	UT_return_val_if_fail(pBlock, false);
	PT_DocPosition posBlock = pBlock->getPosition(true);
	UT_GrowBuf buf;
	if (!pBlock->getBlockBuf(&buf))
	{
		return false;
	}
	UT_uint32 len = buf.getLength();
	if (len < 7 || len > 64)   /* shortest command is "=rand()" */
	{
		return false;
	}
	// the command only triggers with the caret at end-of-line
	if (getPoint() != posBlock + len + 1)
	{
		return false;
	}
	const UT_UCS4Char * pText =
		reinterpret_cast<const UT_UCS4Char *>(buf.getPointer(0));
	UT_return_val_if_fail(pText, false);
	if (pText[0] != '=')
	{
		return false;
	}

	auto lower = [](UT_UCS4Char c) -> UT_UCS4Char {
		return (c >= 'A' && c <= 'Z') ? c + ('a' - 'A') : c;
	};
	auto keyword = [&](const char * word) -> bool {
		for (UT_uint32 k = 0; word[k]; ++k)
		{
			if (pText[1 + k] != static_cast<UT_UCS4Char>(word[k]) &&
				lower(pText[1 + k]) != static_cast<UT_UCS4Char>(word[k]))
			{
				return false;
			}
		}
		return true;
	};
	bool bLorem;
	UT_uint32 i;
	if (len >= 6 && keyword("rand"))
	{
		bLorem = false;
		i = 5;
	}
	else if (len >= 7 && keyword("lorem"))
	{
		bLorem = true;
		i = 6;
	}
	else
	{
		return false;
	}
	auto isWs = [](UT_UCS4Char c) { return c == ' ' || c == UCS_TAB; };
	auto isDigit = [](UT_UCS4Char c) { return c >= '0' && c <= '9'; };
	auto skipWs = [&]() { while (i < len && isWs(pText[i])) i++; };
	bool bDigits = false;
	auto readNum = [&]() -> UT_uint32 {
		UT_uint32 n = 0;
		bDigits = false;
		while (i < len && isDigit(pText[i]))
		{
			n = UT_MIN(n * 10 + (pText[i] - '0'), 999u);
			bDigits = true;
			i++;
		}
		return n;
	};
	skipWs();
	if (i >= len || pText[i] != '(')
	{
		return false;
	}
	i++;
	skipWs();
	UT_uint32 iParas = readNum();
	bool bHaveParas = bDigits;
	skipWs();
	UT_uint32 iSents = 0;
	bool bHaveSents = false;
	if (i < len && pText[i] == ',')
	{
		i++;
		skipWs();
		iSents = readNum();
		bHaveSents = bDigits;
		skipWs();
	}
	if (i >= len || pText[i] != ')')
	{
		return false;
	}
	i++;
	skipWs();
	if (i != len)
	{
		return false;
	}
	/* Word parity (#1067): counts accept 1-200 each; either parameter
	 * invalid or outside the range reverts BOTH to the bare-formula
	 * default of five paragraphs of three sentences */
	{
		const bool bParasBad = (bHaveParas && (iParas < 1 || iParas > 200));
		const bool bSentsBad = (bHaveSents && (iSents < 1 || iSents > 200));
		if (bParasBad || bSentsBad)
		{
			iParas = 5;
			iSents = 3;
		}
		else
		{
			if (!bHaveParas)
				iParas = 5;
			if (!bHaveSents)
				iSents = 3;
		}
	}

	static const char * const s_szRandSentence =
		"The quick brown fox jumps over the lazy dog.";
	static const char * const s_szLoremSentences[] = {
		"Lorem ipsum dolor sit amet, consectetur adipiscing elit.",
		"Sed do eiusmod tempor incididunt ut labore et dolore magna aliqua.",
		"Ut enim ad minim veniam, quis nostrud exercitation ullamco "
			"laboris nisi ut aliquip ex ea commodo consequat.",
		"Duis aute irure dolor in reprehenderit in voluptate velit "
			"esse cillum dolore eu fugiat nulla pariatur.",
		"Excepteur sint occaecat cupidatat non proident, sunt in culpa "
			"qui officia deserunt mollit anim id est laborum."
	};

	// replace the command text with the generated paragraphs, split by
	// real block struxes so every undo step/formatting rule sees
	// ordinary paragraphs
	setPoint(posBlock + len + 1);
	cmdCharDelete(false, len);
	setPoint(posBlock + 1);
	for (UT_uint32 p = 0; p < iParas; ++p)
	{
		std::string sPara;
		for (UT_uint32 s = 0; s < iSents; ++s)
		{
			if (s)
			{
				sPara += ' ';
			}
			sPara += bLorem
				? s_szLoremSentences[(p + s) %
					G_N_ELEMENTS(s_szLoremSentences)]
				: s_szRandSentence;
		}
		cmdCharInsert(sPara, true);
		if (p + 1 < iParas)
		{
			PT_DocPosition pos = getPoint();
			m_pDoc->insertStrux(pos, PTX_Block);
			setPoint(pos + 1);
		}
	}
	/* the Enter the formula consumed still opens a paragraph: the
	 * caret goes on in a following empty one (#1067) */
	{
		PT_DocPosition pos = getPoint();
		m_pDoc->insertStrux(pos, PTX_Block);
		setPoint(pos + 1);
	}
	return true;
}

bool
FV_View::cmdCharInsert(const std::string& s, bool bForce)
{
	UT_UCS4String t( s );
	return cmdCharInsert( t.ucs4_str(), static_cast<UT_uint32>(t.length()), bForce );
}


bool FV_View::cmdCharInsert(const UT_UCS4Char * text, UT_uint32 count, bool bForce)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	/* the piece table refuses silently while the document is
	 * protected — say so once in the status bar instead of letting
	 * keystrokes vanish */
	if (m_pDoc->isEditingLocked())
	{
		XAP_Frame * pFrame =
			static_cast<XAP_Frame *>(getParentData());
		if (pFrame && m_pDoc->isProtectionEnforced())
		{
			std::string s;
			XAP_App::getApp()->getStringSet()->getValueUTF8(
				AP_STRING_ID_MSG_ProtectedDoc, s);
			pFrame->setStatusMessage(s);
		}
		return false;
	}

	//
	// Look if we should insert a pargraph before the table
	//
	if(m_bInsertAtTablePending && (count==1) && (text[0] != UCS_FF) && (text[0] != UCS_VTAB))
	{
		m_pDoc->beginUserAtomicGlob();

		// Prevent access to Piecetable for things like spellchecks until
		// paragraphs have stablized
		//
		_saveAndNotifyPieceTableChange();
		m_pDoc->disableListUpdates();
		PT_DocPosition pos = m_iPosAtTable;
		m_pDoc->insertStrux( m_iPosAtTable,PTX_Block);
		m_bInsertAtTablePending = false;

		// Signal piceTable is stable again
		_restorePieceTableState();

		// Signal piceTable is stable again
		// Signal PieceTable Changes have finished
		_generalUpdate();
		// restore updates and clean up dirty lists
		m_pDoc->enableListUpdates();
		m_pDoc->updateDirtyLists();
		setPoint(pos+1);
		m_iPosAtTable = 0;
		_generalUpdate();
		bool res = _charInsert(text, count, bForce);
		m_pDoc->endUserAtomicGlob();
		return res;
	}

	// the code below inserts a direction marker before a space if the automatic insertion of such
	// markers is indicated by user's preferences and if the current keyboard language direction is
	// inconsistent with the dominant direction of the paragraph (this makes phone numbers and similar
	// to work in rtl languages more intuitively)

	// we only do this for space ... (certain other chars can be handled in ap_EditMethods.cpp
	// because they do not need knowledge of block direction)
	fl_BlockLayout * pBlock = nullptr;
	if(count == 1 && text[0] == UCS_SPACE)
	{
		bool bLang = false, bMarker = false;

		XAP_App::getApp()->getPrefsValueBool(XAP_PREF_KEY_ChangeLanguageWithKeyboard, bLang);

		const UT_LangRecord * pLR = nullptr;
	
		if(bLang)
		{
			pLR = XAP_App::getApp()->getKbdLanguage();

			XAP_App::getApp()->getPrefsValueBool(XAP_PREF_KEY_DirMarkerAfterClosingParenthesis, bMarker);
		}

		if(bMarker && pLR)
		{
			pBlock = m_pLayout->findBlockAtPosition(getPoint());

			if(!pBlock)
				return _charInsert(text, count, bForce);

			{
				UT_BidiCharType iDomDir = pBlock->getDominantDirection();

				UT_UCS4Char data[2];
				data[1] = *text;

				if(pLR->m_eDir == UTLANG_RTL && iDomDir != UT_BIDI_RTL)
				{
					data[0] = UCS_RLM;
				}
				else if(pLR->m_eDir == UTLANG_LTR  && iDomDir != UT_BIDI_LTR)
				{
					data[0] = UCS_LRM;
				}
				else
				{
					return _charInsert(text, count, bForce);
				}

				return _charInsert(&data[0],2,bForce);
			}
		}
	}
	else if(count == 1 && (text[0] == UCS_FF || text[0] == UCS_VTAB))
	{
		/* Word parity (#3403): a page or column break gets a paragraph
		 * of its own and the caret goes on in the paragraph after it,
		 * on the new page — mid-paragraph text splits as
		 * "before" | "<break>" | "after".  Splitting first keeps the
		 * break out of the text paragraphs; the trailing split then
		 * isolates it.  Backspace/Delete by it join paragraphs as
		 * usual, needing no special casing. */
		m_pDoc->beginUserAtomicGlob();
		insertParagraphBreak();
		bool b = _charInsert(text, count, bForce);
		if(b)
		{
			insertParagraphBreak();
		}
		m_pDoc->endUserAtomicGlob();
		return b;
	}

	bool bRet = _charInsert(text, count, bForce);
	if (bRet)
	{
		// Word-parity AutoCorrect/AutoFormat-as-you-type: a
		// word-boundary (or entry-completing) char may rewrite the word
		// just typed, in its own undo step
		_autoCorrectAfterInsert(text, count);
	}
	return bRet;
}

bool FV_View::cmdStartList(const gchar * style)
{
	m_pDoc->beginUserAtomicGlob();
	fl_BlockLayout * pBlock = getCurrentBlock();
	pBlock->StartList( style);
	m_pDoc->endUserAtomicGlob();

	return true;
}


bool FV_View::cmdStopList(void)
{


	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();

	m_pDoc->beginUserAtomicGlob();
	fl_BlockLayout * pBlock = getCurrentBlock();
	m_pDoc->StopList(pBlock->getStruxDocHandle());
	m_pDoc->endUserAtomicGlob();

	// Signal PieceTable Changes have finished
	_restorePieceTableState();
	return true;
}


void FV_View::cmdCharDelete(bool bForward, UT_uint32 count)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	/* formatting carried by a single-character backward delete,
	 * captured before the text goes and armed only after every
	 * caret repositioning inside this command has finished */
	PP_AttrProp apCarriedFmt;
	PT_DocPosition posCarriedFmt = 0;
	bool bCaptureCarry = false;

	bool bisList = false;
	fl_BlockLayout * curBlock = nullptr;
	fl_BlockLayout * nBlock = nullptr;
	UT_uint32 iRealDeleteCount = 0;
	bool bSimple = false;

	if (!isSelectionEmpty() && !m_FrameEdit.isActive())
	{

		// Signal PieceTable Change
		_saveAndNotifyPieceTableChange();
		m_pDoc->disableListUpdates();

		_deleteSelection();

		_generalUpdate();

		// restore updates and clean up dirty lists
		m_pDoc->enableListUpdates();
		m_pDoc->updateDirtyLists();
		_fixInsertionPointCoords();
		_ensureInsertionPointOnScreen();
	}
	else if(m_FrameEdit.isActive())
    {
	  deleteFrame();
	}
	else
	{
		bool b_editStarted = false;
		bool b_delBlockWithFrames = false;
		//
		// Look to see if there is a tab - list label deal with these together
		//
		if((bForward == false) && (count == 1))
		{
		    UT_sint32 myCount= 0;
			if(isTabListBehindPoint(myCount) == true)
			{
				curBlock = _findBlockAtPosition(getPoint());
				nBlock = _findBlockAtPosition(getPoint()-myCount);
				if(nBlock == curBlock)
				{
					count = myCount;
					bisList = true;
				}
			}
		}
		if((bForward == true) && (count == 1))
		{
			if(isTabListAheadPoint() == true)
			{
//
// Check we're at the start of a block
//
				if(getPoint() == getCurrentBlock()->getPosition())
				{
					bisList = true;
					count = 2;
				}
			}
		}
//
// Move frames to a good position in the piece table when deleting a block (joining two paragraphs 
// together). Also keep frame at the same position with respect to the top of the first block.
// 
//
		fl_BlockLayout * pFirstBlock = nullptr;
		fl_BlockLayout * pSecondBlock = nullptr;

		if((bForward == false) && (count == 1)) 
		{
			fl_BlockLayout * pBlock = getCurrentBlock();
			if (pBlock && getPoint() == pBlock->getPosition())
			{
				fl_ContainerLayout * pPrevCL = pBlock->getPrev();
				while (pPrevCL && pPrevCL->getContainerType() == FL_CONTAINER_FRAME)
				{
					pPrevCL = pPrevCL->getPrev();
				}
				if (pPrevCL && pPrevCL->getContainerType() == FL_CONTAINER_BLOCK)
				{
					pFirstBlock = static_cast <fl_BlockLayout *> (pPrevCL);
					pSecondBlock = pBlock;
					if ((pFirstBlock->getNumFrames() > 0) || (pSecondBlock->getNumFrames() > 0))
					{
						b_delBlockWithFrames = true;
					}
				}
			}
		}
		else if((bForward == true) && (count == 1))
		{
			fl_BlockLayout * pBlock = getCurrentBlock();
			if (pBlock && (getPoint() == (pBlock->getPosition()+pBlock->getLength()-1)))
			{
				fl_ContainerLayout * pNextCL = pBlock->getNext();
				while (pNextCL && pNextCL->getContainerType() == FL_CONTAINER_FRAME)
				{
					pNextCL = pNextCL->getNext();
				}
				if (pNextCL && pNextCL->getContainerType() == FL_CONTAINER_BLOCK)
				{
					pFirstBlock = pBlock;
					pSecondBlock = static_cast <fl_BlockLayout *> (pNextCL);
					if ((pFirstBlock->getNumFrames() > 0) || (pSecondBlock->getNumFrames() > 0))
					{
						b_delBlockWithFrames = true;
					}
				}
			}
		}

		if (b_delBlockWithFrames)
		{
			_saveAndNotifyPieceTableChange();
			m_pDoc->beginUserAtomicGlob();
			m_pDoc->disableListUpdates();
			b_editStarted = true;

			UT_sint32 extraHeight = 0;
			bool b_evalHeightOfFirstBlock = false;
			UT_sint32 i = 0;
			UT_sint32 imax = pSecondBlock->getNumFrames();
			for(i=0; i < imax;i++)
			{
				fl_FrameLayout * pFL = pSecondBlock->getNthFrameLayout(i);
				if(pFL->isHidden() > FP_VISIBLE)
					continue;
				if(pFL->getContainerType() != FL_CONTAINER_FRAME)
				{
					UT_ASSERT_HARMLESS(UT_SHOULD_NOT_HAPPEN);
					continue;
				}
				if(pFL->getFramePositionTo() == FL_FRAME_POSITIONED_TO_BLOCK)
				{
					const PP_AttrProp* pAP = nullptr;
					const gchar * pszYPos = nullptr;
					double ypos = 0.;
					pFL->getAP(pAP);
					if(!pAP || !pAP->getProperty("ypos",pszYPos))
					{
						pszYPos = "0.0in";
					}
					if (!b_evalHeightOfFirstBlock)
					{
						extraHeight = pFirstBlock->getHeightOfBlock(false);
						b_evalHeightOfFirstBlock = true;
					}
					ypos = UT_convertToInches(pszYPos) + double(extraHeight)/double(UT_LAYOUT_RESOLUTION);
					UT_String sValY = UT_formatDimensionString(DIM_IN,ypos);
					const PP_PropertyVector frameProperties = {
						"ypos", sValY.c_str()
					};
					PT_DocPosition posStart = pFL->getPosition(true)+1;
					PT_DocPosition posEnd = posStart;
					UT_DebugOnly<bool> bRet = m_pDoc->changeStruxFmt(PTC_AddFmt,posStart, posEnd, PP_NOPROPS,
																	 frameProperties, PTX_SectionFrame);
					UT_ASSERT(bRet);
				}
			}
			imax = pFirstBlock->getNumFrames();
			for(i=0; i < imax;i++)
			{
				fl_FrameLayout * pFL = pFirstBlock->getNthFrameLayout(0);
				if(pFL->getContainerType() != FL_CONTAINER_FRAME)
				{
					UT_ASSERT_HARMLESS(UT_SHOULD_NOT_HAPPEN);
					break;
				}
				m_pLayout->relocateFrame(pFL,pSecondBlock);
			}
			if (bForward)
			{
				setPoint(pFirstBlock->getPosition()+pFirstBlock->getLength()-1);
			}
			else
			{
				setPoint(pSecondBlock->getPosition());
			}
		}
//
// Code to deal with deleting a footnote reference that embeds a footnote Layout.
//
		if(bForward)
		{
			if(!isInFootnote() && isInFootnote(getPoint() + count))
			{
				fl_FootnoteLayout * pFL = getClosestFootnote(getPoint() + count +1);
				count += pFL->getLength();
			}
			if(!isInEndnote() && isInEndnote(getPoint() + count))
			{
				fl_EndnoteLayout * pEL = getClosestEndnote(getPoint() + count +1);
				count += pEL->getLength();
			}
			if(m_pDoc->isTOCAtPos(getPoint()))
			{
				if(m_pDoc->isTOCAtPos(getPoint()-1))
				{
					m_iInsPoint--;
				}
				count++;

			}
		}
		else
		{
			if(!isInFootnote(getPoint()) && isInFootnote(getPoint() - count))
			{
				fl_FootnoteLayout * pFL = getClosestFootnote(getPoint());
				count += pFL->getLength();
			}
			else if(isInFootnote(getPoint()))
			{
				if(!isInFootnote(getPoint() - count))
				{
					return;
				}
				else if(!isInFootnote(getPoint() -2))
				{
//
// Don't delete the paragraph strux in footnote
//
					return;
				}
				else if(!isInFootnote(getPoint() -3))
				{
//
// Don't delete the paragraph strux in footnote
//
					return;
				}
			}
			else if(!isInEndnote() && isInEndnote(getPoint() - count))
			{
				fl_EndnoteLayout * pEL = getClosestEndnote(getPoint());
				count += pEL->getLength();
			}
			else if(isInEndnote(getPoint()))
			{
				if(!isInEndnote(getPoint() - count))
				{
					return;
				}
				else if(!isInEndnote(getPoint() -2))
				{
//
// Don't delete the paragraph strux in endnote
//
					return;
				}
				else if(!isInEndnote(getPoint() -3))
				{
//
// Don't delete the paragraph strux in endnote
//
					return;
				}

			}
			if(m_pDoc->isTOCAtPos(getPoint()-2))
			{
				count +=2;
			}
		}

		// Code that deals with deleting runs that do not like to be deleted ...  This handles runs
		// that return true for deleteFollowingIfAtInsPoint(). Runs in this category are typically
		// not visible on screen, such as hyperlinks and bookmarks, and are deleted through the main
		// menu. Such runs must not be deleted inadvertedly when pressing delete/backpace. Just to
		// exaplain why: for example, in Word bookmarks inadvertedly disappear when the bookmarked
		// text is edited; this is extremely annoying if such bookmarks are referenced from page
		// reference and similar fields, particularly if the document is long and contains many such
		// fields -- imagine printing a 200+ page document, only to discover that on page 178 you
		// have 'error: bookmark not found' where a page number should have been -- we want to
		// minimise this happening and will only delete such runs when (a) the user explicitely asks
		// to, or (b) they are inside a selection.
		if(!curBlock)
			curBlock = _findBlockAtPosition(getPoint());

		if(bForward && count == 1)
		{
			UT_return_if_fail( curBlock );
			
			fp_Run * pRun = curBlock->findRunAtOffset(getPoint() - curBlock->getPosition());

			UT_return_if_fail( pRun );

			UT_uint32 iLength = 0;
			while(pRun && (pRun->deleteFollowingIfAtInsPoint() && (getPoint() == curBlock->getPosition() + pRun->getBlockOffset())))
			{
				iLength += pRun->getLength();
				pRun = pRun->getNextRun();
			}

			_setPoint(m_iInsPoint + iLength);
			
		}
		else if(!bForward && count == 1)
		{
			UT_return_if_fail( curBlock );
			
			fp_Run * pRun = curBlock->findRunAtOffset(getPoint() - curBlock->getPosition());

			UT_return_if_fail( pRun );

			// back one further
			pRun = pRun->getPrevRun();

			UT_uint32 iLength = 0;
			while(pRun && (pRun->deleteFollowingIfAtInsPoint() && (getPoint() == curBlock->getPosition() + pRun->getBlockOffset())) )
			{
				iLength += pRun->getLength();
				pRun = pRun->getPrevRun();
			}

			_setPoint(m_iInsPoint - iLength);
			
		}

		// deal with character clusters, such as base char + vowel + tone mark in Thai
		UT_uint32 pos1 = getPoint();
		if(!bForward)
		{
			UT_ASSERT_HARMLESS( pos1 > count );
			pos1 -= count;
		}
		
		_adjustDeletePosition(pos1, count);

		if(bForward)
			_setPoint(pos1);
		else
			_setPoint(pos1 + count);

		
		// Code to deal with font boundary problem.
		// TODO: This should really be fixed by someone who understands
		// how this code works! In the meantime save current font to be
		// restored after character is deleted.

		PP_PropertyVector props_in;
		getCharFormat(props_in);
		const PP_PropertyVector properties = {
			"font-family", PP_getAttribute("font-family", props_in)
		};
		xxx_UT_DEBUGMSG(("deleteSpan - 1: Inital pos %d count %d \n",getPoint(),count));

		UT_uint32 amt = count;
		UT_uint32 posCur = getPoint();
		UT_uint32 nposCur = getPoint();
		bool fontFlag = false;

		if (!bForward)
		{

			if (!_charMotion(bForward,count, false))
			{
				UT_ASSERT(getPoint() <= posCur);
				xxx_UT_DEBUGMSG(("SEVIOR: posCur %d getPoint() %d \n",posCur,getPoint()));
				amt = posCur - getPoint();
			}

			posCur = getPoint();
			// Code to deal with change of font boundaries:
			if((posCur == nposCur) && (posCur > 0))
			{
				fontFlag = true;
				posCur--;
			}
		}
		else
		{
			PT_DocPosition posEOD;
			UT_DebugOnly<bool> bRes;

			bRes = getEditableBounds(true, posEOD);
			UT_ASSERT(bRes);
			UT_ASSERT(posCur <= posEOD);

			if (posEOD < (posCur+amt))
			{
				amt = posEOD - posCur;
			}
		}

		if(!curBlock)
			curBlock = _findBlockAtPosition(getPoint());

// 
// Code to check for a delete over a frame boundary.
//
		if(isInFrame(posCur) && !isInFrame(posCur+amt))
		{
			fl_FrameLayout * pFL = getFrameLayout(posCur+amt);
			if(pFL != nullptr)
			{
			  //
			  // Delete to edge of text box
			  //
			      PT_DocPosition posFrame = pFL->getPosition(true);
			      amt = posFrame + pFL->getLength() - posCur;
			}
			return;
		}
		if(!isInFrame(posCur) && isInFrame(posCur+amt) && (amt > 1))
		{
			fl_FrameLayout * pFL = getFrameLayout(posCur+amt);
			if(pFL != nullptr)
			{
			  //
			  // delete to start of text box
			  //
			      PT_DocPosition posFrame = pFL->getPosition(true);
			      amt = posCur + amt + 1 - posFrame;
			}
		}
//
// isInFrame will return true if we're right at the frame strux or right
// at the EndFrame strux. If we delete either we're screwed. Handle
// the cases.
//
// Later we want to be clever about moving the frame into a valid position
// in the new merged block. Just fix the crash for now.
//
		if(m_pDoc->isFrameAtPos(posCur) && isInFrame(posCur+amt)  )
		{
			return;
		}

		if(m_pDoc->isEndFrameAtPos(posCur))
		{
			return;
		}

		/* content controls are read-only outside SDT design mode:
		 * a backspace/delete reaching into one is refused */
		if(!m_bSDTDesignMode &&
		   _rangeHasContentControl(posCur, posCur + amt))
		{
			return;
		}

		// Signal PieceTable Change
		if (!b_editStarted)
		{
			_saveAndNotifyPieceTableChange();
			b_editStarted = true;
		}
		if (amt > 0)
		{
			/* a single-character backward delete carries the deleted
			 * character's formatting for the typing that follows (Word
			 * #6518): capture it before the text goes — but not for a
			 * paragraph join, an object or a break, which carry
			 * nothing; a multi-character backward delete (a word)
			 * drops formatting carried earlier instead */
			if(!bForward && count == 1)
			{
				PT_DocPosition posCaretBeforeDel = posCur + amt;
				fl_BlockLayout * pCarryBlock =
					_findBlockAtPosition(posCaretBeforeDel);
				if(pCarryBlock &&
				   posCaretBeforeDel > pCarryBlock->getPosition() &&
				   posCaretBeforeDel >= 1)
				{
					UT_uint32 iOff = static_cast<UT_uint32>(
						posCaretBeforeDel - 1 - pCarryBlock->getPosition());
					fp_Run * pCarryRun = pCarryBlock->findRunAtOffset(iOff);
					if(pCarryRun &&
					   (pCarryRun->getType() == FPRUN_TEXT ||
						pCarryRun->getType() == FPRUN_TAB))
					{
						posCarriedFmt = posCur;
						bCaptureCarry = true;
					}
				}
			}
			else if(!bForward)
			{
				m_bCarriedDelFmt = false;
			}
			m_pDoc->disableListUpdates();

			nBlock = _findBlockAtPosition(getPoint());
			fl_AutoNumPtr pAuto2 = nBlock->getAutoNum();
			if (pAuto2)
			{
				pf_Frag_Strux* sdh = nBlock->getStruxDocHandle();
				if((bisList == true) && (pAuto2->getFirstItem() == sdh || pAuto2->getLastItem() == sdh))
				{
					m_pDoc->StopList(sdh);
					PT_DocPosition listPoint,posEOD;
					getEditableBounds(true, posEOD);
					listPoint = getPoint();
					fl_AutoNumPtr pAuto = nBlock->getAutoNum();
					if (pAuto)
					{
						if(listPoint + 2 <= posEOD)
							_setPoint(listPoint+2);
						else
							_setPoint(posEOD);
					}
				}
				else if(bisList == true)
				{

					m_pDoc->deleteSpan(posCur, posCur+amt,
									   bCaptureCarry ? &apCarriedFmt : nullptr,
									   iRealDeleteCount);
					nBlock->remItemFromList();
				}
				else
				{
					m_pDoc->deleteSpan(posCur, posCur+amt,
									   bCaptureCarry ? &apCarriedFmt : nullptr,
									   iRealDeleteCount);
				}
			}
			else
			{
				UT_DEBUGMSG(("deleteSpan - 2: posCur %d amt %d \n",posCur,amt));
				m_pDoc->deleteSpan(posCur, posCur+amt,
								   bCaptureCarry ? &apCarriedFmt : nullptr,
								   iRealDeleteCount);
			}

			if(fontFlag)
			{
				_makePointLegal();
				setCharFormat(properties);
			}
		}
//
// Dont leave a List field - tab on a line.
//
		if(isTabListAheadPoint())
		{
			UT_uint32 iRealDeleteCount2;

			m_pDoc->deleteSpan(getPoint(), getPoint()+2,nullptr,iRealDeleteCount2);
			iRealDeleteCount += iRealDeleteCount2;
		}
		else if(count == 1)
		{
			bSimple = true;
		}
		// restore updates and clean up dirty lists
		m_pDoc->enableListUpdates();
		m_pDoc->updateDirtyLists();

		_generalUpdate();

		_fixInsertionPointCoords();
		_ensureInsertionPointOnScreen();

		//special handling is required for delete in revisions mode
		//where we have to move the insertion point
		// only if we are deleting forward; if deleting backwards, the
		// code above already moved the insertion point
		//
		// Tomas, Oct 28, 2003
		// do this if we deleted fewer than count characters
		if(bForward && isMarkRevisions() && (iRealDeleteCount < count))
		{
			UT_ASSERT( iRealDeleteCount <= count );
			_charMotion(bForward,count - iRealDeleteCount);
		}
		if (b_delBlockWithFrames)
		{
			m_pDoc->endUserAtomicGlob();
		}
	}

	// Signal PieceTable Changes have finished
	_restorePieceTableState();
	_setPoint(getPoint());
	if(bCaptureCarry)
	{
		m_apCarriedDelFmt = apCarriedFmt;
		m_posCarriedDelFmt = posCarriedFmt;
		m_bCarriedDelFmt = true;
	}
	if(!bSimple)
		notifyListeners(AV_CHG_MOTION | AV_CHG_ALL);
	else
		notifyListeners(AV_CHG_MOTION);

}



void FV_View::cmdScroll(AV_ScrollCmd cmd, UT_uint32 iPos)
{

#define HACK_LINE_HEIGHT				20 // TODO Fix this!!

	UT_sint32 lineHeight = iPos;
	bool bVertical = false;
	bool bHorizontal = false;

	if (lineHeight == 0)
		lineHeight = m_pG->tlu(HACK_LINE_HEIGHT);

	UT_sint32 yoff = m_yScrollOffset;
	UT_sint32 xoff = m_xScrollOffset;

	switch(cmd)
	{
	case AV_SCROLLCMD_PAGEDOWN:
		yoff += getWindowHeight();
		bVertical = true;
		break;
	case AV_SCROLLCMD_PAGEUP:
		yoff -= getWindowHeight();
		bVertical = true;
		break;
	case AV_SCROLLCMD_PAGELEFT:
		xoff -= getWindowWidth();
		bHorizontal = true;
		break;
	case AV_SCROLLCMD_PAGERIGHT:
		xoff += getWindowWidth();
		bHorizontal = true;
		break;
	case AV_SCROLLCMD_LINEDOWN:
		yoff += lineHeight;
		bVertical = true;
		break;
	case AV_SCROLLCMD_LINEUP:
		yoff -= lineHeight;
		bVertical = true;
		break;
	case AV_SCROLLCMD_LINELEFT:
		xoff -= lineHeight;
		bHorizontal = true;
		break;
	case AV_SCROLLCMD_LINERIGHT:
		xoff += lineHeight;
		bHorizontal = true;
		break;
	case AV_SCROLLCMD_TOTOP:
		yoff = 0;
		bVertical = true;
		break;
	case AV_SCROLLCMD_TOPOSITION:
		UT_ASSERT(UT_NOT_IMPLEMENTED);
		break;
	case AV_SCROLLCMD_TOBOTTOM:
		fp_Page* pPage = m_pLayout->getFirstPage();
		UT_sint32 iDocHeight = getPageViewTopMargin();
		while (pPage)
		{
			iDocHeight += pPage->getHeight() + getPageViewSep();
			pPage = pPage->getNext();
		}
		yoff = iDocHeight;
		bVertical = true;
		break;
	}

	if (yoff < 0)
		yoff = 0;

	/* also clamp at the document bottom — a scroll request must stop
	 * at the last page, never overshoot and never wrap back toward
	 * the top.  The GTK scrollbar clamp in AP_UnixFrame::_scrollFuncY
	 * only sees the requested offset and snaps it to 0 whenever the
	 * adjustment range is momentarily empty, which is how an
	 * out-of-range request rewinds the view. */
	if (bVertical && m_pLayout && !isLayoutFilling())
	{
		UT_sint32 iMaxVScroll = m_pLayout->getHeight() - getWindowHeight();
		if (iMaxVScroll < 0)
			iMaxVScroll = 0;
		if (yoff > iMaxVScroll)
			yoff = iMaxVScroll;
	}

	bool bRedrawPoint = true;

	if (bVertical && (yoff != m_yScrollOffset))
	{
		sendVerticalScrollEvent(yoff);
		if ((cmd != AV_SCROLLCMD_PAGEUP
			 && cmd != AV_SCROLLCMD_PAGEDOWN))
		  bRedrawPoint = false;
//		UT_ASSERT(m_yScrollOffset == m_pG->getPrevYOffset());
	}

	if (xoff < 0)
		xoff = 0;

	if (bHorizontal && (xoff != m_xScrollOffset))
	{
		sendHorizontalScrollEvent(xoff);
		bRedrawPoint = false;
	}
	
	if (bRedrawPoint)
		_fixInsertionPointCoords();

}

/*! One mouse-wheel notch scrolls ~4 text lines — Word's default is
 * 3, tuned toward the quicker end of the scroll-speed report.  The
 * step is derived from the line at the caret so it tracks the
 * current font size and zoom; it falls back to the generic
 * line-height guess when the caret block has no formatted line yet.
 * Result is in layout units and is shared by the discrete
 * wheel-button edit methods and the smooth-scroll delta path. */
UT_sint32 FV_View::getWheelScrollStep(void) const
{
	UT_sint32 iLine = 0;
	fl_BlockLayout * pBL = getCurrentBlock();
	if (pBL)
	{
		fp_Line * pLine = static_cast<fp_Line *>(pBL->getFirstContainer());
		if (pLine)
			iLine = pLine->getHeight();
	}
	if (iLine <= 0)
		iLine = m_pG->tlu(HACK_LINE_HEIGHT);
	return 4 * iLine;
}

bool FV_View::cmdSelectNoNotify(PT_DocPosition dpBeg, PT_DocPosition dpEnd)
{
	if (!isSelectionEmpty())
	{
		_clearSelection();
	}
	_setPoint(dpBeg);
	_setSelectionAnchor();
	m_Selection.setSelectionLeftAnchor(dpBeg);
	if(dpBeg < dpEnd - 2)
	{
	     if(m_pDoc->isTableAtPos(dpEnd) && m_pDoc->isEndTableAtPos(dpEnd-1))
	     {
	          dpEnd--;
	     }
	     if(m_pDoc->isCellAtPos(dpEnd))
	     {
	          dpEnd--;
	     }
	}
	m_Selection.setSelectionRightAnchor(dpEnd);
	_setPoint (dpEnd);
// This is no good in abicommand	
//	UT_ASSERT(!isSelectionEmpty());

	if (dpBeg == dpEnd)
	{
		return false;
	}
	return true;
}

void FV_View::cmdSelect(PT_DocPosition dpBeg, PT_DocPosition dpEnd)
{
	if(cmdSelectNoNotify(dpBeg, dpEnd))
	{  
		_drawSelection();
		notifyListeners(AV_CHG_EMPTYSEL);
	}
}

void FV_View::cmdSelect( const std::pair< PT_DocPosition, PT_DocPosition >& range )
{
	if( range.first == 0 && range.second == 0 )
	{
		cmdUnselectSelection();
		return;
	}

	cmdSelect( range.first, range.second );
}



#define IS_SELECTALL(a, b) ((a) == FV_DOCPOS_BOD && (b) == FV_DOCPOS_EOD)

void FV_View::cmdSelect(UT_sint32 xPos, UT_sint32 yPos, FV_DocPos dpBeg, FV_DocPos dpEnd)
{
	UT_DEBUGMSG(("Double click on mouse \n"));

	if (IS_SELECTALL(dpBeg, dpEnd))
	{
		/* Select-all (Ctrl+A, Edit>Select All): keyboard and menu
		 * invocations carry (x,y) = (0,0), so warping the caret to that
		 * canvas point is meaningless — and harmful: (0,0) can map into
		 * a header/footer shadow (or the point can sit inside one while
		 * a hdrftr edit session is active), which makes
		 * getEditableBounds() clamp BOD/EOD to that story and produces
		 * a partial selection.  Word parity: Ctrl+A always selects the
		 * whole main text, including from a header/footer session. */
		if (isHdrFtrEdit())
			clearHdrFtrEdit();
		PT_DocPosition posBOD = 0, posEOD = 0;
		if (!getEditableBounds(false, posBOD, true) ||
			!getEditableBounds(true, posEOD, true))
		{
			return;
		}
		fl_DocSectionLayout * pDSL = m_pLayout->getFirstSection();
		if (pDSL)
		{
			fl_ContainerLayout * pCL = pDSL->getFirstLayout();
			if (pCL && (pCL->getContainerType() == FL_CONTAINER_TABLE))
			{
				posBOD = pCL->getPosition(true);
			}
		}
		cmdSelect(posBOD, posEOD);
		return;
	}

	warpInsPtToXY(xPos, yPos,true);
	PT_DocPosition iPosLeft = _getDocPos(dpBeg, false);
	PT_DocPosition iPosRight = _getDocPos(dpEnd, false);
	if(iPosLeft > iPosRight)
	{
		return;
	}
	if(!isInFrame(iPosLeft) && isInFrame(iPosRight))
	{
		fl_FrameLayout * pFL = getFrameLayout(iPosRight);
		iPosRight =pFL->getPosition(true)-1;
	}
	if(isInFrame(iPosLeft) && !isInFrame(iPosRight))
	{
		fl_FrameLayout * pFL = getFrameLayout(iPosLeft);
		iPosRight =pFL->getPosition(true) + pFL->getLength() -1;
	}
	if(iPosLeft == iPosRight) return;
//
// Code to select a paragraph break on selectLine if on first line of a Block.
//
	bool bRedraw = false;
	if((dpBeg == FV_DOCPOS_BOL) || (dpBeg == FV_DOCPOS_BOP) || (dpBeg == FV_DOCPOS_BOD))
	{
		fl_BlockLayout * pBlock =  _findBlockAtPosition(iPosLeft);
		if(pBlock)
		{
			UT_sint32 x, y, x2, y2, h;
			bool b;
			fp_Run* pRun = pBlock->findPointCoords(m_iInsPoint, false, x, y, x2, y2, h, b);
			if(pRun)
			{
				fp_Line * pLine = pRun->getLine();
				if(pLine == static_cast<fp_Line *>(pBlock->getFirstContainer()))
				{
					PT_DocPosition iPosNew = pBlock->getPosition() -1;
					if(iPosNew < iPosLeft)
					{
						iPosLeft = iPosNew;
					}
					bRedraw = true; // Need to trick a global redraw in 
					// header/footer
				}
			}
		}
	}
	cmdSelect (iPosLeft, iPosRight);
	if(bRedraw && isHdrFtrEdit())
	{
		cmdSelect (iPosLeft+1, iPosRight);
	}
}

void FV_View::cmdHyperlinkJump(UT_sint32 xPos, UT_sint32 yPos)
{
	_clearSelection();
	warpInsPtToXY(xPos, yPos,true);

	fl_BlockLayout * pBlock = getCurrentBlock();
	PT_DocPosition iRelPos = getPoint() - pBlock->getPosition(false);

	fp_Run *pRun = pBlock->getFirstRun();
	while (pRun && pRun->getBlockOffset()+ pRun->getLength() < iRelPos)
		pRun= pRun->getNextRun();

	UT_return_if_fail(pRun);
	pRun->getPrevRun();

	UT_return_if_fail(pRun);
	fp_HyperlinkRun * pH = pRun->getHyperlink();

	UT_return_if_fail(pH);

	const gchar * pTarget = pH->getTarget();

	if(*pTarget == '#')
		pTarget++;

	UT_UCS4String pJump(pTarget);

	gotoTarget(AP_JUMPTARGET_BOOKMARK, pJump.ucs4_str());
}


void FV_View::cmdHyperlinkJump(PT_DocPosition pos)
{
	fp_HyperlinkRun * pH = static_cast<fp_HyperlinkRun *>(getHyperLinkRun(pos));
	UT_return_if_fail(pH);
	if(pH->getHyperlinkType() == HYPERLINK_ANNOTATION)
	{
		fp_AnnotationRun * pAN = static_cast<fp_AnnotationRun *>(pH);
		if(!pAN->displayAnnotations())
		{
			UT_DEBUGMSG(("Can only directly edit if we in show annotation mode \n"));
			UT_DEBUGMSG(("Should pop up a dialog to say this, but not now \n?"));
			return;
		}
		UT_uint32 aid = pAN->getPID();
		fl_AnnotationLayout * pAL = getAnnotationLayout(aid);
		if(pAL == nullptr)
		{
			return;
		}
		//
		// Put caret just past the annotation field
		//
		PT_DocPosition posAn = pAL->getPosition();
		setPoint(posAn);
		_fixInsertionPointCoords();
		_ensureInsertionPointOnScreen();
		notifyListeners(AV_CHG_MOTION);
		_generalUpdate();
		return;
	}
	const gchar * pTarget = pH->getTarget();

	if(*pTarget == '#')
		pTarget++;

	UT_UCS4String pJump(pTarget);

	gotoTarget(AP_JUMPTARGET_BOOKMARK, pJump.ucs4_str());
}

void FV_View::cmdHyperlinkCopyLocation(PT_DocPosition pos)
{
	fp_HyperlinkRun * pH = static_cast<fp_HyperlinkRun *>(getHyperLinkRun(pos));
	if(!pH)
		return;

	const gchar * pTarget = pH->getTarget();

	if(!pTarget || !*pTarget || !strcmp(pTarget,"#"))
		return;

	//skip over internal anchors
	if(*pTarget == '#')
		pTarget++;

	//copy the target to the clipboard
	copyTextToClipboard(pTarget, true);
}


void FV_View::cmdUndo(UT_uint32 count)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	/* undo changes the doc under an armed paste tag - its stored
	 * range would go stale, so drop it first */
	_disarmPasteTag();

	if (!isSelectionEmpty())
		_clearSelection();

	// Temporarily disable smart quotes
	// This allows the smart quote to be reverted by undo.
	m_bAllowSmartQuoteReplacement = false;

	// Signal PieceTable Change
	m_pDoc->notifyPieceTableChangeStart();

	// Turn off list updates
	m_pDoc->disableListUpdates();

// Don't update tables until finished

	m_pDoc->setDontImmediatelyLayout(true);

	// Remember the current position, We might need it later.
	rememberCurrentPosition();
	UT_DEBUGMSG(("SEVIOR: undoing %d operations \n",count));
	m_pDoc->undoCmd(count);
	allowChangeInsPoint();
	m_pDoc->setDontImmediatelyLayout(false);

//
// Now do a general update to make everything look good again.
//
	_generalUpdate();

	notifyListeners(AV_CHG_DIRTY);

// Look to see if we need the saved insertion point after the undo
// 	if(needSavedPosition())
// 	{
//
// We do, so restore insertion point to that value.
// 		_setPoint(getSavedPosition());
// 		clearSavedPosition();
// 	}
	// restore updates and clean up dirty lists
	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();

	// Signal PieceTable Changes have finished
	m_pDoc->notifyPieceTableChangeEnd();
	m_iPieceTableState = 0;
	// Move insertion point out of field run if it is in one
	//
	_charMotion(true, 0);
//
// Do a complete update coz who knows what happened in the undo!
//
	notifyListeners(AV_CHG_ALL);
	PT_DocPosition posEnd = 0;
	PT_DocPosition posBOD = 0;
	getEditableBounds(true, posEnd);
	getEditableBounds(true, posBOD);
	bool bOK = true;
	while(bOK && !isPointLegal() && (getPoint() < posEnd))
	{
		bOK = _charMotion(true,1);
	}

	bOK = true;
	while(bOK && !isPointLegal() && (getPoint() > posBOD))
	{
		bOK = _charMotion(false,1);
	}
	setCursorToContext();

	_updateInsertionPoint();

	// Reenable smart quotes
	m_bAllowSmartQuoteReplacement = true;
}

void FV_View::cmdRedo(UT_uint32 count)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	_disarmPasteTag();

	if (!isSelectionEmpty())
		_clearSelection();

	// Temporarily disable smart quotes
	// This allows the smart quote to be reverted by undo.
	m_bAllowSmartQuoteReplacement = false;

	// Signal PieceTable Change
	m_pDoc->notifyPieceTableChangeStart();

	// Turn off list updates
	m_pDoc->disableListUpdates();
	m_pDoc->setDontImmediatelyLayout(true);

	// Remember the current position, We might need it later.
	rememberCurrentPosition();

	m_pDoc->redoCmd(count);
	allowChangeInsPoint();

// Look to see if we need the saved insertion point after the undo
// 	if(needSavedPosition())
// 	{
//
// We do, so restore insertion point to that value.
//
// 		_setPoint(getSavedPosition());
// 		clearSavedPosition();
// 	}
	m_pDoc->setDontImmediatelyLayout(false);

	// Signal PieceTable Changes have finished
	m_pDoc->notifyPieceTableChangeEnd();
	m_iPieceTableState = 0;

	// restore updates and clean up dirty lists
	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();

	_generalUpdate();

//
// Do a complete update coz who knows what happened in the undo!
//
	PT_DocPosition posEnd = 0;
	getEditableBounds(true, posEnd);
	bool bOK = true;
	bool bMoved = false;
	while(bOK && !isPointLegal() && (getPoint() < posEnd))
	{
		bOK = _charMotion(true,1);
		bMoved = true;
	}
	if(getPoint() > posEnd)
	{
		setPoint(posEnd);
		bMoved = true;
	}

	bOK = true;
	while(bOK && !isPointLegal() && (getPoint() > 2))
	{
		bOK = _charMotion(false,1);
		bMoved = true;
	}
	if(!bMoved && (getPoint() != posEnd) )
	{
		bOK = _charMotion(true,1);
		bOK = _charMotion(false,1);
	}

	setCursorToContext();
	_updateInsertionPoint();
	notifyListeners(AV_CHG_ALL);

	// Reenable smart quotes
	m_bAllowSmartQuoteReplacement = true;
}

/*!
 * Undo N user-level ops — the undo dropdown's "undo N steps".
 * PD_Document::undoCmd budgets in change records (each pt-level undo
 * consumes one op's worth of records), so convert the op count to a
 * record budget via getHistoryOps; the budget loop then stops exactly
 * on the Nth op's boundary.
 */
void FV_View::cmdUndoOps(UT_uint32 opCount)
{
	std::vector<PX_OpInfo> ops;
	if (m_pDoc->getHistoryOps(ops, true,
							  static_cast<UT_sint32>(opCount)) <= 0)
		return;
	UT_uint32 budget = 0;
	for (const PX_OpInfo & op : ops)
		budget += op.nRecords;
	if (budget)
		cmdUndo(budget);
}

//! Redo N user-level ops; PD_Document::redoCmd already counts ops.
void FV_View::cmdRedoOps(UT_uint32 opCount)
{
	cmdRedo(opCount);
}

namespace {

const char * _histStruxName(UT_sint32 aux)
{
	switch (static_cast<PTStruxType>(aux))
	{
	case PTX_Section:           return "Section";
	case PTX_Block:             return "Paragraph";
	case PTX_SectionHdrFtr:     return "Header/Footer";
	case PTX_SectionEndnote:    return "Endnote";
	case PTX_SectionTable:      return "Table";
	case PTX_SectionCell:       return "Table Cell";
	case PTX_SectionFootnote:   return "Footnote";
	case PTX_SectionMarginnote: return "Margin Note";
	case PTX_SectionAnnotation: return "Comment";
	case PTX_SectionFrame:      return "Frame";
	case PTX_SectionTOC:        return "Table of Contents";
	default:                    return nullptr;
	}
}

const char * _histObjName(UT_sint32 aux)
{
	switch (static_cast<PTObjectType>(aux))
	{
	case PTO_Image:      return "Picture";
	case PTO_Field:      return "Field";
	case PTO_Bookmark:   return "Bookmark";
	case PTO_Hyperlink:  return "Hyperlink";
	case PTO_Math:       return "Equation";
	case PTO_Embed:      return "Object";
	case PTO_Annotation: return "Comment";
	case PTO_RDFAnchor:  return "Anchor";
	default:             return nullptr;
	}
}

std::string _histVerbNoun(const char * verb, const char * noun,
						const char * fallback)
{
	if (!noun)
		return fallback;
	std::string s = verb;
	s += ' ';
	s += noun;
	return s;
}

std::string _histLabel(const PX_OpInfo & op)
{
	switch (op.type)
	{
	case PX_ChangeRecord::PXT_InsertSpan:    return "Typing";
	case PX_ChangeRecord::PXT_DeleteSpan:    return "Delete";
	case PX_ChangeRecord::PXT_ChangeSpan:    return "Formatting";
	case PX_ChangeRecord::PXT_InsertFmtMark:
	case PX_ChangeRecord::PXT_DeleteFmtMark:
	case PX_ChangeRecord::PXT_ChangeFmtMark: return "Formatting";
	case PX_ChangeRecord::PXT_InsertStrux:
		return _histVerbNoun("Insert", _histStruxName(op.aux), "Insert");
	case PX_ChangeRecord::PXT_DeleteStrux:
		return _histVerbNoun("Delete", _histStruxName(op.aux), "Delete");
	case PX_ChangeRecord::PXT_ChangeStrux:
	{
		const char * noun = _histStruxName(op.aux);
		return noun ? std::string(noun) + " Formatting"
					: std::string("Formatting");
	}
	case PX_ChangeRecord::PXT_InsertObject:
		return _histVerbNoun("Insert", _histObjName(op.aux), "Insert Object");
	case PX_ChangeRecord::PXT_DeleteObject:
		return _histVerbNoun("Delete", _histObjName(op.aux), "Delete Object");
	case PX_ChangeRecord::PXT_ChangeObject:
		return _histVerbNoun("Edit", _histObjName(op.aux), "Edit Object");
	case PX_ChangeRecord::PXT_ListUpdate:    return "List";
	case PX_ChangeRecord::PXT_StopList:
	case PX_ChangeRecord::PXT_RemoveList:    return "Remove List";
	case PX_ChangeRecord::PXT_AddStyle:      return "New Style";
	case PX_ChangeRecord::PXT_RemoveStyle:   return "Delete Style";
	case PX_ChangeRecord::PXT_UpdateField:   return "Update Field";
	case PX_ChangeRecord::PXT_ChangeDocProp: return "Document Properties";
	case PX_ChangeRecord::PXT_ChangeDocRDF:  return "Document Metadata";
	default:                               return "Edit";
	}
}

} // namespace

/*!
 * Labels for the undo/redo history dropdown, nearest op first.
 * Returns the total number of ops on that side of the history, which
 * may exceed labels.size() when truncated by maxOps.
 */
UT_sint32 FV_View::getHistoryLabels(std::vector<std::string>& labels,
									bool bUndo, UT_sint32 maxOps) const
{
	std::vector<PX_OpInfo> ops;
	UT_sint32 iTotal = m_pDoc->getHistoryOps(ops, bUndo, maxOps);
	for (const PX_OpInfo & op : ops)
		labels.push_back(_histLabel(op));
	return iTotal;
}

UT_Error FV_View::cmdSave(void)
{
	// transfer any persistent properties into the doc
	const PP_PropertyVector ppProps = getViewPersistentProps();
	m_pDoc->setProperties(ppProps);
	_updateDatesBeforeSave(false);

	/* the document is encoded here on the UI thread but the file
	 * write-out is handed to the background writer — the returned
	 * error only covers the encode; a failed disk write is reported
	 * asynchronously by the document (PD_Document::_asyncSaveFinished) */
	UT_Error error = m_pDoc->saveAsync();
	if (!error)
	{
		notifyListeners(AV_CHG_SAVE);
	}
	return error;
}

UT_Error FV_View::cmdSaveAs(const char * szFilename, int ieft, bool cpy)
{
	// transfer any persistent properties into the doc
	const PP_PropertyVector ppProps = getViewPersistentProps();
	m_pDoc->setProperties(ppProps);
	_updateDatesBeforeSave(true);

	UT_Error error = static_cast<AD_Document*>(m_pDoc)->saveAsAsync(szFilename, ieft, cpy);
	if (!error && cpy)
	{
		notifyListeners(AV_CHG_SAVE);
	}
	return error;
}

UT_Error FV_View::cmdSaveAs(const char * szFilename, int ieft)
{
  return cmdSaveAs(szFilename, ieft, true);
}


void FV_View::cmdCut(void)
{
	if (isSelectionEmpty())
	{
		// clipboard does nothing if there is no selection
		return;
	}
	if(m_Selection.getSelectionMode() == FV_SelectionMode_TableColumn)
	{
		PD_DocumentRange * pDR = m_Selection.getNthSelection(0);
		PT_DocPosition pos = 0;
		if(pDR)
		{
		    pos = pDR->m_pos1 +1;
		}
		else
		{
		    pos = getSelectionAnchor();
		    if(pos > getPoint())
		    {
			pos = getPoint();
		    }
		}
		_clearSelection();
		cmdDeleteCol(pos);
		return;
	}
	if(m_Selection.getSelectionMode() == FV_SelectionMode_TableRow)
	{
		PD_DocumentRange * pDR = m_Selection.getNthSelection(0);
		PT_DocPosition pos = 0;
		if(pDR)
		{
		    pos = pDR->m_pos1 +1;
		}
		else
		{
		    pos = getSelectionAnchor();
		    if(pos > getPoint())
		    {
			pos = getPoint();
		    }
		}
		_clearSelection();
		cmdDeleteRow(pos);
		return;
	}
	// Signal PieceTable Change
	m_pDoc->notifyPieceTableChangeStart();

	//
	// Disable list updates until after we've finished
	//
	m_pDoc->disableListUpdates();
	cmdCopy(true);
	_deleteSelection();

	// Signal PieceTable Changes have finished
	m_pDoc->notifyPieceTableChangeEnd();
	m_iPieceTableState = 0;
	_generalUpdate();

	// restore updates and clean up dirty lists
	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();

	_setPoint(getPoint());
	_fixInsertionPointCoords();
	_ensureInsertionPointOnScreen();
	notifyListeners(AV_CHG_ALL);

	m_SelectionHandles.hide();
}

// bToClipboard is true if you want to copy to the CLIPBOARD
// selection on UNIX, as opposed to some PRIMARY selection
void FV_View::cmdCopy(bool bToClipboard)
{
	if (isSelectionEmpty())
	{
		// clipboard does nothing if there is no selection
		return;
	}

	PD_DocumentRange dr;
	getDocumentRangeOfCurrentSelection(&dr);
	m_pApp->copyToClipboard(&dr, bToClipboard, this);
	notifyListeners(AV_CHG_CLIPBOARD);
}

void FV_View::cmdPaste(bool bHonorFormatting)
{
//
// Look to see if should paste a table column or row
//

	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	/* a new paste replaces any armed paste-options tag */
	_disarmPasteTag();

	if((m_Selection.getPrevSelectionMode() == FV_SelectionMode_TableColumn)
	   || (m_Selection.getPrevSelectionMode() == 	FV_SelectionMode_TableRow))
	{
		if(isInTable())
		{
			fl_TableLayout * pTab = getTableAtPos(getPoint());
			if(pTab && pTab == m_Selection.getTableLayout())
			{
				m_Selection.pasteRowOrCol();

				// FIXME does this section get affected
				// by scrolling too?

				return;
			}
		}
	}

	// set UAG markers around everything that the actual paste does
	// so that undo/redo will treat it as one step.

	m_pDoc->beginUserAtomicGlob();

	// Signal PieceTable Change
	m_pDoc->notifyPieceTableChangeStart();

	//
	// Disable list updates until after we've finished
	//
	m_pDoc->disableListUpdates();
	m_pDoc->setDoingPaste();
	setCursorWait();
	m_pDoc->setDontImmediatelyLayout(true);
	PT_DocPosition posPasteStart = 0;
	_doPaste(true, bHonorFormatting, nullptr, &posPasteStart);
	// restore updates and clean up dirty lists
	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();
	clearCursorWait();

	// Signal PieceTable Changes have finished
	m_pDoc->notifyPieceTableChangeEnd();
	m_iPieceTableState = 0;

	m_pDoc->clearDoingPaste();
	m_pDoc->endUserAtomicGlob();
	m_iPieceTableState = 0;
	// Move insertion point out of field run if it is in one
	//
	_charMotion(true, 0);
	_makePointLegal();
//
// Do a complete update coz who knows what happened in the paste!
//

	// force update the screen before leaving the current view

	_fixInsertionPointCoords();
	_ensureInsertionPointOnScreen();
	notifyListeners(AV_CHG_ALL);

	// arm the Word-parity paste-options tag for a plain formatted
	// paste into body text; suppressed inside tables, headers/
	// footers and frame edits (the task's documented safe option)
	PT_DocPosition posPasteEnd = getPoint();
	if (posPasteEnd > posPasteStart &&
	    !isInTable(posPasteStart) && !isInTable(posPasteEnd - 1) &&
	    !isHdrFtrEdit() && !m_FrameEdit.isActive())
	{
		_armPasteTag(posPasteStart, posPasteEnd);
	}
}

/*!
 * Paste Special: like cmdPaste() but pastes the clipboard data in the
 * explicitly chosen format instead of the best available.
 */
void FV_View::cmdPasteAs(const char * szMimeType)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	/* paste-special does not arm the tag (per Word), and a fresh
	 * one dismisses a tag still armed from an earlier paste */
	_disarmPasteTag();

	if((m_Selection.getPrevSelectionMode() == FV_SelectionMode_TableColumn)
	   || (m_Selection.getPrevSelectionMode() == 	FV_SelectionMode_TableRow))
	{
		if(isInTable())
		{
			fl_TableLayout * pTab = getTableAtPos(getPoint());
			if(pTab && pTab == m_Selection.getTableLayout())
			{
				m_Selection.pasteRowOrCol();
				return;
			}
		}
	}

	m_pDoc->beginUserAtomicGlob();
	m_pDoc->notifyPieceTableChangeStart();
	m_pDoc->disableListUpdates();
	m_pDoc->setDoingPaste();
	setCursorWait();
	m_pDoc->setDontImmediatelyLayout(true);
	_doPaste(true, true, szMimeType);
	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();
	clearCursorWait();
	m_pDoc->notifyPieceTableChangeEnd();
	m_iPieceTableState = 0;
	m_pDoc->clearDoingPaste();
	m_pDoc->endUserAtomicGlob();
	m_iPieceTableState = 0;
	_charMotion(true, 0);
	_makePointLegal();
	_fixInsertionPointCoords();
	_ensureInsertionPointOnScreen();
	notifyListeners(AV_CHG_ALL);
}

void FV_View::cmdPasteSelectionAt(UT_sint32 xPos, UT_sint32 yPos)
{
	// middle-button selection paste is not a formatted-paste command -
	// it neither arms nor keeps an armed paste tag
	_disarmPasteTag();

	// this is intended for the X11 middle mouse paste trick.
	//
	// if this view has the selection, we need to remember it
	// before we warp to the given (x,y) -- or else there won't
	// be a selection to paste when get there.	this is sort of
	// back door hack and should probably be re-thought.

	// set UAG markers around everything that the actual paste does
	// so that undo/redo will treat it as one step.

	m_pDoc->beginUserAtomicGlob();

	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();

	if (!isSelectionEmpty())
		m_pApp->cacheCurrentSelection(this);
	cmdCopy(false);
	warpInsPtToXY(xPos,yPos,true);
	_doPaste(false, true);
	m_pApp->cacheCurrentSelection(nullptr);

	// Signal PieceTable Changes have finished
	_restorePieceTableState();
	_fixInsertionPointCoords();
	_ensureInsertionPointOnScreen();

	m_pDoc->endUserAtomicGlob();
	m_prevMouseContext =  EV_EMC_TEXT;
	notifyListeners(AV_CHG_ALL);
}

UT_Error FV_View::cmdDeleteBookmark(const char* szName)
{
	return _deleteBookmark(szName, true);
}

UT_Error FV_View::cmdDeleteHyperlink()
{
	PT_DocPosition pos = getPoint();
	UT_DEBUGMSG(("fv_View::cmdDeleteHyperlink: pos %d\n", pos));
	UT_Error err= _deleteHyperlink(pos,true);
	m_prevMouseContext =  EV_EMC_TEXT;
	setCursorToContext();
	notifyListeners(AV_CHG_ALL);
	return err;
}


UT_Error FV_View::cmdHyperlinkStatusBar(UT_sint32 xPos, UT_sint32 yPos)
{
	UT_sint32 xClick, yClick;
	fp_Page* pPage = _getPageForXY(xPos, yPos, xClick, yClick);

	PT_DocPosition pos;
	bool bBOL = false;
	bool bEOL = false;
	bool isTOC = false;
	pPage->mapXYToPosition(xClick, yClick, pos, bBOL, bEOL,isTOC);

	// now get the run at the position and the hyperlink run
	fp_HyperlinkRun * pH1 = nullptr;

	fl_BlockLayout *pBlock = _findBlockAtPosition(pos);
	PT_DocPosition curPos = pos - pBlock->getPosition(false);

	fp_Run * pRun = pBlock->getFirstRun();

	//find the run at pos1
	while(pRun && pRun->getBlockOffset() <= curPos)
		pRun = pRun->getNextRun();

	// this sometimes happens, not sure why
	//UT_ASSERT(pRun);
	if(!pRun)
		return false;

	// now we have the run immediately after the run in question, so
	// we step back
	pRun = pRun->getPrevRun();
	UT_ASSERT(pRun);
	if(!pRun)
		return false;

	xxx_UT_DEBUGMSG(("fv_View::cmdHyperlinkStatusBar: run 0x%x, type %d\n", pRun,pRun->getType()));
	pH1 = pRun->getHyperlink();

	// this happens after a deletion of a hyperlink
	// the mouse processing is in the state of belief
	// that the processing has not finished yet -- this is not specific
	// to hyperlinks, it happens with anything on the context menu, except
	// it goes unobserved since the cursor does not change
	//UT_ASSERT(pH1);
	if(!pH1)
		return false;
	xxx_UT_DEBUGMSG(("fv_View::cmdHyperlinkStatusBar: msg [%s]\n",pH1->getTarget()));
	XAP_Frame * pFrame = static_cast<XAP_Frame *> (getParentData());
	if(pH1->getHyperlinkType() ==  HYPERLINK_NORMAL)
	{
	    UT_UTF8String url = pH1->getTarget();
	    url.decodeURL();
	    pFrame->setStatusMessage(url.utf8_str());
	}
	else
	{
	    if(!isAnnotationPreviewActive())
	    {
	         UT_DEBUGMSG(("popup Annotation preview \n"));
	    }
	}
	return true;
}

bool FV_View::cmdEditAnnotationWithDialog(UT_uint32 aID)
{
	// kill the annotation preview popup if needed
	if(isAnnotationPreviewActive())
		killAnnotationPreview();

	//
	// Get the text fromt he annotation
	//

	// TODO maybe we should not exit if annotation is not present (ex. auto-generated annotations may become not be editable!)
	std::string sText;
	std::string sTitle2;
	std::string sAuthor2;
	bool b = getAnnotationText(aID,sText);
	if(!b)
		return false;
	
	// Optional fields
	getAnnotationTitle(aID,sTitle2);
	getAnnotationAuthor(aID,sAuthor2);
	
	// edit annotation
	
	XAP_Frame * pFrame = static_cast<XAP_Frame *> (getParentData());
	UT_return_val_if_fail(pFrame, false);
	
	XAP_App * pApp = XAP_App::getApp();
	UT_return_val_if_fail (pApp, false);
	
	pFrame->raise();
	
	XAP_DialogFactory * pDialogFactory
		= static_cast<XAP_DialogFactory *>(pFrame->getDialogFactory());
	
	AP_Dialog_Annotation * pDialog
		= static_cast<AP_Dialog_Annotation *>(pDialogFactory->requestDialog(static_cast<XAP_Dialog_Id>(AP_DIALOG_ID_ANNOTATION)));
	UT_return_val_if_fail (pDialog, false);
	
	// set initial annotation properties
	// TODO add support for all fields
	pDialog->setTitle(sTitle2);
	pDialog->setAuthor(sAuthor2);
	pDialog->setDescription(sText);
	
	// run the dialog
	
	UT_DEBUGMSG(("cmdEditAnnotationWithDialog: Drawing annotation dialog...\n"));
	pDialog->runModal(pFrame);
	bool bOK = (pDialog->getAnswer() == AP_Dialog_Annotation::a_OK);
	bool bApply = (pDialog->getAnswer() == AP_Dialog_Annotation::a_APPLY);
	fl_AnnotationLayout * pAL = nullptr;

	if (bOK)
	{
		UT_DEBUGMSG(("cmdEditAnnotationWithDialog: Annotation id(\"%d\") edited \n",aID));
		
		for(UT_sint32 i = 0;i < pApp->getFrameCount();++i)
		{
			pApp->getFrame(i)->updateTitle ();
		}	  
		
		const std::string & sDescr = pDialog->getDescription();
		const std::string & sTitle = pDialog->getTitle();
		const std::string & sAuthor = pDialog->getAuthor();
//		bool bReplaceSelection = false;
		
		b = setAnnotationText(aID,sDescr,sAuthor,sTitle);
	}
	else if (bApply)
	{
		pAL = insertAnnotationDescription(aID, pDialog);
		UT_return_val_if_fail(pAL, false);
	}
	// release the dialog
	pDialogFactory->releaseDialog(pDialog);
	//
	// Select the text
	//
	pAL = getAnnotationLayout(aID);
	if(!pAL)
	  return false;
	selectAnnotation(pAL);

	return true;	
}

fl_AnnotationLayout *FV_View::insertAnnotationDescription(UT_uint32 aID, AP_Dialog_Annotation *pDialog)
{
	fl_AnnotationLayout *pAL = getAnnotationLayout(aID);
	UT_return_val_if_fail(pAL, nullptr);

	UT_UCS4String sDescr(pDialog->getDescription());  
	pf_Frag_Strux *sdhAnn = pAL->getStruxDocHandle();
	const pf_Frag_Strux *sdhEnd = nullptr;

	getDocument()->getNextStruxOfType(sdhAnn, PTX_EndAnnotation, &sdhEnd);
	UT_return_val_if_fail(sdhEnd, nullptr);

	// Start of the text covered by the annotations
	PT_DocPosition posStart = getDocument()->getStruxPosition(sdhEnd); 
	posStart++;

	fp_Run *pRun = getHyperLinkRun(posStart);
	UT_return_val_if_fail(pRun, nullptr);

	pRun = pRun->getNextRun();
	while (pRun && (pRun->getType() != FPRUN_HYPERLINK))
		pRun = pRun->getNextRun();
	UT_return_val_if_fail(pRun, nullptr);
	UT_return_val_if_fail(pRun->getType() == FPRUN_HYPERLINK, nullptr);

	PT_DocPosition posEnd = pRun->getBlock()->getPosition(false) + pRun->getBlockOffset();

	if(posStart > posEnd)
		posStart = posEnd;

	cmdSelect(posStart, posEnd);
	cmdCharInsert(sDescr.ucs4_str(), static_cast<UT_uint32>(sDescr.size()));

	return pAL;
}

UT_Error FV_View::cmdInsertHyperlink(const char * szName, const char * szTitle)
{
	bool bRet;

	if (!szName) szName = "";
	if (!szTitle) szTitle = "";

	PT_DocPosition posStart = getPoint();
	PT_DocPosition posEnd = posStart;
	PT_DocPosition iPointOrig = posStart;
	PT_DocPosition iAnchorOrig = m_Selection.getSelectionAnchor();

	if (!isSelectionEmpty())
	{
		if (m_Selection.getSelectionAnchor() < posStart)
		{
			posStart = m_Selection.getSelectionAnchor();
		}
		else
		{
			posEnd = m_Selection.getSelectionAnchor();
		}

	}
	else
	{
		//No selection
		XAP_Frame * pFrame = static_cast<XAP_Frame *>(getParentData());
		UT_ASSERT((pFrame));

		pFrame->showMessageBox(AP_STRING_ID_MSG_HyperlinkNoSelection, XAP_Dialog_MessageBox::b_O, XAP_Dialog_MessageBox::a_OK);
		return false;
	}

	bool relLink = false;
	if (!UT_go_path_is_uri(szName))
		relLink = m_pDoc->isBookmarkRelativeLink(szName);
	// TODO: After strings freeze is lifted, we should
	// TODO: display a message if relLink is true but
	// TODO: szName does not stat.

	if(!UT_go_path_is_uri(szName) && m_pDoc->isBookmarkUnique(szName) && !relLink)
	{
		//No bookmark of that name in document, tell user.
		XAP_Frame * pFrame = static_cast<XAP_Frame *>(getParentData());
		UT_ASSERT((pFrame));

		pFrame->showMessageBox(AP_STRING_ID_MSG_HyperlinkNoBookmark, 
				       XAP_Dialog_MessageBox::b_O, 
				       XAP_Dialog_MessageBox::a_OK, 
				       szName);
	}

	// Hack for bug 2940
	if (posStart == 1) posStart++;

	// the selection has to be within a single block
	// we could implement hyperlinks spaning arbitrary part of the document
	// but then we could not use <a href=> </a> in the output and
	// I see no obvious need for hyperlinks to span more than a single block
	fl_BlockLayout * pBl1 = _findBlockAtPosition(posStart);
	fl_BlockLayout * pBl2 = _findBlockAtPosition(posEnd);
//
// Handle corner case of selection from outside the left column
//
	if(isInFootnote(posStart))
	{
		if((pBl1 != nullptr) && (pBl1->getPosition(true) == posStart))
		{
			if(posEnd > posStart+1)
			{
				posStart++;
			}
		}
	}
	if(isInEndnote(posStart))
	{
		if((pBl1 != nullptr) && (pBl1->getPosition(true) == posStart))
		{
			if(posEnd > posStart+1)
			{
				posStart++;
			}
		}
	}
	if(pBl1 != pBl2)
	{
		XAP_Frame * pFrame = static_cast<XAP_Frame *>(getParentData());
		UT_ASSERT((pFrame));

		pFrame->showMessageBox(AP_STRING_ID_MSG_HyperlinkCrossesBoundaries, XAP_Dialog_MessageBox::b_O, XAP_Dialog_MessageBox::a_OK);

		return false;
	}
	if(isTOCSelected())
	{
//
// Fixme place message box here
//
		return false;

	}
	// Silently fail (TODO: pop up message) if we try to nest hyperlinks.
	if (_getHyperlinkInRange(posStart, posEnd) != nullptr)
		return false;
//
// Under sum1 induced conditions posEnd could give the same block pointer
// despite being past the end of the block. This extra fail-safe code
// prevents this.
//
	UT_return_val_if_fail(pBl1,false);
	if((pBl1->getPosition() + pBl1->getLength() -1) < posEnd)
	{
		return false;
	}

	std::string target;

	if(UT_go_path_is_uri(szName) || relLink)
	{
		target = szName;
	}
	else
	{
		target = "#";
		target += szName;
	}

	PP_PropertyVector pAttr = {
		"xlink:href", target
	};
	if (szTitle && *szTitle)
	{
		pAttr.push_back("xlink:title");
		pAttr.push_back(szTitle);
	}

	UT_DEBUGMSG(("fv_View::cmdInsertHyperlink: target \"%s\"\n", target.c_str()));

	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();

	// we first insert the end run, so that we can use it as a stop
	// after inserting the start run when marking the runs in between
	// as a hyperlink
	bRet = m_pDoc->insertObject(posEnd, PTO_Hyperlink, PP_NOPROPS, PP_NOPROPS);

	if(bRet)
	{
		bRet = m_pDoc->insertObject(posStart, PTO_Hyperlink, pAttr, PP_NOPROPS);
	}

	if(bRet)
	{
		// because we have inserted two objects around the selection
		// boundaries the original insetion point and selection anchor
		// are now shifted, so we need to fix them
		setPoint(iPointOrig+1);
		m_Selection.setSelectionAnchor(iAnchorOrig + 1);
	}

	// Signal piceTable is stable again
	_restorePieceTableState();

	_generalUpdate();

	return bRet;

}

/******************************************************************/

void FV_View::getCmdInsertRangeVariables( PT_DocPosition& posStart,
										  PT_DocPosition& posEnd,
										  fl_BlockLayout*& pBL1,
										  fl_BlockLayout*& pBL2 )
{
	posStart = getPoint();
	posEnd = posStart;
	
	if (!isSelectionEmpty())
	{
		if (m_Selection.getSelectionAnchor() < posStart)
		{
			posStart = m_Selection.getSelectionAnchor();
		}
		else
		{
			posEnd = m_Selection.getSelectionAnchor();
		}
	}

	// we cannot bookmark lesser position than 2, because the bookmark object has to be located
	// withing a block; this was the cause of bug 7128
	// (we might consider one day to allow the bookmark object before the first block strux, but the
	// complications this would cause are possibly not worth it)
	if(posStart < 2)
		posStart = 2;
	
	posEnd++;

	pBL1 =_findBlockAtPosition(posStart);
	pBL2 =_findBlockAtPosition(posEnd);
	
	//
	// Handle corner case of selection from outside the left column
	//
	if((pBL1!= nullptr) && isInFootnote(posStart) && (pBL1->getPosition(true) == posStart))
	{
		if(posEnd > posStart+1)
		{
			posStart++;
		}
	}
	if((pBL1 != nullptr) && isInEndnote(posStart) && (pBL1->getPosition(true) == posStart))
	{
		if(posEnd > posStart+1)
		{
			posStart++;
		}
	}
}

										  
UT_Error FV_View::cmdInsertBookmark(const char * szName)
{
	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();
	bool bRet;

	PT_DocPosition posStart = 0, posEnd = 0;
	fl_BlockLayout* pBL1 = nullptr;
	fl_BlockLayout* pBL2 = nullptr;
	getCmdInsertRangeVariables( posStart, posEnd, pBL1, pBL2 );
	
	if(pBL1 != pBL2)
	{
		//
		// Fixme put message boxes here
		//
		_restorePieceTableState();
		return false;
	}
	if(isTOCSelected())
	{
		//
		// Fixme put message boxes here
		//
		_restorePieceTableState();
		return false;
	}

	if(!m_pDoc->isBookmarkUnique(static_cast<const gchar*>(szName)))
	{
		XAP_Frame * pFrame = static_cast<XAP_Frame *>(getParentData());
		XAP_Dialog_MessageBox::tAnswer ans = XAP_Dialog_MessageBox::a_NO;

		if(pFrame)
			ans = pFrame->showMessageBox(AP_STRING_ID_MSG_BookmarkAlreadyExists,
									XAP_Dialog_MessageBox::b_YN, XAP_Dialog_MessageBox::a_NO);

		if(ans == XAP_Dialog_MessageBox::a_YES)
		{
			//bookmark already exists -- remove it and then reinsert
			UT_DEBUGMSG(("fv_View::cmdInsertBookmark: bookmark \"%s\" exists - removing\n", szName));
			_deleteBookmark(static_cast<const gchar*>(szName), false, &posStart, &posEnd);
		}
		else
		{
			xxx_UT_DEBUGMSG(("User canceled bookmark replacement\n"));
			return false;
		}
	}


	char name[BOOKMARK_NAME_SIZE + 1];
	strncpy(name, szName, BOOKMARK_NAME_SIZE);
	name[BOOKMARK_NAME_SIZE] = 0;

	PP_PropertyVector pAttr = {
		"name",	name,
		"type",	"start"
	};

	UT_DEBUGMSG(("fv_View::cmdInsertBookmark: szName \"%s\"\n", szName));

	bRet = m_pDoc->insertObject(posStart, PTO_Bookmark, pAttr, PP_NOPROPS);

	if(bRet)
	{
		// override the type to mark the end.
		pAttr [3] = "end";
		bRet = m_pDoc->insertObject(posEnd, PTO_Bookmark, pAttr, PP_NOPROPS);
	}


	// Signal piceTable is stable again
	_restorePieceTableState();
	_generalUpdate();

	return bRet;

}

UT_Error
FV_View::cmdInsertXMLID( const std::string& xmlid )
{
	UT_DEBUGMSG(("fv_View::cmdInsertXMLID: xmlid:%s\n", xmlid.c_str()));

	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();
	UT_Error ret;

	PT_DocPosition posStart = 0, posEnd = 0;
	fl_BlockLayout* pBL1 = nullptr;
	fl_BlockLayout* pBL2 = nullptr;
	getCmdInsertRangeVariables( posStart, posEnd, pBL1, pBL2 );
	UT_DEBUGMSG(("fv_View::cmdInsertXMLID: posStart:%d posEnd:%d\n", posStart, posEnd ));

	if(pBL1 != pBL2)
	{
		//
		// Fixme put message boxes here
		//
		UT_DEBUGMSG(("fv_View::cmdInsertXMLID: range contains different blocks! xmlid \"%s\"\n", xmlid.c_str()));
		_restorePieceTableState();
		return UT_ERROR;
	}
	if(isTOCSelected())
	{
		//
		// Fixme put message boxes here
		//
		UT_DEBUGMSG(("fv_View::cmdInsertXMLID: can't insert xmlid in TOC! xmlid \"%s\"\n", xmlid.c_str()));
		_restorePieceTableState();
		return UT_ERROR;
	}

	PD_DocumentRDFHandle rdf = m_pDoc->getDocumentRDF();
    std::set< std::string > allIDs;
	rdf->getAllIDs( allIDs );
	if( allIDs.count( xmlid ))
	{
		UT_DEBUGMSG(("fv_View::cmdInsertXMLID: xmlid already in use... %s\n", xmlid.c_str()));
		XAP_Frame * pFrame = static_cast<XAP_Frame *>(getParentData());
		XAP_Dialog_MessageBox::tAnswer ans = XAP_Dialog_MessageBox::a_NO;

		if(pFrame)
			ans = pFrame->showMessageBox(AP_STRING_ID_MSG_XMLIDAlreadyExists,
										 XAP_Dialog_MessageBox::b_YN, XAP_Dialog_MessageBox::a_NO);

		if(ans == XAP_Dialog_MessageBox::a_YES)
		{
			// already exists -- remove it and then reinsert
			UT_DEBUGMSG(("fv_View::cmdInsertXMLID: xmlid:%s exists - removing\n", xmlid.c_str()));
			_deleteXMLID( xmlid, false, posStart, posEnd );
		}
		else
		{
			xxx_UT_DEBUGMSG(("User canceled xmlid replacement\n"));
			return UT_OK;
		}
	}

	PP_PropertyVector pa = {
		PT_XMLID, xmlid,
		// sanity check
		"this-is-an-rdf-anchor", "yes"
	};

	UT_DEBUGMSG(("fv_View::cmdInsertXMLID: inserting xmlid:%s at posStart:%d posEnd:%d\n",
				 xmlid.c_str(), posStart, posEnd ));

	bool bRet = m_pDoc->insertObject(posStart, PTO_RDFAnchor, pa, PP_NOPROPS);
	if(bRet) {
		pa.push_back(PT_RDF_END);
		pa.push_back("yes");
		bRet = m_pDoc->insertObject(posEnd, PTO_RDFAnchor, pa, PP_NOPROPS);
	}

	if(bRet) {
		ret = UT_OK;
	} else {
		ret = UT_ERROR;
	}

	// Signal piceTable is stable again
	_restorePieceTableState();
	_generalUpdate();

	return ret;
}

UT_Error
FV_View::cmdDeleteXMLID( const std::string& xmlid )
{
	return _deleteXMLID( xmlid, true);
}


/*****************************************************************/


UT_Error FV_View::cmdInsertTOC(void)
{
	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();
	m_pDoc->beginUserAtomicGlob();
	bool bRet = false; // was not initialised; since ret value is
					   // UT_Error, false should correspond to OK. Tomas


	if (!isSelectionEmpty())
	{
		_deleteSelection();
		_generalUpdate();
		fl_BlockLayout * pBL = _findBlockAtPosition(getPoint());
		if(pBL != nullptr)
		{
			fl_ContainerLayout * pCL = pBL->myContainingLayout();
			if(pCL->getContainerType() != FL_CONTAINER_DOCSECTION)
			{
				m_pDoc->endUserAtomicGlob();

				// Signal piceTable is stable again
				_restorePieceTableState();
				_generalUpdate();
				notifyListeners(AV_CHG_MOTION | AV_CHG_ALL);
				return bRet;
			}
		}
		else
		{
			m_pDoc->endUserAtomicGlob();
			
			// Signal piceTable is stable again
			_restorePieceTableState();
			_generalUpdate();
			notifyListeners(AV_CHG_MOTION | AV_CHG_ALL);
			return bRet;
		}
	}
//
// Check if there is a hyperlink here
//
	if(getHyperLinkRun(getPoint()) != nullptr)
	{
		return false;
	}
	if(!isPointLegal())
	{
	  _charMotion(true,1);
	}
	PT_DocPosition posEnd = 0;
	getEditableBounds(true, posEnd);
	if(getPoint() >= posEnd && !isPointLegal())
	{
	  _charMotion(false,1);
	}
//
// Close off the current block
//
	insertParagraphBreak();
//
// insert just before this block to make the TOC gets inserted just BEFORE
// the Block we just created.
//
// we want this sort of structure in the PT
//
// <Strux Block><Frag><frag><frag><TOC></TOC><Strux Block>|
//                                                        |
// Point is here after insert TOC-------------------------|
//
	fl_BlockLayout * pBL = getCurrentBlock();
	PT_DocPosition pos = pBL->getPosition(true);
	if((pBL->getNext() == nullptr) || (pBL->getPrev() == nullptr))
	{
		insertParagraphBreak();
		pBL = getCurrentBlock();
		pos = pBL->getPosition(true);
	}
	if(pBL != nullptr)
	{
		fl_ContainerLayout * pCL = pBL->myContainingLayout();
		if(pCL->getContainerType() != FL_CONTAINER_DOCSECTION)
		{
				// Signal piceTable is stable again
			_restorePieceTableState();
			_generalUpdate();
			m_pDoc->endUserAtomicGlob();

			notifyListeners(AV_CHG_MOTION | AV_CHG_ALL);
			return bRet;
		}
	}
	else
	{
		
		// Signal piceTable is stable again
		_restorePieceTableState();
		_generalUpdate();
		m_pDoc->endUserAtomicGlob();
		notifyListeners(AV_CHG_MOTION | AV_CHG_ALL);
		return bRet;
	}
	m_pDoc->insertStrux(pos,PTX_SectionTOC);
	pos++;
	m_pDoc->insertStrux(pos,PTX_EndTOC);
	setPoint(pos+1);
	insertParaBreakIfNeededAtPos(getPoint());
	//
	// Now move the point forward until we're in a legal position
	//
	_makePointLegal();
	// Signal piceTable is stable again
	_restorePieceTableState();
	_generalUpdate();
	m_pDoc->endUserAtomicGlob();
	notifyListeners(AV_CHG_MOTION | AV_CHG_ALL);

	return bRet;

}

//
// Word-style TOC presets used by the References ribbon gallery. Each preset
// sets the props of the "Contents 1-4" and "Contents Header" styles plus the
// strux props of the newly inserted TOC. The full char-format property set
// is written for every style so switching presets leaves no residue.
// Word's Calibri maps to the bundled metric-compatible Carlito.
//
struct FV_TOCStylePreset
{
	const char * szId;
	const char * szStruxProps;
	const char * szContentsProps[4];
	const char * szHeaderProps;
};

static const FV_TOCStylePreset s_TOCPresets[] =
{
	{ "classic",
	  "toc-indent1:0in; toc-indent2:0.2in; toc-indent3:0.4in; toc-indent4:0.6in; "
	  "toc-tab-leader1:dot; toc-tab-leader2:dot; toc-tab-leader3:dot; toc-tab-leader4:dot; "
	  "toc-heading:Contents",
	  { "font-family:Carlito; font-size:11pt; font-weight:normal; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; color:000000; margin-top:5pt",
	    "font-family:Carlito; font-size:11pt; font-weight:normal; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; color:000000",
	    "font-family:Carlito; font-size:11pt; font-weight:normal; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; color:000000",
	    "font-family:Carlito; font-size:11pt; font-weight:normal; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; color:000000" },
	  "font-family:Carlito; font-size:16pt; font-weight:bold; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; text-align:left; margin-bottom:6pt; color:2E74B5" },

	{ "contemporary",
	  "toc-indent1:0in; toc-indent2:0.2in; toc-indent3:0.4in; toc-indent4:0.6in; "
	  "toc-tab-leader1:underline; toc-tab-leader2:underline; toc-tab-leader3:underline; toc-tab-leader4:underline; "
	  "toc-heading:Table of Contents",
	  { "font-family:Carlito; font-size:11pt; font-weight:normal; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; color:000000; margin-top:5pt",
	    "font-family:Carlito; font-size:11pt; font-weight:normal; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; color:000000",
	    "font-family:Carlito; font-size:11pt; font-weight:normal; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; color:000000",
	    "font-family:Carlito; font-size:11pt; font-weight:normal; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; color:000000" },
	  "font-family:Carlito; font-size:16pt; font-weight:bold; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; text-align:left; margin-bottom:6pt; color:2E74B5" },

	{ "formal",
	  "toc-indent1:0in; toc-indent2:0.2in; toc-indent3:0.4in; toc-indent4:0.6in; "
	  "toc-tab-leader1:dot; toc-tab-leader2:dot; toc-tab-leader3:dot; toc-tab-leader4:dot; "
	  "toc-heading:Table of Contents",
	  { "font-family:Caladea; font-size:11pt; font-weight:normal; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; color:000000; margin-top:5pt",
	    "font-family:Caladea; font-size:11pt; font-weight:normal; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; color:000000",
	    "font-family:Caladea; font-size:11pt; font-weight:normal; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; color:000000",
	    "font-family:Caladea; font-size:11pt; font-weight:normal; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; color:000000" },
	  "font-family:Caladea; font-size:16pt; font-weight:bold; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; text-align:center; margin-bottom:12pt; color:000000" },

	{ "modern",
	  "toc-indent1:0in; toc-indent2:0.2in; toc-indent3:0.4in; toc-indent4:0.6in; "
	  "toc-tab-leader1:none; toc-tab-leader2:none; toc-tab-leader3:none; toc-tab-leader4:none; "
	  "toc-heading:Table of Contents",
	  { "font-family:Carlito; font-size:11pt; font-weight:normal; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; color:000000; margin-top:8pt",
	    "font-family:Carlito; font-size:11pt; font-weight:normal; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; color:000000",
	    "font-family:Carlito; font-size:11pt; font-weight:normal; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; color:000000",
	    "font-family:Carlito; font-size:11pt; font-weight:normal; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; color:000000" },
	  "font-family:Carlito; font-size:18pt; font-weight:bold; font-style:normal; text-transform:uppercase; font-variant:normal; text-decoration:none; text-align:left; margin-bottom:8pt; color:2E74B5" },

	{ "simple",
	  "toc-indent1:0in; toc-indent2:0.2in; toc-indent3:0.4in; toc-indent4:0.6in; "
	  "toc-tab-leader1:dot; toc-tab-leader2:dot; toc-tab-leader3:dot; toc-tab-leader4:dot; "
	  "toc-heading:Table of Contents",
	  { "font-family:Carlito; font-size:11pt; font-weight:normal; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; color:000000",
	    "font-family:Carlito; font-size:11pt; font-weight:normal; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; color:000000",
	    "font-family:Carlito; font-size:11pt; font-weight:normal; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; color:000000",
	    "font-family:Carlito; font-size:11pt; font-weight:normal; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; color:000000" },
	  "font-family:Carlito; font-size:14pt; font-weight:bold; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; text-align:left; margin-bottom:8pt; color:000000" },
};

static const FV_TOCStylePreset * _findTOCPreset(const char * szId)
{
	for(UT_uint32 i = 0; i < G_N_ELEMENTS(s_TOCPresets); i++)
	{
		if(0 == strcmp(s_TOCPresets[i].szId, szId))
		{
			return &s_TOCPresets[i];
		}
	}
	return nullptr;
}

void FV_View::_applyTOCStyleProps(const char * szStyle, const char * szProps)
{
	PP_PropertyVector atts = {
		"props", szProps
	};
	m_pDoc->addStyleAttributes(szStyle, atts);
	m_pDoc->updateDocForStyleChange(szStyle, true);
}

/*!
 * Insert a TOC at the point using a Word-style gallery preset
 * ("classic", "contemporary", "formal", "modern", "simple").
 * Restyles the Contents 1-4 / Contents Header styles to the preset's
 * look, inserts the TOC strux and writes the preset's strux props
 * (indents, tab leaders) onto it.
 */
/*!
 * Insert a TOC at the point, write the given strux props onto it and
 * clean up the empty paragraph cmdInsertTOC splits off in front of
 * it. Shared by the styled TOC gallery presets and the table of
 * figures.
 */
UT_Error FV_View::_insertTOCWithProps(const char * szProps)
{
	m_pDoc->beginUserAtomicGlob();
	_saveAndNotifyPieceTableChange();

	UT_Error e = cmdInsertTOC();

	// Find the TOC we just inserted at piece-table level (layout
	// positions do not map 1:1 to PT positions). The point is inside
	// or just after the new TOC, so the nearest preceding
	// PTX_SectionTOC is ours.
	const pf_Frag_Strux * sdhTOC = nullptr;
	PT_DocPosition posTOC = 0;
	if(m_pDoc->getStruxOfTypeFromPosition(getPoint(), PTX_SectionTOC, &sdhTOC) &&
	   sdhTOC)
	{
		// changeStruxFmt looks the strux up by a position contained
		// in it; a strux frag at position i contains position i+1.
		posTOC = m_pDoc->getStruxPosition(sdhTOC);
		setTOCProps(posTOC + 1, szProps);
	}

	// cmdInsertTOC splits the current block even when the point is at
	// its start, which leaves an empty paragraph before the TOC that
	// would itself be picked up as a TOC entry.
	if(posTOC > 1)
	{
		// Position posTOC is contained by the block frag immediately
		// before the TOC strux; if that block's own position is
		// posTOC-1 it holds no text. The block strux itself cannot
		// be deleted (empty blocks are zero-length frags), but its
		// heading style would make it show up as a bogus TOC entry,
		// so demote it to Normal.
		const pf_Frag_Strux * sdhPrev = nullptr;
		if(m_pDoc->getStruxOfTypeFromPosition(posTOC, PTX_Block, &sdhPrev) &&
		   sdhPrev &&
		   m_pDoc->getStruxPosition(sdhPrev) == posTOC - 1)
		{
			const PP_PropertyVector atts = { "style", "Normal" };
			m_pDoc->changeStruxFmt(PTC_AddStyle, posTOC, posTOC,
								   atts, PP_NOPROPS, PTX_Block);
		}
	}
	_makePointLegal();
	_makePointLegal();

	_restorePieceTableState();
	_generalUpdate();
	m_pDoc->endUserAtomicGlob();
	notifyListeners(AV_CHG_MOTION | AV_CHG_ALL);
	return e;
}

/*!
 * Insert a TOC at the point using a Word-style gallery preset
 * ("classic", "contemporary", "formal", "modern", "simple").
 * Restyles the Contents 1-4 / Contents Header styles to the preset's
 * look, inserts the TOC strux and writes the preset's strux props
 * (indents, tab leaders) onto it.
 */
UT_Error FV_View::cmdInsertTOCStyled(const char * szPreset)
{
	const FV_TOCStylePreset * pPreset = _findTOCPreset(szPreset);
	UT_return_val_if_fail(pPreset, UT_ERROR);

	// Insert first: the Contents 1-4 / Contents Header styles are
	// created by the TOC insertion itself, so preset style props can
	// only be applied afterwards.
	UT_Error e = _insertTOCWithProps(pPreset->szStruxProps);

	for(UT_uint32 i = 0; i < 4; i++)
	{
		UT_UTF8String sStyle = UT_UTF8String_sprintf("Contents %d", i + 1);
		_applyTOCStyleProps(sStyle.utf8_str(), pPreset->szContentsProps[i]);
	}
	_applyTOCStyleProps("Contents Header", pPreset->szHeaderProps);

	return e;
}

/*!
 * Insert a literal, non-updating placeholder TOC: a "Table of Contents"
 * heading plus one Contents N paragraph per level for the user to type
 * over, mirroring Word's "Manual Table" gallery entries. szPreset
 * (nullptr or one of "classic"/"contemporary"/"formal"/"modern"/
 * "simple") picks which built-in look the Contents styles get.
 */
UT_Error FV_View::cmdInsertTOCManual(const char * szPreset)
{
	m_pDoc->beginUserAtomicGlob();
	_saveAndNotifyPieceTableChange();

	const FV_TOCStylePreset * pPreset =
		szPreset ? _findTOCPreset(szPreset) : nullptr;

	// A manual TOC uses the same built-in style names as an automatic
	// one (Contents Header / Contents 1-4 == Word's TOC Heading /
	// TOC 1-4). With no preset, apply Word's Manual Table formatting:
	// 16pt bold centred heading, 11/10/10/10pt normal entries indented
	// 0/0.25/0.5/0.75in.
	static const char * s_manualContents[4] =
	{
		"font-family:Carlito; font-size:11pt; font-weight:normal; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; margin-left:0in; text-indent:0in; color:000000",
		"font-family:Carlito; font-size:10pt; font-weight:normal; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; margin-left:0.25in; text-indent:0in; color:000000",
		"font-family:Carlito; font-size:10pt; font-weight:normal; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; margin-left:0.5in; text-indent:0in; color:000000",
		"font-family:Carlito; font-size:10pt; font-weight:normal; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; margin-left:0.75in; text-indent:0in; color:000000"
	};
	static const char * s_manualHeader =
		"font-family:Carlito; font-size:16pt; font-weight:bold; font-style:normal; text-transform:none; font-variant:normal; text-decoration:none; text-align:center; margin-bottom:24pt; color:000000";

	for(UT_uint32 i = 0; i < 4; i++)
	{
		UT_UTF8String sStyle = UT_UTF8String_sprintf("Contents %d", i + 1);
		_applyTOCStyleProps(sStyle.utf8_str(),
							pPreset ? pPreset->szContentsProps[i]
									: s_manualContents[i]);
	}
	_applyTOCStyleProps("Contents Header",
						pPreset ? pPreset->szHeaderProps : s_manualHeader);

	// tabstop leader follows the preset's toc-tab-leader prop
	// (FL_LEADER_* index appended to the right-aligned tab position)
	char szLeader = '1'; // dot
	if(pPreset)
	{
		const char * p = strstr(pPreset->szStruxProps,
								"toc-tab-leader1:");
		if(p)
		{
			p += strlen("toc-tab-leader1:");
			if(0 == strncmp(p, "none", 4))			szLeader = '0';
			else if(0 == strncmp(p, "hyphen", 6))	szLeader = '2';
			else if(0 == strncmp(p, "underline", 9)) szLeader = '3';
		}
	}
	UT_UTF8String sTabs = UT_UTF8String_sprintf("6.0in/R%c", szLeader);

	insertParagraphBreak();
	setStyle("Contents Header", true);
	cmdCharInsert("Table of Contents", false);
	for(UT_uint32 i = 0; i < 4; i++)
	{
		insertParagraphBreak();
		UT_UTF8String sStyle = UT_UTF8String_sprintf("Contents %d", i + 1);
		setStyle(sStyle.utf8_str(), true);
		PP_PropertyVector props = { "tabstops", sTabs.utf8_str() };
		setBlockFormat(props);
		UT_UTF8String sText = UT_UTF8String_sprintf("Type chapter title (level %d)\t%d", i + 1, i + 1);
		cmdCharInsert(std::string(sText.utf8_str()), false);
	}
	insertParagraphBreak();
	setStyle("Normal", true);

	_restorePieceTableState();
	_generalUpdate();
	m_pDoc->endUserAtomicGlob();
	notifyListeners(AV_CHG_MOTION | AV_CHG_ALL);
	return UT_OK;
}

/*!
 * Returns the TOC layout containing the point, or nullptr.
 */
fl_TOCLayout * FV_View::findTOCAtPoint(void) const
{
	UT_return_val_if_fail(m_pLayout, nullptr);
	UT_sint32 iNum = m_pLayout->getNumTOCs();
	for(UT_sint32 i = 0; i < iNum; i++)
	{
		fl_TOCLayout * pTOC = m_pLayout->getNthTOC(i);
		if(!pTOC)
		{
			continue;
		}
		PT_DocPosition posStart = pTOC->getDocPosition();
		PT_DocPosition posEnd = posStart + pTOC->getLength();
		if(getPoint() > posStart && getPoint() <= posEnd)
		{
			return pTOC;
		}
	}
	return nullptr;
}

bool FV_View::hasTOC(void) const
{
	return findTOCAtPoint() != nullptr;
}

/*!
 * Regenerate the TOC at the point from the current document contents,
 * mirroring Word's "Update Table".
 */
bool FV_View::cmdUpdateTOC(void)
{
	fl_TOCLayout * pTOC = findTOCAtPoint();
	UT_return_val_if_fail(pTOC, false);
	return pTOC->fillTOC();
}

/*!
 * Remove the TOC at the point entirely, mirroring Word's
 * "Remove Table of Contents".
 */
bool FV_View::cmdRemoveTOC(void)
{
	fl_TOCLayout * pTOC = findTOCAtPoint();
	UT_return_val_if_fail(pTOC, false);

	const pf_Frag_Strux * sdh = pTOC->getStruxDocHandle();
	PT_DocPosition posStart = m_pDoc->getStruxPosition(sdh);
	PT_DocPosition posEnd = posStart + pTOC->getLength();

	m_pDoc->beginUserAtomicGlob();
	_saveAndNotifyPieceTableChange();

	PP_AttrProp * pAP = nullptr;
	UT_uint32 iRealDeleteCount = 0;
	bool bRet = m_pDoc->deleteSpan(posStart, posEnd, pAP, iRealDeleteCount, true);

	setPoint(posStart);
	insertParaBreakIfNeededAtPos(getPoint());
	_makePointLegal();

	_restorePieceTableState();
	_generalUpdate();
	m_pDoc->endUserAtomicGlob();
	notifyListeners(AV_CHG_MOTION | AV_CHG_ALL);
	return bRet;
}

/*!
 * The explicit toc-level property of the current block (-1 when unset,
 * 0 for "do not show in table of contents", 1-4 for TOC levels).
 */
UT_sint32 FV_View::getTocLevel(void) const
{
	fl_BlockLayout * pBL = getCurrentBlock();
	UT_return_val_if_fail(pBL, -1);
	const char * szLevel = pBL->getProperty("toc-level");
	if(szLevel && *szLevel)
	{
		return atoi(szLevel);
	}
	return -1;
}

/*!
 * Set the explicit toc-level property on the block(s) spanned by the
 * selection (or the current block), backing the ribbon's "Add Text"
 * dropdown. iLevel 0 hides the paragraph from the TOC.
 */
void FV_View::setTocLevel(UT_sint32 iLevel)
{
	char szBuf[32];
	snprintf(szBuf, sizeof(szBuf), "%d", iLevel);
	PP_PropertyVector props = {
		"toc-level", szBuf
	};
	setBlockFormat(props);
}

/*!
 * Insert tab "Cover Page" presets. Each preset is a list of
 * paragraphs with direct block/char formatting — shaded spacer bands,
 * title, subtitle, author/date lines and rule lines — generated
 * entirely in code, so no third-party artwork or licensing is
 * involved. A trailing page break pushes the document body to page 2
 * and the whole cover is wrapped in a "_cover-page" marker bookmark
 * so "Remove Current Cover" can delete it again (the same marker
 * mechanism the generated index/bibliography sections use).
 */
struct FV_CoverLine
{
	const char * szBlockProps;  // nullptr => keep reset defaults
	const char * szCharProps;   // nullptr => default text format
	const char * szText;        // nullptr => empty spacer/band para
};

/* A positioned decoration or text box of a cover design, rendered as
 * a page-anchored textbox frame.  szFrameProps carries the frame-level
 * props (position-to/frame-page-xpos/frame-page-ypos/frame-width/
 * frame-height, bg-style/background-color or fill-gradient, borders,
 * shape-path, padding, frame-valign, frame-stack-order); pLines is an
 * optional FV_CoverLine table for the paragraphs inside the box. */
struct FV_CoverShape
{
	const char * szFrameProps;
	const FV_CoverLine * pLines;
};

struct FV_CoverPreset
{
	const char * szId;
	const char * szName;
	const FV_CoverLine * pLines;
	const FV_CoverShape * pShapes;  // nullptr => text-only preset
};

// Paragraph-formatting reset applied to every cover line so
// formatting never leaks in from the paragraph the break inherited
// (or out into the document body).
#define ABI_COVER_RESET \
	"text-align:left; margin-top:0in; margin-bottom:0in; " \
	"margin-left:0in; margin-right:0in; line-height:1.0; " \
	"shading-pattern:0; " \
	"top-style:none; bot-style:none; left-style:none; right-style:none; " \
	"top-thickness:0pt; bot-thickness:0pt; " \
	"left-thickness:0pt; right-thickness:0pt"

#define ABI_COVER_SIDELINE \
	"left-style:solid; left-color:4472C4; left-thickness:0.3in; left-space:0.25in"

/* Frame scaffolding shared by every cover shape: a page-anchored
 * textbox with no borders unless the design adds its own. */
#define ABI_COVER_SHAPE \
	"frame-type:textbox; position-to:page-above-text; " \
	"frame-text-direction:horz; " \
	"top-style:none; bot-style:none; left-style:none; right-style:none"

/* Opaque background decoration painted under the page content. */
#define ABI_COVER_RECT \
	ABI_COVER_SHAPE "; wrap-mode:below-text; bg-style:1"

/* Picture frame painted under the page content; the pseudo-prop
 * "cover-asset:<id>" names a bundled artwork blob (fv_CoverAssets)
 * that _coverInsertShapes registers as a document data item and
 * references through the frame's strux-image-dataid attribute. */
#define ABI_COVER_IMG \
	"frame-type:image; position-to:page-above-text; " \
	"frame-text-direction:horz; " \
	"top-style:none; bot-style:none; left-style:none; right-style:none; " \
	"wrap-mode:below-text"

/* Transparent floating text box painted over the decorations. */
#define ABI_COVER_TXTBOX \
	ABI_COVER_SHAPE "; wrap-mode:above-text; bg-style:0; " \
	"background-color:transparent"

static const FV_CoverLine s_coverFrame[] = {
	{ ABI_COVER_RESET "; line-height:0.6in", nullptr, nullptr },
	{ ABI_COVER_RESET "; line-height:2.4in; margin-left:0.6in; "
	  "margin-right:0.6in; shading-pattern:1; "
	  "shading-background-color:D9E2F3; shading-foreground-color:D9E2F3; "
	  "top-style:solid; top-color:2E74B5; top-thickness:2.25pt; "
	  "bot-style:solid; bot-color:2E74B5; bot-thickness:2.25pt; "
	  "left-style:solid; left-color:2E74B5; left-thickness:2.25pt; "
	  "right-style:solid; right-color:2E74B5; right-thickness:2.25pt",
	  nullptr, nullptr },
	{ ABI_COVER_RESET "; text-align:center; margin-top:0.45in",
	  "font-family:Carlito; font-size:34pt; font-weight:bold; color:1F4E79",
	  "@title" },
	{ ABI_COVER_RESET "; text-align:center; margin-top:0.25in",
	  "font-family:Carlito; font-size:14pt; color:595959", "@subtitle" },
	{ ABI_COVER_RESET "; line-height:1.2in", nullptr, nullptr },
	{ ABI_COVER_RESET "; text-align:center",
	  "font-family:Carlito; font-size:12pt; font-weight:bold; color:262626",
	  "@author" },
	{ ABI_COVER_RESET "; text-align:center; margin-top:0.12in",
	  "font-family:Carlito; font-size:10pt; color:595959", "@date" },
	{ nullptr, nullptr, nullptr }
};

static const FV_CoverLine s_coverMotion[] = {
	{ ABI_COVER_RESET "; line-height:0.8in", nullptr, nullptr },
	{ ABI_COVER_RESET "; line-height:0.45in; margin-left:3.4in; "
	  "shading-pattern:1; shading-background-color:2E74B5; "
	  "shading-foreground-color:2E74B5", nullptr, nullptr },
	{ ABI_COVER_RESET "; line-height:0.45in; margin-right:3.4in; "
	  "shading-pattern:1; shading-background-color:B4C7E7; "
	  "shading-foreground-color:B4C7E7", nullptr, nullptr },
	{ ABI_COVER_RESET "; text-align:left; margin-top:1.1in",
	  "font-family:Carlito; font-size:38pt; font-weight:bold; color:262626",
	  "@title" },
	{ ABI_COVER_RESET "; text-align:left; margin-top:0.25in",
	  "font-family:Carlito; font-size:14pt; color:595959", "@subtitle" },
	{ ABI_COVER_RESET "; line-height:1.8in", nullptr, nullptr },
	{ ABI_COVER_RESET "; text-align:left",
	  "font-family:Carlito; font-size:13pt; font-weight:bold; color:262626",
	  "@author" },
	{ ABI_COVER_RESET "; text-align:left; margin-top:0.12in",
	  "font-family:Carlito; font-size:10pt; color:595959", "@date" },
	{ nullptr, nullptr, nullptr }
};

static const FV_CoverLine s_coverSideline[] = {
	{ ABI_COVER_RESET "; " ABI_COVER_SIDELINE "; line-height:1.7in",
	  nullptr, nullptr },
	{ ABI_COVER_RESET "; " ABI_COVER_SIDELINE "; text-align:left",
	  "font-family:Carlito; font-size:40pt; font-weight:bold; color:264478",
	  "@title" },
	{ ABI_COVER_RESET "; " ABI_COVER_SIDELINE "; text-align:left; "
	  "margin-top:0.3in",
	  "font-family:Carlito; font-size:15pt; color:595959", "@subtitle" },
	{ ABI_COVER_RESET "; " ABI_COVER_SIDELINE "; line-height:2.6in",
	  nullptr, nullptr },
	{ ABI_COVER_RESET "; " ABI_COVER_SIDELINE "; text-align:left",
	  "font-family:Carlito; font-size:13pt; font-weight:bold; color:264478",
	  "@author" },
	{ ABI_COVER_RESET "; " ABI_COVER_SIDELINE "; text-align:left; "
	  "margin-top:0.12in",
	  "font-family:Carlito; font-size:10pt; color:595959", "@date" },
	{ nullptr, nullptr, nullptr }
};

static const FV_CoverLine s_coverYearly[] = {
	{ ABI_COVER_RESET "; line-height:0.9in", nullptr, nullptr },
	{ ABI_COVER_RESET "; text-align:center",
	  "font-family:Carlito; font-size:80pt; font-weight:bold; color:D9E2F3",
	  "@year" },
	{ ABI_COVER_RESET "; text-align:center; margin-top:0.15in",
	  "font-family:Carlito; font-size:34pt; font-weight:bold; color:1F4E79",
	  "@title" },
	{ ABI_COVER_RESET "; text-align:center; margin-top:0.3in",
	  "font-family:Carlito; font-size:14pt; color:595959", "@subtitle" },
	{ ABI_COVER_RESET "; line-height:1.9in", nullptr, nullptr },
	{ ABI_COVER_RESET "; text-align:center",
	  "font-family:Carlito; font-size:12pt; font-weight:bold; color:262626",
	  "@author" },
	{ ABI_COVER_RESET "; line-height:0.7in; shading-pattern:1; "
	  "shading-background-color:2E74B5; shading-foreground-color:2E74B5",
	  nullptr, nullptr },
	{ nullptr, nullptr, nullptr }
};


/* ------------------------- Word design batch 1 -------------------------
 * Austin, Badge, Banded and Crop are built from positioned drawing
 * shapes, so they carry FV_CoverShape tables; geometry/fills were
 * measured from the OOXML references (EMU positions -> inches, theme
 * colors resolved: accent1 4472C4, dark2 44546A, light2 E7E6E6). */

/* Austin: light-blue gradient page, bordered white card holding a
 * navy abstract box, title/subtitle, an author line and a thin accent
 * bar under the card. */
static const FV_CoverLine s_coverAustinAbstract[] = {
	{ "text-align:center; margin-top:12pt",
	  "font-family:Carlito; font-size:9pt; color:FFFFFF",
	  "[Draw your reader in with an engaging abstract. It is typically a short summary of the document. When you are ready to add your content, just click here and start typing.]" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverLine s_coverAustinTitle[] = {
	{ "font-size:36pt",
	  "font-family:Carlito; font-size:36pt; color:4472C4", "@title" },
	{ "font-size:16pt; margin-top:4pt",
	  "font-family:Carlito; font-size:16pt; color:44546A", "@subtitle" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverLine s_coverAustinAuthor[] = {
	{ nullptr,
	  "font-family:Carlito; font-size:11pt; color:44546A", "@author" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverShape s_coverAustinShapes[] = {
	{ ABI_COVER_RECT "; frame-page-xpos:0.0965in; frame-page-ypos:0.6215in; "
	  "frame-width:8.075in; frame-height:10.45in; xpos:0.0965in; ypos:0.6215in; "
	  "background-color:DAE3F3; "
	  "fill-gradient:lin:5400000,0:DAE3F3,100000:8FAADC; "
	  "frame-stack-order:1", nullptr },
	{ ABI_COVER_RECT "; frame-page-xpos:3.638in; frame-page-ypos:0.2923in; "
	  "frame-width:3.4in; frame-height:7.7in; xpos:3.638in; ypos:0.2923in; "
	  "background-color:FFFFFF; "
	  "top-style:solid; bot-style:solid; left-style:solid; right-style:solid; "
	  "top-color:747373; bot-color:747373; left-color:747373; right-color:747373; "
	  "top-thickness:1.25pt; bot-thickness:1.25pt; "
	  "left-thickness:1.25pt; right-thickness:1.25pt; "
	  "frame-stack-order:2", nullptr },
	{ ABI_COVER_RECT "; frame-page-xpos:3.762in; frame-page-ypos:8.068in; "
	  "frame-width:3.145in; frame-height:0.13in; xpos:3.762in; ypos:8.068in; "
	  "background-color:4472C4; frame-stack-order:3", nullptr },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:3.762in; frame-page-ypos:0.2923in; "
	  "frame-width:3.145in; frame-height:3.3in; xpos:3.762in; ypos:0.2923in; "
	  "background-color:44546A; bg-style:1; "
	  "xpad-left:0.2in; xpad-right:0.2in; "
	  "ypad-top:0.2in; ypad-bottom:0.2in; "
	  "frame-valign:bottom; frame-stack-order:4",
	  s_coverAustinAbstract },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:3.762in; frame-page-ypos:4.093in; "
	  "frame-width:3.06in; frame-height:2.71in; xpos:3.762in; ypos:4.093in; "
	  "xpad-left:0.1in; xpad-right:0.1in; "
	  "ypad-top:0.05in; ypad-bottom:0.05in; "
	  "frame-valign:top; frame-stack-order:5",
	  s_coverAustinTitle },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:3.762in; frame-page-ypos:7.717in; "
	  "frame-width:3.06in; frame-height:0.294in; xpos:3.762in; ypos:7.717in; "
	  "xpad-left:0.1in; xpad-right:0.1in; "
	  "ypad-top:0.05in; ypad-bottom:0.05in; "
	  "frame-valign:bottom; frame-stack-order:6",
	  s_coverAustinAuthor },
	{ nullptr, nullptr }
};

/* Badge: blue page with a darker left strip, a light-grey seal
 * (DrawingML custGeom scalloped badge) and huge tracked centered
 * title; subtitle/author/company stack at the bottom. */
static const FV_CoverLine s_coverBadgeTitle[] = {
	{ "text-align:center; font-size:80pt",
	  "font-family:Carlito; font-size:80pt; text-transform:uppercase; "
	  "char-spacing:8pt", "@title" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverLine s_coverBadgeMeta[] = {
	{ "text-align:center; margin-top:12pt; font-size:20pt",
	  "font-family:Carlito; font-size:20pt; font-weight:bold; "
	  "text-transform:uppercase; color:44546A; char-spacing:7pt",
	  "@subtitle" },
	{ "text-align:center; margin-top:12pt; font-size:16pt",
	  "font-family:Carlito; font-size:16pt; font-weight:bold; "
	  "color:E7E6E6", "@author" },
	{ "text-align:center; margin-top:36pt; font-size:12pt",
	  "font-family:Carlito; font-size:12pt; font-weight:bold; "
	  "text-transform:uppercase; color:44546A; char-spacing:1pt",
	  "[Company Name] | [Company Address]" },
	{ nullptr, nullptr, nullptr }
};
#define ABI_COVER_BADGE_SEAL \
	"M 1000.0 500.4 C 1000.0 532.4 968.7 561.5 962.1 592.1 " \
	"C 956.3 623.5 974.5 662.8 962.1 691.2 C 950.4 721.0 909.6 735.6 " \
	"892.1 761.8 C 873.9 788.1 876.1 831.0 853.5 853.6 " \
	"C 831.6 876.2 788.6 874.0 761.7 891.5 C 735.4 909.0 720.8 949.7 " \
	"691.7 962.1 C 662.5 973.8 623.9 955.6 591.8 962.1 " \
	"C 561.2 968.0 532.8 1000.0 500.0 1000.0 C 467.9 1000.0 438.8 968.0 " \
	"408.2 962.1 C 376.8 955.6 337.5 973.8 308.3 962.1 " \
	"C 279.2 949.7 264.6 909.0 238.3 891.5 C 212.1 874.0 169.1 876.2 " \
	"146.5 853.6 C 123.9 831.0 126.1 788.1 108.6 761.8 " \
	"C 91.1 735.6 50.3 721.0 37.9 691.2 C 25.5 662.8 44.5 623.5 37.9 592.1 " \
	"C 32.1 561.5 0.0 532.4 0.0 500.4 C 0.0 467.6 32.1 439.2 37.9 408.6 " \
	"C 44.5 376.5 25.5 337.9 37.9 308.8 C 50.3 279.0 91.1 265.1 108.6 238.9 " \
	"C 126.1 211.9 123.9 169.0 146.5 146.4 C 169.1 124.5 212.1 126.7 " \
	"238.3 108.5 C 264.6 91.0 279.2 50.3 308.3 37.9 " \
	"C 337.5 26.2 376.8 44.4 408.2 38.6 C 438.8 32.0 467.9 0.0 500.0 0.0 " \
	"C 532.8 0.0 561.2 32.0 591.8 38.6 C 623.9 44.4 662.5 26.2 691.7 37.9 " \
	"C 720.8 50.3 735.4 91.0 761.7 108.5 C 788.6 126.7 831.6 124.5 " \
	"853.5 146.4 C 876.1 169.0 873.9 211.9 892.1 238.9 " \
	"C 909.6 265.1 950.4 279.0 962.1 308.8 C 974.5 337.9 956.3 376.5 " \
	"962.1 408.6 C 968.7 439.2 1000.0 467.6 1000.0 500.4 Z "
static const FV_CoverShape s_coverBadgeShapes[] = {
	{ ABI_COVER_RECT "; frame-page-xpos:0.1354in; frame-page-ypos:0.6028in; "
	  "frame-width:7.997in; frame-height:10.488in; xpos:0.1354in; ypos:0.6028in; "
	  "background-color:4472C4; frame-stack-order:1", nullptr },
	{ ABI_COVER_RECT "; frame-page-xpos:0.1354in; frame-page-ypos:0.6028in; "
	  "frame-width:0.31in; frame-height:10.488in; xpos:0.1354in; ypos:0.6028in; "
	  "background-color:44546A; frame-stack-order:2", nullptr },
	{ ABI_COVER_RECT "; frame-page-xpos:1.863in; frame-page-ypos:1.35in; "
	  "frame-width:4.87in; frame-height:4.88in; xpos:1.863in; ypos:1.35in; "
	  "background-color:E7E6E6; frame-stack-order:3; "
	  "shape-path:" ABI_COVER_BADGE_SEAL, nullptr },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:0.384in; frame-page-ypos:1.6625in; "
	  "frame-width:7.5in; frame-height:4.4in; xpos:0.384in; ypos:1.6625in; "
	  "xpad-left:0.4in; xpad-right:0.4in; "
	  "ypad-top:0.05in; ypad-bottom:0.05in; "
	  "frame-valign:center; frame-stack-order:4",
	  s_coverBadgeTitle },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:0.384in; frame-page-ypos:9.433in; "
	  "frame-width:7.5in; frame-height:2.26in; xpos:0.384in; ypos:9.433in; "
	  "xpad-left:0.4in; xpad-right:0.4in; "
	  "ypad-top:0.05in; ypad-bottom:0.05in; "
	  "frame-valign:bottom; frame-stack-order:5",
	  s_coverBadgeMeta },
	{ nullptr, nullptr }
};

/* Banded: full-width accent bands top and bottom around a white title
 * band; author/company sit at the bottom of the lower band. */
static const FV_CoverLine s_coverBandedTitle[] = {
	{ "text-align:center; font-size:36pt",
	  "font-family:Carlito; font-size:36pt; text-transform:uppercase; "
	  "color:4472C4", "@title" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverLine s_coverBandedMeta[] = {
	{ "text-align:center; margin-top:6pt; font-size:12pt",
	  "font-family:Carlito; font-size:12pt; color:FFFFFF", "@author" },
	{ "text-align:center; margin-top:6pt; font-size:12pt",
	  "font-family:Carlito; font-size:12pt; text-transform:uppercase; "
	  "color:FFFFFF", "[Company name]  [Company address]" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverShape s_coverBandedShapes[] = {
	{ ABI_COVER_RECT "; frame-page-xpos:0.38in; frame-page-ypos:0.858in; "
	  "frame-width:7.5in; frame-height:1.5in; xpos:0.38in; ypos:0.858in; "
	  "background-color:4472C4; frame-stack-order:1", nullptr },
	{ ABI_COVER_RECT "; frame-page-xpos:0.388in; frame-page-ypos:2.358in; "
	  "frame-width:7.5in; frame-height:2.978in; xpos:0.388in; ypos:2.358in; "
	  "background-color:FFFFFF; xpad-left:0.5in; xpad-right:0.5in; "
	  "ypad-top:0.1in; ypad-bottom:0.1in; "
	  "frame-valign:center; frame-stack-order:2",
	  s_coverBandedTitle },
	{ ABI_COVER_RECT "; frame-page-xpos:0.38in; frame-page-ypos:5.335in; "
	  "frame-width:7.5in; frame-height:5.5in; xpos:0.38in; ypos:5.335in; "
	  "background-color:4472C4; xpad-left:0.5in; xpad-right:0.5in; "
	  "ypad-top:0.8in; ypad-bottom:0.8in; "
	  "frame-valign:bottom; frame-stack-order:3",
	  s_coverBandedMeta },
	{ nullptr, nullptr }
};

/* Crop: light-grey page field with a solid accent block top-left and
 * a matching accent bar bottom-right; subtitle+title top-left of the
 * grey field, author/company right-aligned at the bottom. */
static const FV_CoverLine s_coverCropTitle[] = {
	{ "margin-bottom:12pt; line-height:0.9; font-size:18pt",
	  "font-family:Carlito; font-size:18pt; color:44546A; char-spacing:0.5pt",
	  "@subtitle" },
	{ "line-height:0.9; font-size:48pt",
	  "font-family:Carlito; font-size:48pt; text-transform:uppercase; "
	  "color:44546A; char-spacing:0.5pt", "@title" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverLine s_coverCropMeta[] = {
	{ "margin-bottom:12pt; text-align:right; font-size:18pt",
	  "font-family:Carlito; font-size:18pt; color:44546A; char-spacing:0.5pt",
	  "@author" },
	{ "text-align:right; font-size:14pt",
	  "font-family:Carlito; font-size:14pt; color:44546A; char-spacing:0.5pt",
	  "[Company Name]" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverShape s_coverCropShapes[] = {
	{ ABI_COVER_RECT "; frame-page-xpos:0.134in; frame-page-ypos:0.5965in; "
	  "frame-width:8in; frame-height:10.5in; xpos:0.134in; ypos:0.5965in; "
	  "background-color:E7E6E6; frame-stack-order:1", nullptr },
	{ ABI_COVER_RECT "; frame-page-xpos:0in; frame-page-ypos:0in; "
	  "frame-width:2.89in; frame-height:3.72in; xpos:0in; ypos:0in; "
	  "background-color:4472C4; frame-stack-order:2", nullptr },
	{ ABI_COVER_RECT "; frame-page-xpos:3.1685in; frame-page-ypos:8.003in; "
	  "frame-width:2.865in; frame-height:3.69in; xpos:3.1685in; ypos:8.003in; "
	  "background-color:4472C4; frame-stack-order:3", nullptr },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:0.844in; frame-page-ypos:0.833in; "
	  "frame-width:6.135in; frame-height:2.834in; xpos:0.844in; ypos:0.833in; "
	  "xpad-left:0.5in; xpad-right:0in; "
	  "ypad-top:0.5in; ypad-bottom:0in; "
	  "frame-valign:bottom; frame-stack-order:4",
	  s_coverCropTitle },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:3.158in; frame-page-ypos:9.211in; "
	  "frame-width:4.27in; frame-height:1.646in; xpos:3.158in; ypos:9.211in; "
	  "xpad-left:0in; xpad-right:0.5in; "
	  "ypad-top:0in; ypad-bottom:0.5in; "
	  "frame-valign:bottom; frame-stack-order:5",
	  s_coverCropMeta },
	{ nullptr, nullptr }
};

/* ------------------------- Word design batch 2 -------------------------
 * Facet, Feathered, Filgree, Headiness, Integral, Ion (dark/light),
 * Retrospect, Semaphore, Slice (dark/light), Viewmaster and Whip.
 * Geometry measured from the OOXML references (EMU -> inches on an A4
 * page, 8.27x11.69in).  Designs whose artwork is an embedded raster
 * (Facet's triangle banner, Feathered's plumes, Filgree's flourishes,
 * Integral's photo) are approximated with vector shapes/fills because
 * covers are generated in code and ship no image assets. */

/* Facet: the accent1 pentagon (geometry measured from the OOXML
 * custGeom) with the translucent-white facet texture stretched over
 * the whole band; right-aligned title/subtitle, then a right-aligned
 * abstract block and author/e-mail near the bottom. */
static const FV_CoverLine s_coverFacetTitle[] = {
	{ "text-align:right; font-size:32pt",
	  "font-family:Carlito; font-size:32pt; color:4472C4", "@title" },
	{ "text-align:right; margin-top:2pt; font-size:18pt",
	  "font-family:Carlito; font-size:18pt; color:262626", "@subtitle" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverLine s_coverFacetAbstract[] = {
	{ "text-align:right; font-size:14pt",
	  "font-family:Carlito; font-size:14pt; color:4472C4", "Abstract" },
	{ "text-align:right; margin-top:4pt",
	  "font-family:Carlito; font-size:10pt; color:262626",
	  "[Draw your reader in with an engaging abstract. It is typically a "
	  "short summary of the document. When you are ready to add your "
	  "content, just click here and start typing.]" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverLine s_coverFacetAuthor[] = {
	{ "text-align:right; font-size:14pt",
	  "font-family:Carlito; font-size:14pt; color:262626", "@author" },
	{ "text-align:right; margin-top:2pt",
	  "font-family:Carlito; font-size:9pt; color:595959",
	  "[Email address]" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverShape s_coverFacetShapes[] = {
	/* the real custGeom pentagon: a:path 7312660x1129665 EMU inside the
	 * 7315200x1215391 anchor -> normalized to the 0..1000 box */
	{ ABI_COVER_RECT "; frame-page-xpos:0.135in; frame-page-ypos:0.27in; "
	  "frame-width:8.0in; frame-height:1.33in; xpos:0.135in; ypos:0.27in; "
	  "background-color:4472C4; frame-stack-order:1; "
	  "shape-path:M 0 0 L 1000 0 L 1000 930 L 495 604 L 0 898 Z",
	  nullptr },
	/* the translucent facet texture over the whole band (the original
	 * stretches its blip 7.57% past the right edge) */
	{ ABI_COVER_IMG "; frame-page-xpos:0.135in; frame-page-ypos:0.27in; "
	  "frame-width:8.0in; frame-height:1.33in; xpos:0.135in; ypos:0.27in; "
	  "cover-asset:facet-band; image-fill-rect:0 0 -7574 0; "
	  "frame-stack-order:2", nullptr },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:1.0in; frame-page-ypos:4.55in; "
	  "frame-width:6.3in; frame-height:2.0in; xpos:1.0in; ypos:4.55in; "
	  "xpad-right:0.1in; frame-valign:bottom; frame-stack-order:4",
	  s_coverFacetTitle },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:1.0in; frame-page-ypos:8.18in; "
	  "frame-width:6.3in; frame-height:1.10in; xpos:1.0in; ypos:8.18in; "
	  "xpad-right:0.1in; frame-valign:top; frame-stack-order:5",
	  s_coverFacetAbstract },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:1.0in; frame-page-ypos:9.56in; "
	  "frame-width:6.3in; frame-height:1.0in; xpos:1.0in; ypos:9.56in; "
	  "xpad-right:0.1in; frame-valign:top; frame-stack-order:6",
	  s_coverFacetAuthor },
	{ nullptr, nullptr }
};

/* Feathered: light feather line-art fills the page behind a dark-blue
 * card top-left with a light inner keyline and a pale rule before the
 * title; author/company bottom-right.  (The Word original floats two
 * copies of an embedded feather photo; ours is original line-art.) */
static const FV_CoverLine s_coverFeatheredTitle[] = {
	{ "font-size:39pt",
	  "font-family:Carlito; font-size:39pt; color:E7E6E6", "@title" },
	{ "margin-top:4pt; font-size:20pt",
	  "font-family:Carlito; font-size:20pt; color:E7E6E6; "
	  "char-spacing:1pt", "@subtitle" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverLine s_coverFeatheredMeta[] = {
	{ "margin-bottom:9pt; font-size:18pt",
	  "font-family:Carlito; font-size:18pt; color:44546A; "
	  "char-spacing:1pt", "@author" },
	{ "font-size:18pt",
	  "font-family:Carlito; font-size:18pt; color:44546A; "
	  "char-spacing:1pt; text-transform:uppercase", "[Company Name]" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverShape s_coverFeatheredShapes[] = {
	{ ABI_COVER_IMG "; frame-page-xpos:0.125in; frame-page-ypos:0.595in; "
	  "frame-width:8.02in; frame-height:10.5in; xpos:0.125in; ypos:0.595in; "
	  "cover-asset:feathers; frame-stack-order:0", nullptr },
	{ ABI_COVER_RECT "; frame-page-xpos:0.125in; frame-page-ypos:0.595in; "
	  "frame-width:5.33in; frame-height:6.48in; xpos:0.125in; ypos:0.595in; "
	  "background-color:33569F; frame-stack-order:1", nullptr },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:0.325in; frame-page-ypos:0.81in; "
	  "frame-width:5.13in; frame-height:6.06in; xpos:0.325in; ypos:0.81in; "
	  "top-style:solid; bot-style:solid; left-style:solid; "
	  "right-style:solid; top-color:E7E6E6; bot-color:E7E6E6; "
	  "left-color:E7E6E6; right-color:E7E6E6; "
	  "top-thickness:1.5pt; bot-thickness:1.5pt; "
	  "left-thickness:1.5pt; right-thickness:1.5pt; "
	  "frame-stack-order:2", nullptr },
	{ ABI_COVER_RECT "; frame-page-xpos:0.88in; frame-page-ypos:5.14in; "
	  "frame-width:4.05in; frame-height:0.035in; xpos:0.88in; ypos:5.14in; "
	  "background-color:E7E6E6; frame-stack-order:3", nullptr },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:3.51in; frame-page-ypos:4.63in; "
	  "frame-width:4.27in; frame-height:3.89in; xpos:3.51in; ypos:4.63in; "
	  "xpad-left:0.1in; frame-valign:top; frame-stack-order:4",
	  s_coverFeatheredTitle },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:3.51in; frame-page-ypos:8.58in; "
	  "frame-width:4.27in; frame-height:1.65in; xpos:3.51in; ypos:8.58in; "
	  "xpad-left:0.1in; frame-valign:top; frame-stack-order:5",
	  s_coverFeatheredMeta },
	{ nullptr, nullptr }
};

/* Filgree: centered layout - flourish ornaments (lozenge motifs stand
 * in for the Word artwork), an accent rule above and below the title,
 * then date/company centered near the bottom of the page. */
static const FV_CoverLine s_coverFilgree[] = {
	{ ABI_COVER_RESET "; line-height:1.5in", nullptr, nullptr },
	{ ABI_COVER_RESET "; text-align:center; "
	  "top-style:solid; top-color:4472C4; top-thickness:0.75pt; "
	  "bot-style:solid; bot-color:4472C4; bot-thickness:0.75pt",
	  "font-family:Carlito; font-size:40pt; color:4472C4; "
	  "text-transform:uppercase", "@title" },
	{ ABI_COVER_RESET "; text-align:center; margin-top:4pt",
	  "font-family:Carlito; font-size:14pt; color:4472C4", "@subtitle" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverLine s_coverFilgreeMeta[] = {
	{ "text-align:center; margin-bottom:2pt; font-size:14pt",
	  "font-family:Carlito; font-size:14pt; color:4472C4; "
	  "text-transform:uppercase", "@date" },
	{ "text-align:center",
	  "font-family:Carlito; font-size:11pt; color:4472C4; "
	  "text-transform:uppercase", "[Company name]" },
	{ "text-align:center",
	  "font-family:Carlito; font-size:11pt; color:4472C4",
	  "[Company address]" },
	{ nullptr, nullptr, nullptr }
};
/* The Word original places two embedded flourish ornaments (centred
 * above the title rule, plus a small sprig at the left under the
 * subtitle); ours are original bundled art in the same spots. */
static const FV_CoverShape s_coverFilgreeShapes[] = {
	{ ABI_COVER_IMG "; frame-page-xpos:3.36in; frame-page-ypos:0.55in; "
	  "frame-width:1.55in; frame-height:0.82in; xpos:3.36in; ypos:0.55in; "
	  "cover-asset:filgree; frame-stack-order:1", nullptr },
	{ ABI_COVER_IMG "; frame-page-xpos:0.9in; frame-page-ypos:3.1in; "
	  "frame-width:0.83in; frame-height:0.52in; xpos:0.9in; ypos:3.1in; "
	  "cover-asset:filgree-small; frame-stack-order:2", nullptr },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:0.55in; frame-page-ypos:9.94in; "
	  "frame-width:7.17in; frame-height:0.61in; xpos:0.55in; ypos:9.94in; "
	  "frame-valign:top; frame-stack-order:3",
	  s_coverFilgreeMeta },
	{ nullptr, nullptr }
};

/* Headiness: tall italic black masthead with a thin vertical rule at
 * its left; italic author/company lines rest on the bottom margin. */
static const FV_CoverLine s_coverHeadinessTitle[] = {
	{ "font-size:60pt; margin-bottom:14pt",
	  "font-family:Carlito; font-size:60pt; font-style:italic; "
	  "color:262626; text-transform:uppercase", "@title" },
	{ "font-size:18pt",
	  "font-family:Carlito; font-size:18pt; font-style:italic; "
	  "color:262626", "@subtitle" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverLine s_coverHeadinessMeta[] = {
	{ "margin-bottom:24pt; font-size:16pt",
	  "font-family:Carlito; font-size:16pt; font-style:italic; "
	  "color:262626", "@author" },
	{ "font-size:13pt",
	  "font-family:Carlito; font-size:13pt; font-style:italic; "
	  "color:262626", "[Company Name]  |  [Company Address]" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverShape s_coverHeadinessShapes[] = {
	{ ABI_COVER_RECT "; frame-page-xpos:0.826in; frame-page-ypos:1.75in; "
	  "frame-width:0.028in; frame-height:1.69in; xpos:0.826in; ypos:1.75in; "
	  "background-color:262626; frame-stack-order:1", nullptr },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:0.83in; frame-page-ypos:1.75in; "
	  "frame-width:6.05in; frame-height:2.98in; xpos:0.83in; ypos:1.75in; "
	  "xpad-left:0.35in; frame-valign:top; frame-stack-order:2",
	  s_coverHeadinessTitle },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:0.83in; frame-page-ypos:8.7in; "
	  "frame-width:6.05in; frame-height:2.0in; xpos:0.83in; ypos:8.7in; "
	  "xpad-left:0.15in; frame-valign:bottom; frame-stack-order:3",
	  s_coverHeadinessMeta },
	{ nullptr, nullptr }
};

/* Integral: a centred portrait photo (a stylized landscape - the Word
 * original's cypress-road JPEG is non-redistributable, see LIC01) and
 * a narrow right-hand column holding the abstract and author/course
 * metadata.  The original shows no title text on page one. */
static const FV_CoverLine s_coverIntegralAside[] = {
	{ "font-size:13pt",
	  "font-family:Carlito; font-size:13pt; color:ED7D31; "
	  "text-transform:uppercase", "Abstract" },
	{ "margin-top:4pt; margin-bottom:10pt",
	  "font-family:Carlito; font-size:10pt; color:262626",
	  "[Draw your reader in with an engaging abstract. It is typically a "
	  "short summary of the document. When you are ready to add your "
	  "content, just click here and start typing.]" },
	{ "margin-bottom:4pt; font-size:13pt",
	  "font-family:Carlito; font-size:13pt; color:ED7D31", "@author" },
	{ "font-size:11pt",
	  "font-family:Carlito; font-size:11pt; color:262626",
	  "[Course title]" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverShape s_coverIntegralShapes[] = {
	{ ABI_COVER_IMG "; frame-page-xpos:2.85in; frame-page-ypos:4.1in; "
	  "frame-width:3.36in; frame-height:4.19in; xpos:2.85in; ypos:4.1in; "
	  "cover-asset:integral; frame-stack-order:1", nullptr },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:6.45in; frame-page-ypos:6.9in; "
	  "frame-width:1.3in; frame-height:3.9in; xpos:6.45in; ypos:6.9in; "
	  "frame-valign:top; frame-stack-order:3",
	  s_coverIntegralAside },
	{ nullptr, nullptr }
};

/* Ion (dark and light): a small accent year-tag at the top-right
 * margin and the same title/subtitle/author stack - dark theme puts a
 * big dk2 panel with a bowed bottom edge over the top two-thirds. */
static const FV_CoverLine s_coverIonYear[] = {
	{ "text-align:right; font-size:12pt",
	  "font-family:Carlito; font-size:12pt; color:FFFFFF", "@year" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverLine s_coverIonDarkMeta[] = {
	{ "font-size:14pt; margin-bottom:2pt",
	  "font-family:Carlito; font-size:14pt; color:4472C4; "
	  "text-transform:uppercase", "@subtitle" },
	{ "font-size:12pt",
	  "font-family:Carlito; font-size:12pt; color:5B9BD5; "
	  "text-transform:uppercase", "@author" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverLine s_coverIonDarkCompany[] = {
	{ "text-align:center",
	  "font-family:Carlito; font-size:9pt; color:262626; "
	  "text-transform:uppercase",
	  "[Company name]   |   [Company address]" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverLine s_coverIonDarkTitle[] = {
	{ "font-size:36pt",
	  "font-family:Carlito; font-size:36pt; color:FFFFFF", "@title" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverShape s_coverIonDarkShapes[] = {
	{ ABI_COVER_RECT "; frame-page-xpos:0.385in; frame-page-ypos:0.526in; "
	  "frame-width:7.5in; frame-height:7.73in; xpos:0.385in; ypos:0.526in; "
	  "background-color:44546A; frame-stack-order:1; "
	  "shape-path:M 0 0 L 1000 0 L 1000 940 C 660 1010 340 1010 0 940 Z",
	  nullptr },
	{ ABI_COVER_RECT "; frame-page-xpos:0.385in; frame-page-ypos:0.526in; "
	  "frame-width:7.5in; frame-height:7.73in; xpos:0.385in; ypos:0.526in; "
	  "background-color:FFFFFF; fill-alpha:0.30; frame-stack-order:2; "
	  "shape-path:M 0 955 C 340 1015 660 1015 1000 955 "
	  "L 1000 975 C 660 1040 340 1040 0 975 Z",
	  nullptr },
	{ ABI_COVER_RECT "; frame-page-xpos:6.62in; frame-page-ypos:0.27in; "
	  "frame-width:0.65in; frame-height:1.08in; xpos:6.62in; ypos:0.27in; "
	  "background-color:4472C4; "
	  "xpad-right:0.08in; ypad-bottom:0.08in; "
	  "frame-valign:bottom; frame-stack-order:3",
	  s_coverIonYear },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:0.9in; frame-page-ypos:5.7in; "
	  "frame-width:6.0in; frame-height:1.3in; xpos:0.9in; ypos:5.7in; "
	  "frame-valign:bottom; frame-stack-order:4",
	  s_coverIonDarkTitle },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:0.99in; frame-page-ypos:9.24in; "
	  "frame-width:6.29in; frame-height:0.53in; xpos:0.99in; ypos:9.24in; "
	  "frame-valign:top; frame-stack-order:5",
	  s_coverIonDarkMeta },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:0.99in; frame-page-ypos:10.9in; "
	  "frame-width:6.29in; frame-height:0.3in; xpos:0.99in; ypos:10.9in; "
	  "frame-valign:bottom; frame-stack-order:6",
	  s_coverIonDarkCompany },
	{ nullptr, nullptr }
};

static const FV_CoverLine s_coverIonLightTitle[] = {
	{ "font-size:36pt; margin-bottom:2pt",
	  "font-family:Carlito; font-size:36pt; color:4472C4", "@title" },
	{ "font-size:14pt; margin-bottom:4pt",
	  "font-family:Carlito; font-size:14pt; color:7CAFDD; "
	  "text-transform:uppercase", "@subtitle" },
	{ "font-size:12pt",
	  "font-family:Carlito; font-size:12pt; color:5B9BD5; "
	  "text-transform:uppercase", "@author" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverShape s_coverIonLightShapes[] = {
	{ ABI_COVER_RECT "; frame-page-xpos:6.62in; frame-page-ypos:0.27in; "
	  "frame-width:0.65in; frame-height:1.08in; xpos:6.62in; ypos:0.27in; "
	  "background-color:4472C4; "
	  "xpad-right:0.08in; ypad-bottom:0.08in; "
	  "frame-valign:bottom; frame-stack-order:1",
	  s_coverIonYear },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:1.48in; frame-page-ypos:6.31in; "
	  "frame-width:5.13in; frame-height:1.6in; xpos:1.48in; ypos:6.31in; "
	  "frame-valign:top; frame-stack-order:2",
	  s_coverIonLightTitle },
	{ nullptr, nullptr }
};

/* Retrospect: huge centred title with a hairline rule under it and a
 * centred subtitle; the bottom of the page carries a thin accent bar
 * over a deep orange band holding the author/company block. */
static const FV_CoverLine s_coverRetrospectTitle[] = {
	{ "text-align:center; font-size:54pt",
	  "font-family:Carlito; font-size:54pt; color:404040", "@title" },
	{ "text-align:center; margin-top:6pt; font-size:18pt; "
	  "top-style:solid; top-color:A6A6A6; top-thickness:0.75pt",
	  "font-family:Carlito; font-size:18pt; color:595959; "
	  "text-transform:uppercase", "@subtitle" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverLine s_coverRetrospectMeta[] = {
	{ "margin-bottom:6pt; font-size:16pt",
	  "font-family:Carlito; font-size:16pt; color:FFFFFF", "@author" },
	{ "font-size:12pt",
	  "font-family:Carlito; font-size:12pt; color:FFFFFF; "
	  "text-transform:uppercase", "[Company name]  |  [Company address]" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverShape s_coverRetrospectShapes[] = {
	{ ABI_COVER_TXTBOX "; frame-page-xpos:1.635in; frame-page-ypos:0.845in; "
	  "frame-width:5.0in; frame-height:8.0in; xpos:1.635in; ypos:0.845in; "
	  "xpad-left:0.15in; xpad-right:0.15in; "
	  "frame-valign:center; frame-stack-order:1",
	  s_coverRetrospectTitle },
	{ ABI_COVER_RECT "; frame-page-xpos:0.385in; frame-page-ypos:8.0in; "
	  "frame-width:7.5in; frame-height:0.157in; xpos:0.385in; ypos:8.0in; "
	  "background-color:4472C4; frame-stack-order:2", nullptr },
	{ ABI_COVER_RECT "; frame-page-xpos:0.385in; frame-page-ypos:8.135in; "
	  "frame-width:7.5in; frame-height:2.0in; xpos:0.385in; ypos:8.135in; "
	  "background-color:ED7D31; "
	  "xpad-left:0.25in; ypad-bottom:0.35in; "
	  "frame-valign:bottom; frame-stack-order:3",
	  s_coverRetrospectMeta },
	{ nullptr, nullptr }
};

/* Semaphore: a tall orange marker bar down the left edge with a small
 * accent square at its foot; right-aligned date, title/subtitle and
 * author/company blocks stack down the right side. */
static const FV_CoverLine s_coverSemaphoreDate[] = {
	{ "text-align:right; font-size:20pt",
	  "font-family:Carlito; font-size:20pt; color:323E4F; "
	  "text-transform:uppercase", "@date" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverLine s_coverSemaphoreTitle[] = {
	{ "text-align:right; font-size:26pt",
	  "font-family:Carlito; font-size:26pt; color:323E4F; "
	  "text-transform:uppercase", "@title" },
	{ "text-align:right; margin-top:2pt; font-size:18pt",
	  "font-family:Carlito; font-size:18pt; color:44546A", "@subtitle" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverLine s_coverSemaphoreMeta[] = {
	{ "text-align:right; margin-bottom:4pt; font-size:14pt",
	  "font-family:Carlito; font-size:14pt; color:262626; "
	  "text-transform:uppercase", "@author" },
	{ "text-align:right; font-size:10pt",
	  "font-family:Carlito; font-size:10pt; color:262626; "
	  "text-transform:uppercase", "[Company name]" },
	{ "text-align:right; margin-top:1pt; font-size:10pt",
	  "font-family:Carlito; font-size:10pt; color:262626",
	  "[Company address]" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverShape s_coverSemaphoreShapes[] = {
	{ ABI_COVER_RECT "; frame-page-xpos:0.372in; frame-page-ypos:0.845in; "
	  "frame-width:0.25in; frame-height:9.6in; xpos:0.372in; ypos:0.845in; "
	  "background-color:ED7D31; frame-stack-order:1", nullptr },
	{ ABI_COVER_RECT "; frame-page-xpos:0.372in; frame-page-ypos:10.6in; "
	  "frame-width:0.25in; frame-height:0.25in; xpos:0.372in; ypos:10.6in; "
	  "background-color:4472C4; frame-stack-order:2", nullptr },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:1.24in; frame-page-ypos:1.06in; "
	  "frame-width:4.0in; frame-height:4.0in; xpos:1.24in; ypos:1.06in; "
	  "frame-valign:bottom; frame-stack-order:3",
	  s_coverSemaphoreDate },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:1.24in; frame-page-ypos:5.32in; "
	  "frame-width:6.29in; frame-height:0.9in; xpos:1.24in; ypos:5.32in; "
	  "frame-valign:top; frame-stack-order:4",
	  s_coverSemaphoreTitle },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:1.24in; frame-page-ypos:9.79in; "
	  "frame-width:6.29in; frame-height:0.71in; xpos:1.24in; ypos:9.79in; "
	  "frame-valign:top; frame-stack-order:5",
	  s_coverSemaphoreMeta },
	{ nullptr, nullptr }
};

/* Slice (dark and light): dark theme fills the page with a dk2
 * gradient panel and bottom-left white title; light theme is airy -
 * title/subtitle at the top margin and school/course right-aligned at
 * the bottom margin.  Both carry the faint "slice" fan of concentric
 * arcs. */
static const FV_CoverLine s_coverSliceDarkTitle[] = {
	{ "font-size:32pt",
	  "font-family:Carlito; font-size:32pt; color:FFFFFF; "
	  "text-transform:uppercase", "@title" },
	{ "margin-top:4pt; font-size:18pt",
	  "font-family:Carlito; font-size:18pt; color:4472C4", "@subtitle" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverShape s_coverSliceDarkShapes[] = {
	{ ABI_COVER_RECT "; frame-page-xpos:0.385in; frame-page-ypos:0.845in; "
	  "frame-width:7.5in; frame-height:10.0in; xpos:0.385in; ypos:0.845in; "
	  "background-color:44546A; "
	  "fill-gradient:lin:6120000,0:6E7C97,100000:3B4551; "
	  "frame-stack-order:1", nullptr },
	{ ABI_COVER_RECT "; frame-page-xpos:0.385in; frame-page-ypos:0.845in; "
	  "frame-width:7.5in; frame-height:10.0in; xpos:0.385in; ypos:0.845in; "
	  "background-color:FFFFFF; fill-alpha:0.07; frame-stack-order:2; "
	  "shape-path:M 0 0 L 720 0 C 720 400 400 720 0 720 Z",
	  nullptr },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:0.4in; frame-page-ypos:6.9in; "
	  "frame-width:7.0in; frame-height:2.1in; xpos:0.4in; ypos:6.9in; "
	  "xpad-left:0.2in; frame-valign:bottom; frame-stack-order:3",
	  s_coverSliceDarkTitle },
	{ nullptr, nullptr }
};

static const FV_CoverLine s_coverSliceLightTitle[] = {
	{ "font-size:34pt",
	  "font-family:Carlito; font-size:34pt; color:44546A; "
	  "text-transform:uppercase", "@title" },
	{ "margin-top:4pt; font-size:18pt",
	  "font-family:Carlito; font-size:18pt; color:4472C4", "@subtitle" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverLine s_coverSliceLightMeta[] = {
	{ "text-align:right; font-size:18pt",
	  "font-family:Carlito; font-size:18pt; color:4472C4", "[School]" },
	{ "text-align:right; margin-top:2pt; font-size:18pt",
	  "font-family:Carlito; font-size:18pt; color:4472C4",
	  "[Course title]" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverShape s_coverSliceLightShapes[] = {
	{ ABI_COVER_RECT "; frame-page-xpos:1.82in; frame-page-ypos:3.5in; "
	  "frame-width:6.0in; frame-height:6.23in; xpos:1.82in; ypos:3.5in; "
	  "background-color:E7E6E6; fill-alpha:0.5; frame-stack-order:1; "
	  "shape-path:M 0 0 L 1000 0 C 1000 540 540 1000 0 1000 Z",
	  nullptr },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:0.885in; frame-page-ypos:0.75in; "
	  "frame-width:6.5in; frame-height:1.1in; xpos:0.885in; ypos:0.75in; "
	  "frame-valign:top; frame-stack-order:2",
	  s_coverSliceLightTitle },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:0.885in; frame-page-ypos:10.28in; "
	  "frame-width:6.5in; frame-height:0.8in; xpos:0.885in; ypos:10.28in; "
	  "frame-valign:bottom; frame-stack-order:3",
	  s_coverSliceLightMeta },
	{ nullptr, nullptr }
};

/* Viewmaster: near-full-page black panel with a grey left edge strip;
 * white title/subtitle at mid-page and white author/company low. */
static const FV_CoverLine s_coverViewmasterTitle[] = {
	{ "font-size:42pt; margin-bottom:6pt",
	  "font-family:Carlito; font-size:42pt; color:FFFFFF", "@title" },
	{ "font-size:14pt",
	  "font-family:Carlito; font-size:14pt; color:FFFFFF", "@subtitle" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverLine s_coverViewmasterMeta[] = {
	{ "margin-bottom:6pt; font-size:16pt",
	  "font-family:Carlito; font-size:16pt; color:FFFFFF", "@author" },
	{ "font-size:9pt",
	  "font-family:Carlito; font-size:9pt; color:FFFFFF; "
	  "text-transform:uppercase", "[Company name]   [Company address]" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverShape s_coverViewmasterShapes[] = {
	{ ABI_COVER_RECT "; frame-page-xpos:0.385in; frame-page-ypos:0.845in; "
	  "frame-width:0.25in; frame-height:10.0in; xpos:0.385in; ypos:0.845in; "
	  "background-color:808080; frame-stack-order:1", nullptr },
	{ ABI_COVER_RECT "; frame-page-xpos:0.635in; frame-page-ypos:0.845in; "
	  "frame-width:7.25in; frame-height:10.0in; xpos:0.635in; ypos:0.845in; "
	  "background-color:000000; frame-stack-order:2", nullptr },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:0.95in; frame-page-ypos:4.6in; "
	  "frame-width:6.6in; frame-height:1.5in; xpos:0.95in; ypos:4.6in; "
	  "xpad-left:0.15in; frame-valign:bottom; frame-stack-order:3",
	  s_coverViewmasterTitle },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:0.635in; frame-page-ypos:8.68in; "
	  "frame-width:7.25in; frame-height:1.7in; xpos:0.635in; ypos:8.68in; "
	  "xpad-left:0.32in; frame-valign:top; frame-stack-order:4",
	  s_coverViewmasterMeta },
	{ nullptr, nullptr }
};

/* Whip: a thin dark vertical bar hugs the left edge, an accent
 * home-plate tag carries the date, a spray of fine strokes whips off
 * the bar mid-page, and title/author sit on the right. */
static const FV_CoverLine s_coverWhipDate[] = {
	{ "text-align:right; font-size:14pt",
	  "font-family:Carlito; font-size:14pt; color:FFFFFF", "@date" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverLine s_coverWhipTitle[] = {
	{ "font-size:36pt; margin-bottom:2pt",
	  "font-family:Carlito; font-size:36pt; color:262626", "@title" },
	{ "font-size:18pt",
	  "font-family:Carlito; font-size:18pt; color:262626", "@subtitle" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverLine s_coverWhipMeta[] = {
	{ "font-size:13pt",
	  "font-family:Carlito; font-size:13pt; color:4472C4", "@author" },
	{ "margin-top:2pt; font-size:10pt",
	  "font-family:Carlito; font-size:10pt; color:262626; "
	  "text-transform:uppercase", "[Company name]" },
	{ nullptr, nullptr, nullptr }
};
static const FV_CoverShape s_coverWhipShapes[] = {
	{ ABI_COVER_RECT "; frame-page-xpos:0.33in; frame-page-ypos:0.855in; "
	  "frame-width:0.213in; frame-height:9.98in; xpos:0.33in; ypos:0.855in; "
	  "background-color:44546A; frame-stack-order:1", nullptr },
	{ ABI_COVER_RECT "; frame-page-xpos:0.33in; frame-page-ypos:2.46in; "
	  "frame-width:2.4in; frame-height:0.6in; xpos:0.33in; ypos:2.46in; "
	  "background-color:4472C4; xpad-right:0.5in; xpad-left:0.15in; "
	  "frame-valign:center; frame-stack-order:2; "
	  "shape-path:M 0 0 L 750 0 L 1000 500 L 750 1000 L 0 1000 Z",
	  s_coverWhipDate },
	/* the whip swoosh: the original group's 22 thin custGeom strokes,
	 * merged into two multi-subpath frames by fill alpha (all
	 * normalized into the group's 2.4x9.98in anchor box) */
	{ ABI_COVER_RECT "; frame-page-xpos:0.331in; frame-page-ypos:0.855in; "
	  "frame-width:2.4in; frame-height:9.98in; xpos:0.331in; ypos:0.855in; "
	  "background-color:44546A; fill-alpha:0.2; frame-stack-order:3; "
	  "shape-path:M 54 569 L 84 596 L 116 622 L 145 643 L 145 647 L 111 623 "
	  "L 84 601 L 59 578 L 54 569 Z M 150 646 L 155 649 L 176 662 L 200 675 "
	  "L 235 693 L 228 693 L 194 676 L 171 663 L 150 650 L 150 646 Z "
	  "M 37 549 L 48 562 L 51 570 L 50 569 L 37 554 L 37 549 Z "
	  "M 51 570 L 59 578 L 67 593 L 77 607 L 91 622 L 106 638 L 126 653 "
	  "L 140 663 L 155 672 L 163 680 L 166 682 L 154 676 L 137 665 L 120 653 "
	  "L 101 638 L 85 623 L 72 607 L 61 589 L 51 570 Z "
	  "M 171 681 L 195 693 L 189 693 L 179 687 L 171 681 Z "
	  "M 48 562 L 54 568 L 54 569 L 59 578 L 51 570 L 48 562 Z "
	  "M 435 510 L 435 510 L 407 516 L 380 523 L 354 531 L 329 538 L 297 548 "
	  "L 268 559 L 241 570 L 217 581 L 196 593 L 177 605 L 164 617 L 154 629 "
	  "L 150 642 L 150 646 L 145 643 L 145 642 L 150 629 L 160 617 L 173 604 "
	  "L 192 592 L 213 581 L 239 569 L 265 558 L 296 548 L 328 538 L 352 530 "
	  "L 379 523 L 406 516 L 435 510 Z "
	  "M 145 647 L 149 650 L 150 650 L 153 661 L 160 670 L 168 680 L 171 681 "
	  "L 160 675 L 155 672 L 148 661 L 145 654 L 145 647 Z "
	  "M 166 682 L 188 693 L 183 693 L 166 682 Z "
	  "M 145 643 L 150 646 L 150 650 L 149 650 L 145 647 L 145 643 Z "
	  "M 155 672 L 160 675 L 171 681 L 179 687 L 189 693 L 188 693 L 166 682 "
	  "L 163 680 L 155 672 Z",
	  nullptr },
	{ ABI_COVER_RECT "; frame-page-xpos:0.331in; frame-page-ypos:0.855in; "
	  "frame-width:2.4in; frame-height:9.98in; xpos:0.331in; ypos:0.855in; "
	  "background-color:44546A; frame-stack-order:4; "
	  "shape-path:M 168 681 L 197 708 L 229 734 L 257 754 L 257 758 "
	  "L 223 734 L 197 713 L 173 690 L 168 681 Z "
	  "M 261 757 L 267 760 L 288 773 L 310 786 L 345 804 L 339 804 L 304 786 "
	  "L 283 774 L 262 761 L 261 757 Z "
	  "M 64 462 L 64 462 L 65 475 L 66 489 L 73 517 L 81 544 L 92 572 "
	  "L 106 599 L 124 626 L 142 650 L 162 674 L 166 683 L 164 681 L 140 654 "
	  "L 120 627 L 103 599 L 90 572 L 79 544 L 71 517 L 66 489 L 64 475 "
	  "L 64 462 Z "
	  "M 188 533 L 188 533 L 181 544 L 174 556 L 166 579 L 160 602 L 158 626 "
	  "L 160 649 L 166 672 L 168 681 L 168 681 L 162 674 L 161 672 L 156 649 "
	  "L 155 626 L 158 602 L 164 579 L 174 556 L 180 544 L 188 533 Z "
	  "M 166 683 L 173 690 L 181 705 L 190 719 L 204 734 L 220 749 L 238 764 "
	  "L 252 773 L 268 783 L 276 790 L 277 792 L 267 786 L 249 775 L 233 764 "
	  "L 214 749 L 200 734 L 186 719 L 174 701 L 166 683 Z "
	  "M 283 792 L 307 804 L 300 804 L 291 798 L 283 792 Z "
	  "M 162 674 L 168 681 L 168 681 L 173 690 L 166 683 L 162 674 Z "
	  "M 542 623 L 542 623 L 514 630 L 487 637 L 462 644 L 437 651 L 406 661 "
	  "L 378 672 L 351 682 L 328 693 L 307 705 L 289 717 L 276 729 L 267 741 "
	  "L 262 753 L 261 757 L 257 754 L 257 753 L 262 741 L 272 728 L 286 716 "
	  "L 304 705 L 325 693 L 349 682 L 375 671 L 404 661 L 436 651 L 461 644 "
	  "L 487 637 L 513 630 L 542 623 Z "
	  "M 257 758 L 261 761 L 262 761 L 265 772 L 271 781 L 281 790 L 283 792 "
	  "L 272 786 L 268 783 L 260 772 L 257 765 L 257 758 Z "
	  "M 277 792 L 299 804 L 294 804 L 277 792 Z "
	  "M 257 754 L 261 757 L 262 761 L 261 761 L 257 758 L 257 754 Z "
	  "M 268 783 L 272 786 L 283 792 L 291 798 L 300 804 L 299 804 L 277 792 "
	  "L 276 790 L 268 783 Z",
	  nullptr },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:3.47in; frame-page-ypos:2.05in; "
	  "frame-width:4.0in; frame-height:1.17in; xpos:3.47in; ypos:2.05in; "
	  "frame-valign:top; frame-stack-order:5",
	  s_coverWhipTitle },
	{ ABI_COVER_TXTBOX "; frame-page-xpos:3.47in; frame-page-ypos:10.29in; "
	  "frame-width:4.0in; frame-height:0.5in; xpos:3.47in; ypos:10.29in; "
	  "frame-valign:top; frame-stack-order:6",
	  s_coverWhipMeta },
	{ nullptr, nullptr }
};

/* Shape-driven presets still want a leading spacer paragraph so the
 * anchored frames have a cover block to hang from; everything else is
 * inside the shapes. */
static const FV_CoverLine s_coverSpacerOnly[] = {
	{ ABI_COVER_RESET "; line-height:0.1in", nullptr, nullptr },
	{ nullptr, nullptr, nullptr }
};

static const FV_CoverPreset s_coverPresets[] = {
	{ "frame",      "Frame",        s_coverFrame,       nullptr },
	{ "motion",     "Motion",       s_coverMotion,      nullptr },
	{ "sideline",   "Sideline",     s_coverSideline,    nullptr },
	{ "yearly",     "Yearly",       s_coverYearly,      nullptr },
	{ "austin",     "Austin",       s_coverSpacerOnly,  s_coverAustinShapes },
	{ "badge",      "Badge",        s_coverSpacerOnly,  s_coverBadgeShapes },
	{ "banded",     "Banded",       s_coverSpacerOnly,  s_coverBandedShapes },
	{ "crop",       "Crop",         s_coverSpacerOnly,  s_coverCropShapes },
	{ "facet",      "Facet",        s_coverSpacerOnly,  s_coverFacetShapes },
	{ "feathered",  "Feathered",    s_coverSpacerOnly,  s_coverFeatheredShapes },
	{ "filgree",    "Filgree",      s_coverFilgree,     s_coverFilgreeShapes },
	{ "headiness",  "Headiness",    s_coverSpacerOnly,  s_coverHeadinessShapes },
	{ "integral",   "Integral",     s_coverSpacerOnly,  s_coverIntegralShapes },
	{ "ion-dark",   "Ion (Dark)",   s_coverSpacerOnly,  s_coverIonDarkShapes },
	{ "ion-light",  "Ion (Light)",  s_coverSpacerOnly,  s_coverIonLightShapes },
	{ "retrospect", "Retrospect",   s_coverSpacerOnly,  s_coverRetrospectShapes },
	{ "semaphore",  "Semaphore",    s_coverSpacerOnly,  s_coverSemaphoreShapes },
	{ "slice-dark", "Slice (Dark)", s_coverSpacerOnly,  s_coverSliceDarkShapes },
	{ "slice-light","Slice (Light)",s_coverSpacerOnly,  s_coverSliceLightShapes },
	{ "viewmaster", "Viewmaster",   s_coverSpacerOnly,  s_coverViewmasterShapes },
	{ "whip",       "Whip",         s_coverSpacerOnly,  s_coverWhipShapes },
	{ nullptr, nullptr, nullptr, nullptr }
};

static const FV_CoverPreset * _coverPresetById(const char * szId)
{
	for(const FV_CoverPreset * p = s_coverPresets; p->szId; p++)
	{
		if(szId && 0 == strcmp(szId, p->szId))
		{
			return p;
		}
	}
	return s_coverPresets;
}

static void _coverParseProps(PP_PropertyVector & props, const char * s)
{
	if(!s)
	{
		return;
	}
	std::string str(s);
	size_t pos = 0;
	while(pos <= str.size())
	{
		size_t semi = str.find(';', pos);
		std::string pair = str.substr(pos, semi == std::string::npos
									  ? std::string::npos : semi - pos);
		size_t colon = pair.find(':');
		if(colon != std::string::npos)
		{
			std::string name = pair.substr(0, colon);
			std::string val = pair.substr(colon + 1);
			size_t b = name.find_first_not_of(" \t");
			size_t e = name.find_last_not_of(" \t");
			name = (b == std::string::npos) ? "" : name.substr(b, e - b + 1);
			b = val.find_first_not_of(" \t");
			e = val.find_last_not_of(" \t");
			val = (b == std::string::npos) ? "" : val.substr(b, e - b + 1);
			if(!name.empty())
			{
				props.push_back(name);
				props.push_back(val);
			}
		}
		if(semi == std::string::npos)
		{
			break;
		}
		pos = semi + 1;
	}
}

/* Expand the @title/@author/@date/@year/@subtitle tokens a cover line
 * may carry; plain strings pass through unchanged. */
static std::string _coverLineText(const char * szText,
								  const std::string & sTitle,
								  const std::string & sAuthor,
								  const char * szDate)
{
	if(0 == strcmp(szText, "@title"))
	{
		return sTitle;
	}
	if(0 == strcmp(szText, "@author"))
	{
		return sAuthor;
	}
	if(0 == strcmp(szText, "@date"))
	{
		return szDate;
	}
	if(0 == strcmp(szText, "@year"))
	{
		size_t len = strlen(szDate);  // NOSONAR cpp:S5813 — audited safe: argument is terminated by construction
		return len >= 4 ? szDate + len - 4 : szDate;
	}
	if(0 == strcmp(szText, "@subtitle"))
	{
		return "Document Subtitle";
	}
	return szText;
}

/* Pull the pseudo-prop "cover-asset:<id>" out of a shape's frame
 * props: it names a bundled artwork blob the frame paints as its
 * picture fill.  It never reaches the strux (it isn't a real
 * property). */
static std::string _coverTakeAsset(PP_PropertyVector & props)
{
	for(size_t i = 0; i + 1 < props.size(); ++i)
	{
		if(props[i] == "cover-asset")
		{
			std::string sId = props[i + 1];
			props.erase(props.begin() + i, props.begin() + i + 2);
			return sId;
		}
	}
	return "";
}

/* Register a bundled cover artwork asset as a document data item so
 * the picture travels with the saved .abwn, returning the dataid.
 * Idempotent: re-inserting a cover reuses the existing item. */
static std::string _coverAssetDataId(PD_Document * pDoc,
									 const std::string & sAsset)
{
	const FV_CoverAsset * pA = FV_coverAssetById(sAsset.c_str());
	if(!pA)
	{
		return "";
	}
	std::string sId = std::string("cover-") + pA->szId;
	UT_ConstByteBufPtr bb;
	if(!pDoc->getDataItemDataByName(sId.c_str(), bb, nullptr, nullptr))
	{
		UT_ByteBufPtr buf(new UT_ByteBuf);
		buf->ins(0, pA->pData, pA->iLen);
		if(!pDoc->createDataItem(sId.c_str(), false, buf,
								 pA->szMime, nullptr))
		{
			return "";
		}
	}
	return sId;
}

/*!
 * Insert the positioned shapes of a cover preset at dpos as
 * page-anchored textbox frames (the piecetable drops each frame just
 * before the block following dpos), filling each shape with the
 * paragraphs of its FV_CoverLine table.  A shape with no lines still
 * gets an empty block - a frameless section-frame breaks the
 * surrounding frame chain.  A shape carrying "cover-asset" becomes a
 * picture frame (frame-type:image + strux-image-dataid) whose bundled
 * art fills the box.
 */
static void _coverInsertShapes(PD_Document * pDoc, PT_DocPosition dpos,
							   const FV_CoverShape * pShapes,
							   const std::string & sTitle,
							   const std::string & sAuthor,
							   const char * szDate)
{
	for(const FV_CoverShape * pS = pShapes; pS->szFrameProps; pS++)
	{
		PP_PropertyVector fprops;
		_coverParseProps(fprops, pS->szFrameProps);
		PP_PropertyVector fattrs;
		std::string sAsset = _coverTakeAsset(fprops);
		if(!sAsset.empty())
		{
			std::string sDataId = _coverAssetDataId(pDoc, sAsset);
			if(!sDataId.empty())
			{
				fattrs.push_back("strux-image-dataid");
				fattrs.push_back(sDataId);
			}
		}
		pf_Frag_Strux * pfFrame = nullptr;
		if(!pDoc->insertStrux(dpos, PTX_SectionFrame,
							  fattrs, fprops, &pfFrame) || !pfFrame)
		{
			continue;
		}
		PT_DocPosition posF = pfFrame->getPos() + 1;
		bool bHasBlock = false;
		for(const FV_CoverLine * pL = pS->pLines;
				pL && (pL->szBlockProps || pL->szText); pL++)
		{
			PP_PropertyVector bprops;
			_coverParseProps(bprops, pL->szBlockProps);
			pf_Frag_Strux * pfBlock = nullptr;
			if(!pDoc->insertStrux(posF, PTX_Block,
								  PP_NOPROPS, bprops, &pfBlock) || !pfBlock)
			{
				break;
			}
			posF = pfBlock->getPos() + 1;
			bHasBlock = true;
			if(pL->szText)
			{
				UT_UCS4String uText(_coverLineText(pL->szText, sTitle,
												 sAuthor, szDate).c_str());
				if(uText.length() &&
				   pDoc->insertSpan(posF, uText.ucs4_str(), static_cast<UT_uint32>(uText.length())))
				{
					if(pL->szCharProps)
					{
						PP_PropertyVector cprops;
						_coverParseProps(cprops, pL->szCharProps);
						pDoc->changeSpanFmt(PTC_AddFmt, posF,
											static_cast<PT_DocPosition>(posF + uText.length()),
											PP_NOPROPS, cprops);
					}
					posF += uText.length();
				}
			}
		}
		if(!bHasBlock)
		{
			pf_Frag_Strux * pfBlock = nullptr;
			if(pDoc->insertStrux(posF, PTX_Block,
								 PP_NOPROPS, PP_NOPROPS, &pfBlock) && pfBlock)
			{
				posF = pfBlock->getPos() + 1;
			}
		}
		pDoc->insertStrux(posF, PTX_EndFrame);
	}
}

/*!
 * Insert a generated cover page at the top of the document, like
 * Word's Insert > Cover Page gallery. An existing generated cover is
 * replaced. Title/author come from the document metadata when set.
 */
UT_Error FV_View::cmdInsertCoverPage(const char * szPreset)
{
	const FV_CoverPreset * pPreset = _coverPresetById(szPreset);
	UT_return_val_if_fail(pPreset, UT_ERROR);

	m_pDoc->beginUserAtomicGlob();
	_saveAndNotifyPieceTableChange();

	// Replace an existing generated cover page.
	PT_DocPosition posOld = _deleteGeneratedSection("_cover-page");

	if(!isSelectionEmpty())
	{
		m_Selection.clearSelection();
	}

	if(posOld)
	{
		// The old cover's first paragraph shell survives the deletion;
		// reuse it instead of stacking another empty paragraph.
		setPoint(posOld);
	}
	else
	{
		// The cover always goes above the first body paragraph.
		setPoint(2);
		insertParagraphBreak();
		setPoint(2);
	}
	PT_DocPosition posMark = getPoint();

	std::string sTitle, sAuthor;
	char szDate[64];
	if(!m_pDoc->getMetaDataProp(PD_META_KEY_TITLE, sTitle) ||
	   sTitle.empty())
	{
		sTitle = "Document Title";
	}
	if(!m_pDoc->getMetaDataProp(PD_META_KEY_CREATOR, sAuthor) ||
	   sAuthor.empty())
	{
		sAuthor = "Author";
	}
	{
		time_t tNow = time(nullptr);
		struct tm * pTM = localtime(&tNow);
		if(pTM)
		{
			strftime(szDate, sizeof(szDate), "%B %Y", pTM);
		}
		else
		{
			szDate[0] = 0;
		}
	}
	for(const FV_CoverLine * pL = pPreset->pLines;
			pL && (pL->szBlockProps || pL->szText); pL++)
	{
		setStyle("Normal", true);
		if(pL->szBlockProps)
		{
			PP_PropertyVector props;
			_coverParseProps(props, pL->szBlockProps);
			setBlockFormat(props);
		}
		if(pL->szText)
		{
			std::string sText = _coverLineText(pL->szText, sTitle,
											   sAuthor, szDate);
			if(pL->szCharProps)
			{
				PP_PropertyVector cprops;
				_coverParseProps(cprops, pL->szCharProps);
				setCharFormat(cprops);
			}
			cmdCharInsert(sText, false);
		}
		insertParagraphBreak();
	}

	// Trailing page break so the body starts on page 2; it sits
	// inside the marker so removing the cover restores page 1.
	// When the rest of the document is nothing but empty paragraphs
	// the break is skipped - the cover is then the only page.
	PT_DocPosition posEnd;
	{
		bool bEmptyTail = true;
		for(fl_ContainerLayout * pL = _findBlockAtPosition(getPoint());
			pL; pL = pL->getNext())
		{
			if(pL->getContainerType() != FL_CONTAINER_BLOCK)
			{
				continue;
			}
			fl_BlockLayout * pB = static_cast<fl_BlockLayout *>(pL);
			UT_GrowBuf gb;
			pB->getBlockBuf(&gb);
			if(gb.getLength() > 0)
			{
				bEmptyTail = false;
				break;
			}
		}
		if(!bEmptyTail)
		{
			setStyle("Normal", true);
			{
				PP_PropertyVector props;
				_coverParseProps(props, ABI_COVER_RESET
								 "; font-size:1pt; line-height:1.0");
				setBlockFormat(props);
				PP_PropertyVector cprops;
				_coverParseProps(cprops, "font-size:1pt");
				setCharFormat(cprops);
			}
			UT_UCS4Char ff = UCS_FF;
			cmdCharInsert(&ff, 1);
		}
		posEnd = getPoint();
	}
	PP_PropertyVector atts = {
		"name", "_cover-page",
		"type", "end"
	};
	m_pDoc->insertObject(posEnd, PTO_Bookmark, atts, PP_NOPROPS);
	/* The preset's positioned shapes go in at posMark - the piecetable
	 * lands each frame just before the block that follows the first
	 * cover paragraph, so they sit inside the marker range anchored to
	 * the cover page.  The end bookmark object shifts right with the
	 * inserted frames, keeping it behind all cover content. */
	if(pPreset->pShapes)
	{
		_coverInsertShapes(m_pDoc, posMark, pPreset->pShapes,
						   sTitle, sAuthor, szDate);
	}
	atts[3] = "start";
	m_pDoc->insertObject(posMark, PTO_Bookmark, atts, PP_NOPROPS);

	// Leave the point on the cover so the user sees the result.
	setPoint(posMark);
	_makePointLegal();
	_restorePieceTableState();
	_generalUpdate();
	m_pDoc->endUserAtomicGlob();
	notifyListeners(AV_CHG_MOTION | AV_CHG_ALL);
	return UT_OK;
}

/*!
 * Insert tab "Cover Page" gallery: delete the generated cover page
 * (marker bookmark "_cover-page") including its trailing page break.
 */
bool FV_View::cmdRemoveCoverPage(void)
{
	m_pDoc->beginUserAtomicGlob();
	_saveAndNotifyPieceTableChange();

	PT_DocPosition pos = _deleteGeneratedSection("_cover-page");
	if(pos)
	{
		setPoint(pos);
		// normalize the paragraph shell the deletion leaves behind
		// (it kept the first cover line's formatting)
		setStyle("Normal", true);
		PP_PropertyVector props;
		_coverParseProps(props, ABI_COVER_RESET);
		setBlockFormat(props);
		insertParaBreakIfNeededAtPos(getPoint());
		_makePointLegal();
	}

	_restorePieceTableState();
	_generalUpdate();
	m_pDoc->endUserAtomicGlob();
	notifyListeners(AV_CHG_MOTION | AV_CHG_ALL);
	return pos != 0;
}

/*! True while the document holds a generated cover page (the
 * "_cover-page" marker bookmark). */
bool FV_View::hasCoverPage(void) const
{
	return !m_pDoc->isBookmarkUnique("_cover-page");
}

/* ---------------- Header/Footer built-in gallery --------------------
 *
 * Word's Insert > Header and Insert > Footer galleries offer built-in
 * designs.  Each preset below is a list of header/footer paragraphs
 * with direct block/char formatting - shaded bands, border rules,
 * placeholder text like "[Document title]" (the user overwrites it)
 * and real page-number fields.  Inside szText, '\t' inserts a tab
 * and a '\x01' marker inserts a page_number field.  Generated in
 * code like the cover-page presets; no third-party artwork.
 */
struct FV_HdrLine
{
	const char * szBlockProps;
	const char * szCharProps;
	const char * szText;
	/* optional char props applied to \x01/\x02 field objects instead of
	 * szCharProps - lets the number carry its own look (e.g. white text
	 * on an orange highlight box while the rest of the line stays dark) */
	const char * szFieldProps = nullptr;
};

static const FV_HdrLine s_hdr_blank[] =
{
	{ nullptr, "color:595959", "[Type here]" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_hdr_blank3[] =
{
	{ "tabstops:3.0in/C0,6.0in/R0", "color:595959",
	  "[Type here]\t[Type here]\t[Type here]" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_hdr_austin[] =
{
	{ "top-style:solid; top-color:000000; top-thickness:0.5pt; "
	  "bot-style:solid; bot-color:000000; bot-thickness:0.5pt; "
	  "left-style:solid; left-color:000000; left-thickness:0.5pt; "
	  "right-style:solid; right-color:000000; right-thickness:0.5pt; "
	  "margin-left:0.3in; margin-right:0.3in; margin-top:0.12in",
	  "color:4472C4; font-variant:small-caps", "[Document title]" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_hdr_badge[] =
{
	{ "shading-background-color:44546A; text-align:center; "
	  "margin-top:0.08in",
	  "color:FFFFFF; font-weight:bold; font-variant:small-caps",
	  "[Document title]" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_hdr_banded[] =
{
	{ "shading-background-color:4472C4; text-align:center; "
	  "margin-left:0.7in; margin-right:0.7in; margin-top:0.12in",
	  "color:FFFFFF; font-variant:small-caps", "[Document title]" },
	{ nullptr, nullptr, nullptr }
};

/* Crop: Word draws a chunky L-shaped corner mark in the page's
 * top-left corner (~0.29in thick arms, tx2 #44546A, starting ~0.55in
 * from the page edges) with the page number right-aligned beside its
 * top-right.  Thick left+top paragraph borders with a negative left
 * margin reproduce the L; extra paragraphs extend the vertical arm
 * downward as far as the header zone allows. */
static const FV_HdrLine s_hdr_crop[] =
{
	/* spacer pushes the L down so the top arm sits ~0.5in below the
	 * page top like Word's 0.55in anchor (the header zone otherwise
	 * starts at the page edge) */
	{ "line-height:0.5in", nullptr, " " },
	{ "margin-left:-0.45in; margin-right:4.6in; "
	  "left-style:solid; left-color:44546A; left-thickness:18pt; "
	  "top-style:solid; top-color:44546A; top-thickness:18pt; "
	  "text-align:right; line-height:0.22in",
	  "color:000000; font-size:12pt", "\x01",
	  "color:000000; font-size:12pt" },
	{ "margin-left:-0.45in; margin-right:4.6in; "
	  "left-style:solid; left-color:44546A; left-thickness:18pt; "
	  "line-height:0.22in",
	  nullptr, " " },
	{ "margin-left:-0.45in; margin-right:4.6in; "
	  "left-style:solid; left-color:44546A; left-thickness:18pt; "
	  "line-height:0.22in",
	  nullptr, " " },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_hdr_faceteven[] =
{
	{ "shading-background-color:4472C4; margin-right:5.4in; "
	  "text-align:center; margin-top:0.10in",
	  "color:FFFFFF; font-weight:bold", "\x01" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_hdr_facetodd[] =
{
	{ "shading-background-color:4472C4; margin-left:5.4in; "
	  "text-align:center; margin-top:0.10in",
	  "color:FFFFFF; font-weight:bold", "\x01" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_hdr_feathered[] =
{
	{ nullptr, "color:4472C4; font-variant:small-caps",
	  "[Document Title]" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_hdr_feathered2[] =
{
	{ "bot-style:solid; bot-color:A6A6A6; bot-thickness:0.5pt",
	  "color:4472C4; font-variant:small-caps", "[Document Title]" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_hdr_filigree[] =
{
	{ "text-align:right", "color:4472C4; font-variant:small-caps",
	  "[Document title]  |  [Author name]" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_hdr_headlines[] =
{
	{ "margin-left:5.6in; shading-background-color:262626; "
	  "text-align:center; margin-top:0.10in",
	  "color:FFFFFF; font-weight:bold", "\x01" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_hdr_integral[] =
{
	{ "shading-background-color:ED7D31; text-align:right; "
	  "margin-top:0.12in",
	  "color:FFFFFF; font-weight:bold; font-variant:small-caps",
	  "[Document title]" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_hdr_iondark[] =
{
	{ "margin-left:5.6in; shading-background-color:4472C4; "
	  "text-align:center; margin-top:0.10in",
	  "color:FFFFFF; font-weight:bold", "\x01" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_hdr_ionlight[] =
{
	{ "text-align:right", "color:4472C4; font-weight:bold", "\x01" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_hdr_retrospect[] =
{
	{ "text-align:center; bot-style:solid; bot-color:A6A6A6; "
	  "bot-thickness:0.5pt",
	  "color:808080; font-variant:small-caps", "[Document title]" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_hdr_semaphore[] =
{
	{ "text-align:center", "color:4472C4; font-variant:small-caps",
	  "[Author name]" },
	{ "text-align:center",
	  "color:4472C4; font-variant:small-caps; font-weight:bold",
	  "[Document title]" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_hdr_slice1[] =
{
	{ "text-align:right", "color:808080", "Page \x01" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_hdr_slice2[] =
{
	{ "margin-left:5.6in; top-style:solid; top-color:8496B0; "
	  "top-thickness:0.5pt; text-align:center",
	  "color:4472C4", "\x01" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_hdr_viewmaster[] =
{
	{ "text-align:right", "color:808080", "[Document title]" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_hdr_whisp[] =
{
	{ "text-align:right", "color:808080; font-size:9pt",
	  "[Author name]" },
	{ "text-align:right", "color:808080; font-size:9pt", "[Date]" },
	{ "text-align:center; margin-top:0.15in", "color:808080",
	  "[Document title]" },
	{ nullptr, nullptr, nullptr }
};

struct FV_HdrPreset
{
	const char * szId;
	const char * szName;
	const FV_HdrLine * pLines;
};

/* ---- Footer built-ins (Word's Insert > Footer gallery) ---------- */

static const FV_HdrLine s_ftr_blank[] =
{
	{ nullptr, "color:595959", "[Type here]" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_ftr_blank3[] =
{
	{ "tabstops:3.0in/C0,6.0in/R0", "color:595959",
	  "[Type here]\t[Type here]\t[Type here]" },
	{ nullptr, nullptr, nullptr }
};

/* Austin footer: thin corner brackets + "pg. 1" bottom-left */
static const FV_HdrLine s_ftr_austin[] =
{
	{ "top-style:solid; top-color:000000; top-thickness:0.5pt; "
	  "bot-style:solid; bot-color:000000; bot-thickness:0.5pt; "
	  "left-style:solid; left-color:000000; left-thickness:0.5pt; "
	  "right-style:solid; right-color:000000; right-thickness:0.5pt; "
	  "margin-left:0.3in; margin-right:0.3in",
	  "color:4472C4; font-size:9pt", "pg. \x01" },
	{ nullptr, nullptr, nullptr }
};

/* Badge: Word draws a 1.1in light-gray square centered on the bottom
 * page edge with the number inside - approximated by a centered shaded
 * paragraph box */
static const FV_HdrLine s_ftr_badge[] =
{
	{ "margin-left:2.7in; margin-right:2.7in; "
	  "shading-background-color:4472C4; text-align:center; "
	  "line-height:0.85in",
	  "color:FFFFFF; font-size:18pt", "\x01",
	  "color:FFFFFF; font-size:18pt" },
	{ nullptr, nullptr, nullptr }
};

/* Banded footer: plain centered page number */
static const FV_HdrLine s_ftr_banded[] =
{
	{ "text-align:center", "color:4472C4", "\x01" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_ftr_crop[] =
{
	{ nullptr, "color:808080; font-variant:small-caps",
	  "[Document Title]" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_ftr_faceteven[] =
{
	{ nullptr, "color:808080; font-size:9pt",
	  "[Author name]  |  [SCHOOL]" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_ftr_facetodd[] =
{
	{ "text-align:right", "color:4472C4; font-size:9pt",
	  "[DOCUMENT TITLE]  |  [Document subtitle]" },
	{ nullptr, nullptr, nullptr }
};

/* Feathered footer: oversized page number at the left edge */
static const FV_HdrLine s_ftr_feathered[] =
{
	{ nullptr, "color:4472C4; font-size:28pt", "\x01" },
	{ nullptr, nullptr, nullptr }
};

/* Filigree footer: thin rule with a centered ornament */
static const FV_HdrLine s_ftr_filigree[] =
{
	{ "margin-left:1.5in; margin-right:1.5in; top-style:solid; "
	  "top-color:4472C4; top-thickness:0.5pt; text-align:center",
	  "color:4472C4; font-size:14pt", "\xe2\x9d\xa7" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_ftr_headlines[] =
{
	{ "bot-style:solid; bot-color:000000; bot-thickness:0.75pt",
	  "font-style:italic", "[Document Title]" },
	{ nullptr, nullptr, nullptr }
};

/* Integral footer: Word uses a two-cell right-aligned table - caps
 * author text beside a narrow orange cell holding a white number.
 * Approximated by right-aligned caps text and a white field padded
 * with spaces that carries an orange char highlight as the box. */
static const FV_HdrLine s_ftr_integral[] =
{
	{ "text-align:right",
	  "color:000000; font-variant:small-caps; font-size:9pt",
	  "[AUTHOR NAME]   \x01",
	  "color:FFFFFF; bgcolor:ED7D31; font-weight:bold" },
	{ nullptr, nullptr, nullptr }
};

/* Ion (Dark): full-width blue band, title left / author right */
static const FV_HdrLine s_ftr_iondark[] =
{
	{ "shading-background-color:4472C4; tabstops:6.0in/R0",
	  "color:FFFFFF; font-size:9pt; font-variant:small-caps",
	  "[Document title]\t[Author name]" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_ftr_ionlight[] =
{
	{ "tabstops:6.0in/R0",
	  "color:4472C4; font-size:9pt; font-variant:small-caps",
	  "[Document title]\t[Author name]" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_ftr_retrospect[] =
{
	{ "top-style:solid; top-color:4472C4; top-thickness:1.5pt; "
	  "tabstops:6.0in/R0",
	  "color:808080; font-size:9pt",
	  "[AUTHOR]\t\x01" },
	{ nullptr, nullptr, nullptr }
};

/* Semaphore: centered "Page 1 of 1" */
static const FV_HdrLine s_ftr_semaphore[] =
{
	{ "text-align:center", "color:4472C4",
	  "Page \x01 of \x02" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_ftr_slice[] =
{
	{ "text-align:right", "color:808080; font-size:9pt",
	  "[Author]" },
	{ nullptr, nullptr, nullptr }
};

/* ViewMaster (Horizontal): top rule + right "[Date]" + dark "1" */
/* ViewMaster (Horizontal): Word anchors a 6.5in-wide, 0.35in-tall
 * black band at the bottom with "[Date]" in gray and a white bold
 * number at the right edge */
/* ViewMaster (Horizontal): in Word this is a 0.02in black hairline
 * spanning the text width, a gray right-aligned [Date] below it and a
 * separate 0.5in black box inside the right margin holding a white
 * page number.  We render it as one line: top border hairline, gray
 * date, then a white number on a black highlight at the page edge. */
static const FV_HdrLine s_ftr_viewmasterh[] =
{
	{ "top-style:solid; top-color:000000; top-thickness:1.5pt; "
	  "text-align:right; margin-right:-0.5in; line-height:0.35in",
	  "color:808080; font-size:12pt", "[Date] \x01",
	  "color:FFFFFF; bgcolor:000000; font-size:14pt; font-weight:bold" },
	{ nullptr, nullptr, nullptr }
};

/* ViewMaster (Vertical): Word anchors a 0.5in-wide black sidebar at
 * the right margin running the page height, with the page number in
 * a black box at its base and the date rotated inside the bar.  A
 * footer cannot span the page height here, so we approximate with
 * the date right-aligned above a black box in the right margin. */
/* ViewMaster (Vertical): Word anchors a 0.019in black hairline down
 * the far edge of the right margin (full page height), a rotated gray
 * [Date] inside the margin and a 0.5in black box with a white number
 * at the bottom.  A footer cannot span the page height, so we draw
 * the same elements stacked at the page's right edge: hairline via a
 * right border pushed into the margin, gray date, black-boxed white
 * number. */
static const FV_HdrLine s_ftr_viewmasterv[] =
{
	{ "right-style:solid; right-color:000000; right-thickness:1.5pt; "
	  "text-align:right; margin-right:-0.5in; line-height:0.28in",
	  "color:808080; font-size:9pt", "[Date]" },
	{ "right-style:solid; right-color:000000; right-thickness:1.5pt; "
	  "margin-right:-0.5in; line-height:0.35in",
	  nullptr, " " },
	{ "right-style:solid; right-color:000000; right-thickness:1.5pt; "
	  "text-align:right; margin-right:-0.5in; line-height:0.35in",
	  "color:FFFFFF; font-size:12pt; font-weight:bold", "\x01",
	  "color:FFFFFF; bgcolor:000000; font-size:12pt; font-weight:bold" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrLine s_ftr_whisp[] =
{
	{ "text-align:center", "color:808080; font-size:9pt",
	  "Page \x01" },
	{ nullptr, nullptr, nullptr }
};

static const FV_HdrPreset s_ftrPresets[] =
{
	{ "blank",		"Blank",					s_ftr_blank },
	{ "blank3",		"Blank (Three Columns)",	s_ftr_blank3 },
	{ "austin",		"Austin",					s_ftr_austin },
	{ "badge",		"Badge",					s_ftr_badge },
	{ "banded",		"Banded",					s_ftr_banded },
	{ "crop",		"Crop",						s_ftr_crop },
	{ "faceteven",	"Facet (Even Page)",		s_ftr_faceteven },
	{ "facetodd",	"Facet (Odd Page)",			s_ftr_facetodd },
	{ "feathered",	"Feathered",				s_ftr_feathered },
	{ "filigree",	"Filigree",					s_ftr_filigree },
	{ "headlines",	"Headlines",				s_ftr_headlines },
	{ "integral",	"Integral",					s_ftr_integral },
	{ "iondark",	"Ion (Dark)",				s_ftr_iondark },
	{ "ionlight",	"Ion (Light)",				s_ftr_ionlight },
	{ "retrospect",	"Retrospect",				s_ftr_retrospect },
	{ "semaphore",	"Semaphore",				s_ftr_semaphore },
	{ "slice",		"Slice",					s_ftr_slice },
	{ "viewmasterh","ViewMaster (Horizontal)",	s_ftr_viewmasterh },
	{ "viewmasterv","ViewMaster (Vertical)",	s_ftr_viewmasterv },
	{ "whisp",		"Whisp",					s_ftr_whisp },
};

static const FV_HdrPreset s_hdrPresets[] =
{
	{ "blank",		"Blank",					s_hdr_blank },
	{ "blank3",		"Blank (Three Columns)",	s_hdr_blank3 },
	{ "austin",		"Austin",					s_hdr_austin },
	{ "badge",		"Badge",					s_hdr_badge },
	{ "banded",		"Banded",					s_hdr_banded },
	{ "crop",		"Crop",						s_hdr_crop },
	{ "faceteven",	"Facet (Even Page)",		s_hdr_faceteven },
	{ "facetodd",	"Facet (Odd Page)",			s_hdr_facetodd },
	{ "feathered",	"Feathered",				s_hdr_feathered },
	{ "feathered2",	"Feathered 2",				s_hdr_feathered2 },
	{ "filigree",	"Filigree",					s_hdr_filigree },
	{ "headlines",	"Headlines",				s_hdr_headlines },
	{ "integral",	"Integral",					s_hdr_integral },
	{ "iondark",	"Ion (Dark)",				s_hdr_iondark },
	{ "ionlight",	"Ion (Light)",				s_hdr_ionlight },
	{ "retrospect",	"Retrospect",				s_hdr_retrospect },
	{ "semaphore",	"Semaphore",				s_hdr_semaphore },
	{ "slice1",		"Slice 1",					s_hdr_slice1 },
	{ "slice2",		"Slice 2",					s_hdr_slice2 },
	{ "viewmaster",	"ViewMaster",				s_hdr_viewmaster },
	{ "whisp",		"Whisp",					s_hdr_whisp },
};

static const FV_HdrPreset *
_hdrPresetById(const char * szId, bool bFooter)
{
	const FV_HdrPreset * p = bFooter ? s_ftrPresets : s_hdrPresets;
	const unsigned n = bFooter ? G_N_ELEMENTS(s_ftrPresets)
		: G_N_ELEMENTS(s_hdrPresets);
	for (unsigned i = 0; i < n; i++)
		if (!strcmp(p[i].szId, szId))
			return &p[i];
	return nullptr;
}

/*!
 * Insert tab Header/Footer built-in gallery: remove any existing
 * header/footer, create a fresh one and fill it with the preset's
 * styled paragraphs (bands, borders, placeholder text and real
 * page-number fields).  The point is left back in the body.
 */
UT_Error FV_View::cmdInsertHeaderPreset(const char * szPreset,
										HdrFtrType hfType)
{
	const bool bHeader = (hfType < FL_HDRFTR_FOOTER);
	const auto * pPreset = _hdrPresetById(szPreset, !bHeader);
	UT_return_val_if_fail(pPreset, UT_ERROR);
	fp_Page * pPage = getCurrentPage();
	UT_return_val_if_fail(pPage, UT_ERROR);

	if(!isSelectionEmpty())
		_clearSelection();

	/* remove the old header/footer (all variants) when present */
	if(pPage->getHdrFtrP(bHeader ? FL_HDRFTR_HEADER : FL_HDRFTR_FOOTER))
		cmdRemoveHdrFtr(bHeader);

	/* create + enter the new shadow (point lands inside it) */
	_cmdEditHdrFtr(hfType);
	UT_return_val_if_fail(isHdrFtrEdit(), UT_ERROR);

	m_pDoc->beginUserAtomicGlob();
	_saveAndNotifyPieceTableChange();
	const PP_PropertyVector f_atts = { "type", "page_number" };
	const PP_PropertyVector fc_atts = { "type", "page_count" };

	for(const FV_HdrLine * pL = pPreset->pLines;
		pL->szBlockProps || pL->szText; pL++)
	{
		setStyle("Normal", true);
		if(pL->szBlockProps)
		{
			PP_PropertyVector props;
			_coverParseProps(props, pL->szBlockProps);
			setBlockFormat(props);
		}
		PP_PropertyVector cprops;
		if(pL->szCharProps)
		{
			_coverParseProps(cprops, pL->szCharProps);
			setCharFormat(cprops);
		}
		PP_PropertyVector fprops;
		if(pL->szFieldProps)
		{
			_coverParseProps(fprops, pL->szFieldProps);
		}
		if(pL->szText)
		{
			/* '\t' = tab, '\x01' = page-number, '\x02' = page-count */
			const PP_PropertyVector & objProps =
				fprops.empty() ? cprops : fprops;
			std::string run;
			for (const char * p = pL->szText; ; p++)
			{
				if (*p == '\t' || *p == '\x01' || *p == '\x02' || !*p)
				{
					if (!run.empty())
					{
						cmdCharInsert(run, false);
						run.clear();
					}
					if (*p == '\t')
					{
						UT_UCS4Char t = '\t';
						cmdCharInsert(&t, 1);
					}
					else if (*p == '\x01' || *p == '\x02')
					{
						/* field objects carry their own attrprops;
						 * hand them the field's char format so a
						 * "28pt blue page number" actually renders
						 * 28pt blue rather than default text.  When
						 * the line gives field-specific props, pad the
						 * field with two field-styled spaces so a char
						 * background (the badge/integral "box") covers
						 * more than the bare digit. */
						if(!fprops.empty())
						{
							setCharFormat(fprops);
							UT_UCS4Char sp = ' ';
							cmdCharInsert(&sp, 1);
						}
						m_pDoc->insertObject(getPoint(), PTO_Field,
											 *p == '\x01' ? f_atts
														 : fc_atts,
											 objProps);
						if(!fprops.empty())
						{
							UT_UCS4Char sp = ' ';
							cmdCharInsert(&sp, 1);
							if(!cprops.empty())
								setCharFormat(cprops);
						}
					}
					if (!*p)
						break;
				}
				else
					run += *p;
			}
		}
		insertParagraphBreak();
	}

	/* the trailing paragraph keeps the last preset line's block
	 * formatting - reset it so bands/borders don't spill over */
	{
		PP_PropertyVector props;
		_coverParseProps(props,
						 ABI_COVER_RESET "; shading-background-color:transparent");
		setBlockFormat(props);
		setCharFormat(PP_NOPROPS);
	}

	_restorePieceTableState();
	_generalUpdate();
	m_pDoc->endUserAtomicGlob();

	/* back to the body, at the top of the current page.  The header
	 * insertion ran a full updateLayout(), which destroys and
	 * recreates fp_Page objects - pPage is dangling here, so the page
	 * must be re-fetched rather than reused. */
	clearHdrFtrEdit();
	fp_Page * pLandingPage = getCurrentPage();
	_setPoint(pLandingPage ? pLandingPage->getFirstLastPos(true) : 2);
	_generalUpdate();
	_fixInsertionPointCoords();
	notifyListeners(AV_CHG_MOTION | AV_CHG_HDRFTR | AV_CHG_FMTSECTION);
	return UT_OK;
}

/*!
 * Jump the insertion point to the next or previous footnote/endnote
 * reference, mirroring Word's Next Footnote/Previous Footnote.
 */
bool FV_View::nextNote(bool bFootnote, bool bForward)
{
	PTStruxType pts = bFootnote ? PTX_SectionFootnote : PTX_SectionEndnote;
	const pf_Frag_Strux * sdh = nullptr;
	const pf_Frag_Strux * seed = nullptr;
	if(m_pDoc->getStruxOfTypeFromPosition(getPoint(), pts, &sdh) && sdh)
	{
		seed = sdh;
	}
	else if(m_pDoc->getStruxOfTypeFromPosition(getPoint(), PTX_Block, &sdh) && sdh)
	{
		seed = sdh;
	}
	UT_return_val_if_fail(seed, false);

	const pf_Frag_Strux * target = nullptr;
	if(bForward)
	{
		m_pDoc->getNextStruxOfType(seed, pts, &target);
	}
	else
	{
		m_pDoc->getPrevStruxOfType(seed, pts, &target);
	}
	UT_return_val_if_fail(target, false);

	setPoint(m_pDoc->getStruxPosition(target) + 1);
	ensureInsertionPointOnScreen();
	return true;
}

/*!
 * Jump the insertion point into the nearest footnote or endnote text,
 * mirroring Word's "Show Notes". Prefers the note containing the point,
 * then the next one in the document.
 */
void FV_View::cmdShowNotes(void)
{
	static const PTStruxType aTypes[] = { PTX_SectionFootnote, PTX_SectionEndnote };
	for(UT_uint32 t = 0; t < G_N_ELEMENTS(aTypes); t++)
	{
		const pf_Frag_Strux * sdh = nullptr;
		if(m_pDoc->getStruxOfTypeFromPosition(getPoint(), aTypes[t], &sdh) && sdh)
		{
			setPoint(m_pDoc->getStruxPosition(sdh) + 1);
			ensureInsertionPointOnScreen();
			return;
		}
	}
	for(UT_uint32 t = 0; t < G_N_ELEMENTS(aTypes); t++)
	{
		const pf_Frag_Strux * sdh = nullptr;
		const pf_Frag_Strux * target = nullptr;
		if(m_pDoc->getStruxOfTypeFromPosition(getPoint(), PTX_Block, &sdh) && sdh
		   && m_pDoc->getNextStruxOfType(sdh, aTypes[t], &target) && target)
		{
			setPoint(m_pDoc->getStruxPosition(target) + 1);
			ensureInsertionPointOnScreen();
			return;
		}
	}
}

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * References tab support: captions, tables of figures, cross-
 * references, indexes, tables of authorities, citations and
 * bibliographies.
 *
 * Marked entries are stored as document bookmarks with reserved
 * prefixes so they survive round-trips through the .abw format:
 *
 *   _idx_<n>        index entries; the bookmarked text is the entry
 *   _toa_<cat>_<n>  table-of-authorities citations; the bookmarked
 *                   text is the citation, <cat> the category
 *   _bib_<n>        bibliography citations; the bookmarked text is the
 *                   inline citation and the source record lives in the
 *                   document metadata keys bib.<n>.<field>
 *   _genidx/_gentoa/_genbib
 *                   bookmarks wrapping a generated index, table of
 *                   authorities or bibliography section so that it can
 *                   be found, updated and removed again
 *
 * Generated sections write their page numbers as live page_ref fields
 * pointing back at the entry bookmarks, so they keep tracking the
 * document the same way Word fields do.
 */

#define FV_BM_IDX_PREFIX "_idx_"
#define FV_BM_TOA_PREFIX "_toa_"
#define FV_BM_BIB_PREFIX "_bib_"

struct FV_BookmarkSpan
{
	PT_DocPosition posStart;  // position of the start marker object
	PT_DocPosition posEnd;    // position of the end marker object
	PT_DocPosition posFirst;  // first position of the bookmarked text
	PT_DocPosition posLast;   // one past the last bookmarked position
};

/*!
 * Find the layout runs of both markers of the named bookmark and return
 * the marker positions plus the span between them.
 */
bool FV_View::_findBookmarkSpan(const char * szName, FV_BookmarkSpan & span) const
{
	fp_BookmarkRun * pStart = nullptr;
	fp_BookmarkRun * pEnd = nullptr;
	fl_SectionLayout * pSection = m_pLayout ? m_pLayout->getFirstSection() : nullptr;
	while(pSection && !pEnd)
	{
		// layout siblings are not all blocks — frames, tables and
		// other container types appear in the same chain
		for (fl_ContainerLayout * pL = pSection->getFirstLayout(); pL && !pEnd;
		     pL = pL->getNext())
		{
			if (pL->getContainerType() != FL_CONTAINER_BLOCK)
			{
				continue;
			}
			fl_BlockLayout * pBlock = static_cast<fl_BlockLayout *>(pL);
			for(fp_Run * pRun = pBlock->getFirstRun(); pRun; pRun = pRun->getNextRun())
			{
				if(pRun->getType() != FPRUN_BOOKMARK)
				{
					continue;
				}
				fp_BookmarkRun * pB = static_cast<fp_BookmarkRun *>(pRun);
				if(0 != strcmp(pB->getName(), szName))
				{
					continue;
				}
				if(pB->isStartOfBookmark())
				{
					pStart = pB;
				}
				else
				{
					pEnd = pB;
				}
			}
		}
		pSection = static_cast<fl_SectionLayout *>(pSection->getNext());
	}
	if(!pStart || !pEnd)
	{
		return false;
	}
	span.posStart = pStart->getBlock()->getPosition(false) + pStart->getBlockOffset();
	span.posEnd = pEnd->getBlock()->getPosition(false) + pEnd->getBlockOffset();
	span.posFirst = pStart->getBookmarkedDocPosition(true);
	span.posLast = pEnd->getBookmarkedDocPosition(false);
	return true;
}

/*!
 * The text wrapped by the named bookmark, e.g. the marked index entry
 * or citation text. Returns false when the bookmark does not exist.
 */
bool FV_View::_getBookmarkText(const char * szName, UT_UTF8String & sText) const
{
	FV_BookmarkSpan span;
	if(!_findBookmarkSpan(szName, span) || span.posLast <= span.posFirst)
	{
		return false;
	}
	UT_UCS4Char * pText = getTextBetweenPos(span.posFirst, span.posLast);
	if(!pText)
	{
		return false;
	}
	sText = UT_UCS4String(pText).utf8_str();
	DELETEPV(pText);
	return true;
}

/*!
 * All bookmark names carrying the given prefix, in document order.
 */
void FV_View::_getBookmarksWithPrefix(const char * szPrefix,
									  std::vector<std::string> & names) const
{
	const UT_sint32 iCount = m_pDoc->getBookmarkCount();
	const size_t iPrefix = strlen(szPrefix);  // NOSONAR cpp:S5813 — audited safe: argument is terminated by construction
	for(UT_sint32 i = 0; i < iCount; i++)
	{
		const std::string & sName = m_pDoc->getNthBookmark(i);
		if(0 == sName.compare(0, iPrefix, szPrefix))
		{
			names.push_back(sName);
		}
	}
}

/*!
 * Lowest positive suffix not used by any bookmark with the prefix.
 */
UT_uint32 FV_View::_nextBookmarkSuffix(const char * szPrefix) const
{
	std::vector<std::string> names;
	_getBookmarksWithPrefix(szPrefix, names);
	UT_uint32 iMax = 0;
	for(const std::string & s : names)
	{
		const UT_uint32 n = static_cast<const UT_uint32>(strtoul(s.c_str() + strlen(szPrefix), nullptr, 10));  // NOSONAR cpp:S5813 — audited safe: argument is terminated by construction
		if(n > iMax)
		{
			iMax = n;
		}
	}
	return iMax + 1;
}

/*!
 * Create a paragraph style if it does not exist yet.
 */
void FV_View::_ensureRefStyle(const char * szName, const char * szProps) const
{
	PD_Style * pStyle = nullptr;
	if(m_pDoc->getStyle(szName, &pStyle) && pStyle)
	{
		return;
	}
	const PP_PropertyVector atts = {
		PT_NAME_ATTRIBUTE_NAME, szName,
		PT_TYPE_ATTRIBUTE_NAME, "P",
		"basedon", "Normal",
		"followedby", "Normal",
		"props", szProps
	};
	m_pDoc->appendStyle(atts);
	m_pDoc->updateDocForStyleChange(szName, true);
}

/*!
 * Insert a page_ref field at the point, mirroring Word's
 * { PAGEREF bookmark \h }. bBold/bItalic carry the XE \b/\i page
 * formatting through to the generated index entry.
 */
void FV_View::_insertPageRefField(const char * szBookmark,
								  bool bBold, bool bItalic)
{
	const PP_PropertyVector atts = {
		"type", "page_ref",
		"param", szBookmark
	};
	PP_PropertyVector props = PP_NOPROPS;
	if(bBold || bItalic)
	{
		props = {
			"font-weight", bBold ? "bold" : "normal",
			"font-style", bItalic ? "italic" : "normal"
		};
	}
	const PT_DocPosition pos = getPoint();
	if(m_pDoc->insertObject(pos, PTO_Field, atts, props))
	{
		setPoint(pos + 1);
	}
}

/*!
 * Insert a bookmark_ref field at the point, mirroring Word's
 * { REF bookmark \h }: it renders the bookmarked text live.
 * szKind "abovebelow" makes the field render "above"/"below"
 * instead (Word's "above/below" insert type).
 */
void FV_View::_insertBookmarkRefField(const char * szBookmark,
									  const char * szKind)
{
	PP_PropertyVector atts = {
		"type", "bookmark_ref",
		"param", szBookmark
	};
	if(szKind && *szKind)
	{
		atts.push_back("ref-kind");
		atts.push_back(szKind);
	}
	const PT_DocPosition pos = getPoint();
	if(m_pDoc->insertObject(pos, PTO_Field, atts, PP_NOPROPS))
	{
		setPoint(pos + 1);
	}
}

/*!
 * Page number (1-based) of the document position, or 0 when the
 * position does not map to a laid-out page yet.
 */
UT_uint32 FV_View::_pageOfDocPosition(PT_DocPosition pos) const
{
	fl_BlockLayout * pBlock = nullptr;
	fp_Run * pRun = nullptr;
	UT_sint32 x, y, x2, y2;
	UT_uint32 h;
	bool bDir;
	_findPositionCoords(
		pos, false, x, y, x2, y2, h, bDir, &pBlock, &pRun);
	if(!pRun || !pRun->getLine() || !pRun->getLine()->getContainer()
	   || !pRun->getLine()->getContainer()->getPage())
	{
		return 0;
	}
	fp_Page * pPage = pRun->getLine()->getContainer()->getPage();
	FL_DocLayout * pDL = pPage->getDocLayout();
	const UT_uint32 iNumPages = pDL->countPages();
	for(UT_uint32 i = 0; i < iNumPages; i++)
	{
		if(pDL->getNthPage(i) == pPage)
		{
			return i + 1;
		}
	}
	return 0;
}

/*!
 * The heading level of the block (1-9) or false: either an explicit
 * block outline-level prop (docx w:outlineLvl) or a built-in
 * "Heading N" style name.
 */
bool FV_View::_blockHeadingLevel(const fl_BlockLayout * pBlock,
								 UT_sint32 & iLevel) const
{
	const PP_AttrProp * pAP = nullptr;
	if(pBlock->getAP(pAP) != FP_VISIBLE)
	{
		return false;
	}
	const char * psz = nullptr;
	if(pAP && pAP->getProperty("outline-level", psz) && psz && *psz)
	{
		const int n = atoi(psz);
		if(n >= 0 && n <= 8)
		{
			iLevel = n + 1;
			return true;
		}
	}
	UT_UTF8String sStyle;
	pBlock->getStyle(sStyle);
	if(0 == strncmp(sStyle.utf8_str(), "Heading ", 8) &&
	   sStyle.utf8_str()[8] >= '1' && sStyle.utf8_str()[8] <= '9' &&
	   sStyle.utf8_str()[9] == 0)
	{
		iLevel = sStyle.utf8_str()[8] - '0';
		return true;
	}
	return false;
}

/* ----------------------------------------------------------------
 * Outline view (VIEW_OUTLINE) — the document as a flattened heading
 * outline.  Semantics follow wordcraft's Outlining tab: outline
 * levels 1-9 (Heading N styles or a block outline-level prop), body
 * text = level 10; promote/demote step levels (body text promotes to
 * the level of the heading before it); move up/down carries
 * collapsed content with its heading past the next shown paragraph;
 * collapse/expand work level-wise; Show Level 1-9 hides everything
 * deeper and all body text.  Collapsed state and the show-level
 * filter are view state only — FP_HIDDEN_OUTLINE marks layouts we
 * fold so they coexist with doc-driven folded/hidden states.
 * -------------------------------------------------------------- */

static const UT_sint32 OUTLINE_LEVEL_BODY = 10;

/*!
 * The top-level flow items of the document in document order:
 * blocks, tables and TOCs that are direct children of a document
 * section.  Blocks carry their heading level (1-9) or body level;
 * tables and TOCs are always body-level items.
 */
void FV_View::getOutlineItems(std::vector<FV_OutlineItem> & items) const
{
	items.clear();
	if(!m_pLayout)
	{
		return;
	}
	fl_SectionLayout * pSL = m_pLayout->getFirstSection();
	while(pSL)
	{
		if(pSL->getType() == FL_SECTION_DOC)
		{
			for(fl_ContainerLayout * pL = pSL->getFirstLayout(); pL;
				pL = pL->getNext())
			{
				const fl_ContainerType iType = pL->getContainerType();
				if(iType == FL_CONTAINER_BLOCK)
				{
					FV_OutlineItem item;
					item.pL = pL;
					UT_sint32 iLevel = 0;
					item.bHeading = _blockHeadingLevel(
						static_cast<const fl_BlockLayout *>(pL), iLevel);
					item.iLevel = item.bHeading ? iLevel : OUTLINE_LEVEL_BODY;
					items.push_back(item);
				}
				else if((iType == FL_CONTAINER_TABLE) ||
						(iType == FL_CONTAINER_TOC))
				{
					FV_OutlineItem item;
					item.pL = pL;
					item.iLevel = OUTLINE_LEVEL_BODY;
					item.bHeading = false;
					items.push_back(item);
				}
			}
		}
		pSL = static_cast<fl_SectionLayout *>(pSL->getNext());
	}
}

bool FV_View::isOutlineCollapsed(const fl_ContainerLayout * pCL) const
{
	return pCL && (m_outlineCollapsed.count(pCL) > 0);
}

/*!
 * Which items the outline hides: deeper than Show Level, or under a
 * collapsed heading.  Mirrors wordcraft layout/outline.rs hidden().
 */
static std::vector<char> s_outlineHidden(
	const std::vector<FV_View::FV_OutlineItem> & items,
	const std::set<const fl_ContainerLayout*> & collapsed,
	UT_sint32 iShowLevel)
{
	const UT_sint32 iDeepest =
		(iShowLevel >= 1 && iShowLevel <= 9) ? iShowLevel
										   : OUTLINE_LEVEL_BODY;
	std::vector<char> hidden(items.size(), 0);
	UT_sint32 iUnder = -1; /* level of the enclosing collapsed heading */
	for(size_t i = 0; i < items.size(); i++)
	{
		const UT_sint32 iLevel = items[i].iLevel;
		if(iUnder >= 0)
		{
			if(iLevel > iUnder)
			{
				hidden[i] = 1;
				continue;
			}
			iUnder = -1;
		}
		if(iLevel > iDeepest)
		{
			hidden[i] = 1;
			continue;
		}
		if(items[i].bHeading && collapsed.count(items[i].pL))
		{
			iUnder = iLevel;
		}
	}
	return hidden;
}

/*!
 * The end (exclusive, as an item index) of what is under item i:
 * the items after a heading up to the next heading of its level or
 * higher.  Body items have nothing under them (i + 1).
 */
static size_t s_outlineSubtreeEnd(
	const std::vector<FV_View::FV_OutlineItem> & items, size_t i)
{
	const UT_sint32 iLevel = items[i].iLevel;
	if(iLevel >= OUTLINE_LEVEL_BODY)
	{
		return i + 1;
	}
	for(size_t j = i + 1; j < items.size(); j++)
	{
		if(items[j].iLevel <= iLevel)
		{
			return j;
		}
	}
	return items.size();
}

static bool s_outlineHasChildren(
	const std::vector<FV_View::FV_OutlineItem> & items, size_t i)
{
	return s_outlineSubtreeEnd(items, i) > i + 1;
}

/*!
 * Document position where item i's strux starts.
 */
static PT_DocPosition s_outlineItemPos(const FV_View::FV_OutlineItem & item)
{
	return item.pL->getPosition(true);
}

/*!
 * Document position just past item i's content: the next item's strux
 * position, or this item's own strux position plus its full length
 * for the last item.
 */
static PT_DocPosition s_outlineItemEnd(
	const std::vector<FV_View::FV_OutlineItem> & items, size_t i)
{
	if(i + 1 < items.size())
	{
		return s_outlineItemPos(items[i + 1]);
	}
	fl_ContainerLayout * pL = items[i].pL;
	UT_uint32 iLen = 0;
	if(pL->getContainerType() == FL_CONTAINER_BLOCK)
	{
		iLen = static_cast<fl_BlockLayout *>(pL)->getLength();
	}
	else if(pL->getContainerType() == FL_CONTAINER_TABLE)
	{
		iLen = static_cast<fl_TableLayout *>(pL)->getLength();
	}
	return pL->getPosition(true) + iLen;
}

/*!
 * The index of the outline item containing document position pos —
 * the last item that starts at or before pos.  -1 when pos is before
 * the first item or there are no items.
 */
UT_sint32 FV_View::_outlineItemAt(PT_DocPosition pos) const
{
	std::vector<FV_OutlineItem> items;
	getOutlineItems(items);
	UT_sint32 iFound = -1;
	for(size_t i = 0; i < items.size(); i++)
	{
		if(s_outlineItemPos(items[i]) <= pos)
		{
			iFound = static_cast<UT_sint32>(i);
		}
		else
		{
			break;
		}
	}
	return iFound;
}

/*!
 * Push the hidden state out to the layout tree: items that the
 * current collapsed set and show level hide get FP_HIDDEN_OUTLINE;
 * items we hid that are shown again get FP_VISIBLE back.  Doc-driven
 * folded/hidden states (text-folded, revisions, display:none) are
 * left alone.
 */
void FV_View::_applyOutlineVisibility(void)
{
	std::vector<FV_OutlineItem> items;
	getOutlineItems(items);
	const std::vector<char> hidden =
		s_outlineHidden(items, m_outlineCollapsed, m_iOutlineShowLevel);
	for(size_t i = 0; i < items.size(); i++)
	{
		fl_ContainerLayout * pL = items[i].pL;
		if(hidden[i])
		{
			if(pL->isHidden() == FP_VISIBLE)
			{
				pL->setVisibility(FP_HIDDEN_OUTLINE);
			}
		}
		else if(pL->isHidden() == FP_HIDDEN_OUTLINE)
		{
			pL->setVisibility(FP_VISIBLE);
		}
	}
}

/*!
 * Drop every outline fold: all items we marked get FP_VISIBLE back.
 * Called when leaving outline view (the rebuild then gives every
 * block its lines back).
 */
void FV_View::_restoreOutlineVisibility(void)
{
	std::vector<FV_OutlineItem> items;
	getOutlineItems(items);
	for(size_t i = 0; i < items.size(); i++)
	{
		fl_ContainerLayout * pL = items[i].pL;
		if(pL->isHidden() == FP_HIDDEN_OUTLINE)
		{
			pL->setVisibility(FP_VISIBLE);
		}
	}
}

/*!
 * Re-apply the hidden state and rebuild the layout so folded items
 * lose their containers and unfolded ones get theirs back.
 */
void FV_View::_outlineRelayout(void)
{
	_applyOutlineVisibility();
	rebuildLayout();
	m_pLayout->formatAll();
	_generalUpdate();
	_fixInsertionPointCoords();
}

/*!
 * The extra left-indent depth a top-level block gets in outline
 * view: headings indent by level - 1, body text by the level of the
 * heading it follows.  Nested blocks (cells, frames, notes) get 0.
 */
UT_sint32 FV_View::getOutlineIndentDepth(const fl_BlockLayout * pBL) const
{
	if(m_viewMode != VIEW_OUTLINE || !pBL)
	{
		return 0;
	}
	fl_ContainerLayout * pCL =
		pBL->myContainingLayout();
	if(!pCL || (pCL->getContainerType() != FL_CONTAINER_DOCSECTION))
	{
		return 0;
	}
	UT_sint32 iLevel = 0;
	if(_blockHeadingLevel(pBL, iLevel))
	{
		return (iLevel > 0) ? iLevel - 1 : 0;
	}
	const fl_ContainerLayout * pPrev = pBL->getPrev();
	while(pPrev)
	{
		if(pPrev->getContainerType() == FL_CONTAINER_BLOCK)
		{
			UT_sint32 iPrev = 0;
			if(_blockHeadingLevel(static_cast<const fl_BlockLayout *>(pPrev),
								  iPrev))
			{
				return iPrev;
			}
		}
		pPrev = pPrev->getPrev();
	}
	return 0;
}

/*!
 * The item range the selection touches: [i0, i1] as indices into
 * items, or false when the caret is before the first item.  A
 * selection ending exactly at an item start does not touch it.
 */
static bool s_outlineTouchedRange(
	const std::vector<FV_View::FV_OutlineItem> & items,
	PT_DocPosition posStart, PT_DocPosition posEnd,
	UT_sint32 & i0, UT_sint32 & i1)
{
	i0 = -1;
	i1 = -1;
	for(size_t i = 0; i < items.size(); i++)
	{
		const PT_DocPosition posI = s_outlineItemPos(items[i]);
		if(posI <= posStart)
		{
			i0 = static_cast<UT_sint32>(i);
		}
		if(posI <= posEnd)
		{
			i1 = static_cast<UT_sint32>(i);
		}
	}
	if(i0 < 0)
	{
		return false;
	}
	if(i1 < i0)
	{
		i1 = i0;
	}
	if((posEnd > posStart) && (i1 > i0) &&
	   (s_outlineItemPos(items[i1]) == posEnd))
	{
		i1--;
	}
	return true;
}

/*!
 * The headings an outline command acts on: the selection's heading
 * items, else the heading at or before the caret item.
 */
static std::vector<UT_sint32> s_outlineHeadingTargets(
	FV_View * pView, const std::vector<FV_View::FV_OutlineItem> & items)
{
	PT_DocPosition posStart = pView->getPoint();
	PT_DocPosition posEnd = pView->getSelectionAnchor();
	if(posEnd < posStart)
	{
		const PT_DocPosition t = posStart;
		posStart = posEnd;
		posEnd = t;
	}
	UT_sint32 i0 = -1, i1 = -1;
	std::vector<UT_sint32> vTargets;
	if(s_outlineTouchedRange(items, posStart, posEnd, i0, i1))
	{
		for(UT_sint32 i = i0; i <= i1; i++)
		{
			if(items[i].bHeading)
			{
				vTargets.push_back(i);
			}
		}
		if(!vTargets.empty())
		{
			return vTargets;
		}
		for(UT_sint32 i = i0; i >= 0; i--)
		{
			if(items[i].bHeading)
			{
				vTargets.push_back(i);
				break;
			}
		}
	}
	return vTargets;
}

/*!
 * Show Level folded into the collapsed set (wordcraft
 * settle_show_level): headings at the shown level with something
 * under them and no deeper shown descendant become collapsed; the
 * level filter clears so single headings can then be expanded or
 * collapsed.
 */
static void s_outlineSettleShowLevel(
	std::set<const fl_ContainerLayout*> & collapsed, UT_sint32 & iShowLevel,
	const std::vector<FV_View::FV_OutlineItem> & items)
{
	if(iShowLevel < 1 || iShowLevel > 9)
	{
		return;
	}
	const UT_sint32 n = iShowLevel;
	const std::vector<char> hidden =
		s_outlineHidden(items, collapsed, n);
	for(size_t i = 0; i < items.size(); i++)
	{
		if(items[i].bHeading && items[i].iLevel <= n && !hidden[i] &&
		   s_outlineHasChildren(items, i))
		{
			bool bDeeperShown = false;
			const size_t iEnd = s_outlineSubtreeEnd(items, i);
			for(size_t j = i + 1; j < iEnd; j++)
			{
				if(!hidden[j])
				{
					bDeeperShown = true;
					break;
				}
			}
			if(!bDeeperShown)
			{
				collapsed.insert(items[i].pL);
			}
		}
	}
	iShowLevel = 0;
}

/*!
 * If the insertion point sits inside an item the outline hides,
 * move it to the start of the nearest shown item (preferring the
 * one above — the collapsed ancestor).  Positions do not change
 * while folding, so this runs on the live item list.
 */
static void s_outlineFixPoint(FV_View * pView,
							  const std::vector<FV_View::FV_OutlineItem> & items)
{
	if(items.empty())
	{
		return;
	}
	UT_sint32 i0 = -1, i1 = -1;
	const PT_DocPosition pos = pView->getPoint();
	if(!s_outlineTouchedRange(items, pos, pos, i0, i1) || i0 < 0)
	{
		return;
	}
	fl_ContainerLayout * pL = items[i0].pL;
	const bool bFolded = (pL->isHidden() == FP_HIDDEN_OUTLINE) ||
		pL->isCollapsed();
	if(!bFolded)
	{
		return;
	}
	UT_sint32 iTarget = -1;
	for(UT_sint32 i = i0 - 1; i >= 0; i--)
	{
		fl_ContainerLayout * pC = items[i].pL;
		if(pC->isHidden() != FP_HIDDEN_OUTLINE && !pC->isCollapsed())
		{
			iTarget = i;
			break;
		}
	}
	if(iTarget < 0)
	{
		for(size_t i = i0 + 1; i < items.size(); i++)
		{
			fl_ContainerLayout * pC = items[i].pL;
			if(pC->isHidden() != FP_HIDDEN_OUTLINE && !pC->isCollapsed())
			{
				iTarget = static_cast<UT_sint32>(i);
				break;
			}
		}
	}
	if(iTarget >= 0)
	{
		pView->setPoint(s_outlineItemPos(items[iTarget]) + 1);
	}
}

/*!
 * Collapse (wordcraft outline.collapse): the deepest open level
 * under each target heading closes first; a heading with nothing
 * open under it closes itself.  bAll closes each target at once.
 */
bool FV_View::cmdOutlineCollapse(bool bAll)
{
	std::vector<FV_OutlineItem> items;
	getOutlineItems(items);
	if(items.empty())
	{
		return false;
	}
	s_outlineSettleShowLevel(m_outlineCollapsed, m_iOutlineShowLevel,
							 items);
	const std::vector<UT_sint32> vTargets =
		s_outlineHeadingTargets(this, items);
	const std::vector<char> hiddenNow =
		s_outlineHidden(items, m_outlineCollapsed, 0);
	bool bAny = false;
	for(UT_sint32 h : vTargets)
	{
		if(!s_outlineHasChildren(items, h) ||
		   m_outlineCollapsed.count(items[h].pL))
		{
			continue;
		}
		if(bAll)
		{
			m_outlineCollapsed.insert(items[h].pL);
			bAny = true;
			continue;
		}
		/* the deepest open subheading level with children closes */
		std::vector<size_t> vOpen;
		const size_t iEnd = s_outlineSubtreeEnd(items, h);
		for(size_t j = h + 1; j < iEnd; j++)
		{
			if(items[j].bHeading && s_outlineHasChildren(items, j) &&
			   !m_outlineCollapsed.count(items[j].pL) && !hiddenNow[j])
			{
				vOpen.push_back(j);
			}
		}
		if(vOpen.empty())
		{
			m_outlineCollapsed.insert(items[h].pL);
		}
		else
		{
			UT_sint32 iDeepest = 0;
			for(size_t j : vOpen)
			{
				iDeepest = std::max(iDeepest, items[j].iLevel);
			}
			for(size_t j : vOpen)
			{
				if(items[j].iLevel == iDeepest)
				{
					m_outlineCollapsed.insert(items[j].pL);
				}
			}
		}
		bAny = true;
	}
	if(!bAny)
	{
		return false;
	}
	_outlineRelayout();
	s_outlineFixPoint(this, items);
	return true;
}

/*!
 * Expand (wordcraft outline.expand): a collapsed heading opens
 * (what was collapsed under it stays so); an open one shows the
 * shallowest collapsed level under it.  bAll opens the heading and
 * everything under it.
 */
bool FV_View::cmdOutlineExpand(bool bAll)
{
	std::vector<FV_OutlineItem> items;
	getOutlineItems(items);
	if(items.empty())
	{
		return false;
	}
	s_outlineSettleShowLevel(m_outlineCollapsed, m_iOutlineShowLevel,
							 items);
	const std::vector<UT_sint32> vTargets =
		s_outlineHeadingTargets(this, items);
	bool bAny = false;
	for(UT_sint32 h : vTargets)
	{
		const size_t iEnd = s_outlineSubtreeEnd(items, h);
		if(bAll)
		{
			for(size_t j = h; j < iEnd; j++)
			{
				bAny |= (m_outlineCollapsed.erase(items[j].pL) > 0);
			}
			continue;
		}
		if(m_outlineCollapsed.erase(items[h].pL))
		{
			bAny = true;
			continue;
		}
		const std::vector<char> hiddenNow =
			s_outlineHidden(items, m_outlineCollapsed, 0);
		UT_sint32 iShallow = OUTLINE_LEVEL_BODY + 1;
		for(size_t j = h + 1; j < iEnd; j++)
		{
			if(m_outlineCollapsed.count(items[j].pL) && !hiddenNow[j])
			{
				iShallow = std::min(iShallow, items[j].iLevel);
			}
		}
		if(iShallow <= OUTLINE_LEVEL_BODY)
		{
			for(size_t j = h + 1; j < iEnd; j++)
			{
				if(m_outlineCollapsed.count(items[j].pL) &&
				   !hiddenNow[j] && items[j].iLevel == iShallow)
				{
					m_outlineCollapsed.erase(items[j].pL);
				}
			}
			bAny = true;
		}
	}
	if(!bAny)
	{
		return false;
	}
	_outlineRelayout();
	return true;
}

/*!
 * Double-click semantics (wordcraft outline.toggle): all of a
 * collapsed heading opens, all of an open one closes.
 */
bool FV_View::cmdOutlineToggle(void)
{
	std::vector<FV_OutlineItem> items;
	getOutlineItems(items);
	const std::vector<UT_sint32> vTargets =
		s_outlineHeadingTargets(this, items);
	if(vTargets.empty())
	{
		return false;
	}
	const bool bCollapsed =
		m_outlineCollapsed.count(items[vTargets.front()].pL) > 0;
	if(bCollapsed)
	{
		return cmdOutlineExpand(true);
	}
	return cmdOutlineCollapse(true);
}

/*!
 * Show Level (wordcraft outline.showLevel): 1-9 shows headings down
 * to that level (no body text); 0 shows all levels.  Clears the
 * collapsed set.
 */
bool FV_View::cmdOutlineShowLevel(UT_sint32 iLevel)
{
	if(iLevel < 0 || iLevel > 9)
	{
		return false;
	}
	m_iOutlineShowLevel = iLevel;
	m_outlineCollapsed.clear();
	_outlineRelayout();
	std::vector<FV_OutlineItem> items;
	getOutlineItems(items);
	s_outlineFixPoint(this, items);
	return true;
}

/*!
 * Apply paragraph style szStyle to the single block pBL — the same
 * changeStruxFmt(PTC_AddStyle) the style commands use, so direct
 * properties covered by the new style clear with it.
 */
static void s_applyOutlineBlockStyle(PD_Document * pDoc,
									 fl_BlockLayout * pBL,
									 const char * szStyle)
{
	const PP_PropertyVector attribs = {
		PT_STYLE_ATTRIBUTE_NAME, szStyle
	};
	/* anchor the change inside the block: a range starting at the
	 * strux position itself resolves the first block to the one
	 * before it */
	const PT_DocPosition posStrux = pBL->getPosition(true);
	const PT_DocPosition pos = posStrux + 1;
	PT_DocPosition posEnd = posStrux + pBL->getLength() - 1;
	if(posEnd <= pos)
	{
		posEnd = pos + 1;
	}
	pDoc->changeStruxFmt(PTC_AddStyle, pos, posEnd, attribs,
					   PP_NOPROPS, PTX_Block);
}

/*!
 * The heading style name for an outline level, "Heading N" (always
 * defined — Heading 1-9 are builtin styles).
 */
static void s_outlineStyleForLevel(UT_sint32 iLevel, char * szBuf,
								   size_t iBufSize)
{
	g_snprintf(szBuf, iBufSize, "Heading %d",
			   static_cast<int>(iLevel));
}

/*!
 * Promote / Demote (wordcraft para.outline_step, Alt+Shift+Left/
 * Right): each touched block steps a heading level (Heading 1 and
 * Heading 9 are the ends); body text promotes to the level of the
 * heading before it (Heading 1 when there is none) and can't be
 * demoted.  In outline view the headings hidden under a collapsed
 * heading in the selection are carried along one level.
 */
bool FV_View::cmdOutlineStep(bool bPromote)
{
	std::vector<FV_OutlineItem> items;
	getOutlineItems(items);
	if(items.empty())
	{
		return false;
	}
	PT_DocPosition posStart = getPoint();
	PT_DocPosition posEnd = getSelectionAnchor();
	if(posEnd < posStart)
	{
		const PT_DocPosition t = posStart;
		posStart = posEnd;
		posEnd = t;
	}
	UT_sint32 i0 = -1, i1 = -1;
	if(!s_outlineTouchedRange(items, posStart, posEnd, i0, i1))
	{
		return false;
	}
	/* hidden subheadings carried along with collapsed targets */
	struct Carried { fl_BlockLayout * pBL; UT_sint32 iLevel; };
	std::vector<Carried> vCarried;
	if(isOutlineView() && !m_outlineCollapsed.empty())
	{
		const std::vector<char> hidden =
			s_outlineHidden(items, m_outlineCollapsed, 0);
		for(UT_sint32 i = i0; i <= i1; i++)
		{
			if(!items[i].bHeading ||
			   !m_outlineCollapsed.count(items[i].pL))
			{
				continue;
			}
			const size_t iEnd = s_outlineSubtreeEnd(items, i);
			for(size_t j = i + 1; j < iEnd; j++)
			{
				if(items[j].bHeading && hidden[j] &&
				   items[j].pL->getContainerType() == FL_CONTAINER_BLOCK)
				{
					bool bDup = false;
					for(const Carried & c : vCarried)
					{
						if(c.pBL == items[j].pL)
						{
							bDup = true;
							break;
						}
					}
					if(!bDup)
					{
						vCarried.push_back({
							static_cast<fl_BlockLayout *>(items[j].pL),
							items[j].iLevel});
					}
				}
			}
		}
	}
	/* the heading level before the range — promoted body text
	 * takes it (Heading 1 when there is none) */
	UT_sint32 iBefore = 1;
	for(UT_sint32 i = i0 - 1; i >= 0; i--)
	{
		if(items[i].bHeading)
		{
			iBefore = items[i].iLevel;
			break;
		}
	}
	bool bChanged = false;
	_saveAndNotifyPieceTableChange();
	m_pDoc->beginUserAtomicGlob();
	for(UT_sint32 i = i0; i <= i1; i++)
	{
		if(items[i].pL->getContainerType() != FL_CONTAINER_BLOCK)
		{
			continue;
		}
		UT_sint32 n = -1;
		if(items[i].bHeading)
		{
			if(bPromote && items[i].iLevel > 1)
			{
				n = items[i].iLevel - 1;
			}
			else if(!bPromote && items[i].iLevel < 9)
			{
				n = items[i].iLevel + 1;
			}
		}
		else if(bPromote)
		{
			n = iBefore;
		}
		if(n < 1)
		{
			continue;
		}
		char szStyle[32];
		s_outlineStyleForLevel(n, szStyle, sizeof(szStyle));
		s_applyOutlineBlockStyle(m_pDoc,
							   static_cast<fl_BlockLayout *>(items[i].pL),
							   szStyle);
		bChanged = true;
	}
	for(const Carried & c : vCarried)
	{
		const UT_sint32 n = bPromote
			? std::max<UT_sint32>(c.iLevel - 1, 1)
			: std::min<UT_sint32>(c.iLevel + 1, 9);
		if(n == c.iLevel)
		{
			continue;
		}
		char szStyle[32];
		s_outlineStyleForLevel(n, szStyle, sizeof(szStyle));
		s_applyOutlineBlockStyle(m_pDoc, c.pBL, szStyle);
		bChanged = true;
	}
	m_pDoc->endUserAtomicGlob();
	_restorePieceTableState();
	if(!bChanged)
	{
		return false;
	}
	/* levels changed — the hidden set and indents may shift too */
	if(isOutlineView())
	{
		_outlineRelayout();
	}
	_generalUpdate();
	return true;
}

/*!
 * Set the touched blocks' outline level directly (wordcraft
 * outline.level / promoteToHeading1 / demoteToBody): iLevel 1-9
 * applies Heading N; 0 applies the Normal (body text) style.
 */
bool FV_View::cmdOutlineSetLevel(UT_sint32 iLevel)
{
	if(iLevel < 0 || iLevel > 9)
	{
		return false;
	}
	std::vector<FV_OutlineItem> items;
	getOutlineItems(items);
	if(items.empty())
	{
		return false;
	}
	PT_DocPosition posStart = getPoint();
	PT_DocPosition posEnd = getSelectionAnchor();
	if(posEnd < posStart)
	{
		const PT_DocPosition t = posStart;
		posStart = posEnd;
		posEnd = t;
	}
	UT_sint32 i0 = -1, i1 = -1;
	if(!s_outlineTouchedRange(items, posStart, posEnd, i0, i1))
	{
		return false;
	}
	char szStyle[32];
	if(iLevel == 0)
	{
		g_strlcpy(szStyle, "Normal", sizeof(szStyle));
	}
	else
	{
		s_outlineStyleForLevel(iLevel, szStyle, sizeof(szStyle));
	}
	bool bChanged = false;
	_saveAndNotifyPieceTableChange();
	m_pDoc->beginUserAtomicGlob();
	for(UT_sint32 i = i0; i <= i1; i++)
	{
		if(items[i].pL->getContainerType() != FL_CONTAINER_BLOCK)
		{
			continue;
		}
		s_applyOutlineBlockStyle(m_pDoc,
							   static_cast<fl_BlockLayout *>(items[i].pL),
							   szStyle);
		bChanged = true;
	}
	m_pDoc->endUserAtomicGlob();
	_restorePieceTableState();
	if(!bChanged)
	{
		return false;
	}
	if(isOutlineView())
	{
		_outlineRelayout();
	}
	_generalUpdate();
	return true;
}

/*!
 * Extract the document range [posStart, posEnd) through the local
 * paste buffer and re-insert it at posBefore (which must lie before
 * posStart so it stays valid after the delete).  One undo step.
 */
bool FV_View::_moveDocRangeBefore(PT_DocPosition posStart,
								  PT_DocPosition posEnd,
								  PT_DocPosition posBefore)
{
	if(posStart >= posEnd || posBefore > posStart)
	{
		return false;
	}
	copyToLocal(posStart, posEnd);
	if(!m_pLocalBuf || (m_pLocalBuf->getLength() == 0))
	{
		return false;
	}
	_saveAndNotifyPieceTableChange();
	m_pDoc->beginUserAtomicGlob();
	m_pDoc->disableListUpdates();
	m_pDoc->setDoingPaste();
	m_pDoc->setDontImmediatelyLayout(true);
	UT_uint32 iDelCount = 0;
	m_pDoc->deleteSpan(posStart, posEnd, nullptr, iDelCount, true);
	_pasteFromLocalTo(posBefore);
	m_pDoc->setDontImmediatelyLayout(false);
	m_pDoc->clearDoingPaste();
	m_pDoc->enableListUpdates();
	m_pDoc->updateDirtyLists();
	m_pDoc->endUserAtomicGlob();
	_restorePieceTableState();
	return true;
}

/*!
 * Move Paragraph Up / Down (wordcraft para.moveUp/moveDown +
 * outline.move_shown): the touched items swap places with the item
 * above or below them.  In outline view what's hidden rides along
 * with its heading — the moved range extends over hidden followers
 * and passes the next shown item plus what is hidden under it.
 */
bool FV_View::cmdOutlineMove(bool bUp)
{
	std::vector<FV_OutlineItem> items;
	getOutlineItems(items);
	if(items.empty())
	{
		return false;
	}
	const std::vector<char> hidden = isOutlineView()
		? s_outlineHidden(items, m_outlineCollapsed, m_iOutlineShowLevel)
		: std::vector<char>(items.size(), 0);
	PT_DocPosition posStart = getPoint();
	PT_DocPosition posEnd = getSelectionAnchor();
	if(posEnd < posStart)
	{
		const PT_DocPosition t = posStart;
		posStart = posEnd;
		posEnd = t;
	}
	UT_sint32 i0 = -1, i1 = -1;
	if(!s_outlineTouchedRange(items, posStart, posEnd, i0, i1))
	{
		return false;
	}
	const UT_sint32 n = static_cast<UT_sint32>(items.size());
	/* hidden followers move with the touched range */
	UT_sint32 r1 = i1;
	while((r1 + 1 < n) && hidden[r1 + 1])
	{
		r1++;
	}
	auto allBlocks = [&](UT_sint32 a, UT_sint32 b) -> bool {
		for(UT_sint32 i = a; i <= b; i++)
		{
			if(items[i].pL->getContainerType() != FL_CONTAINER_BLOCK)
			{
				return false;
			}
		}
		return true;
	};
	auto sameSection = [&](UT_sint32 a, UT_sint32 b) -> bool {
		fl_DocSectionLayout * pDSL = items[a].pL->getDocSectionLayout();
		for(UT_sint32 i = a + 1; i <= b; i++)
		{
			if(items[i].pL->getDocSectionLayout() != pDSL)
			{
				return false;
			}
		}
		return true;
	};
	/* original start of the touched range — read before the move,
	 * the item's layout pointer may not survive it */
	const PT_DocPosition posMoved = s_outlineItemPos(items[i0]);
	PT_DocPosition posNewStart = 0;
	if(bUp)
	{
		UT_sint32 v = -1;
		for(UT_sint32 j = i0 - 1; j >= 0; j--)
		{
			if(!hidden[j])
			{
				v = j;
				break;
			}
		}
		if(v < 0 || !allBlocks(i0, r1) || !allBlocks(v, v) ||
		   !sameSection(v, r1))
		{
			return false;
		}
		posNewStart = s_outlineItemPos(items[v]);
		const PT_DocPosition posDel = s_outlineItemPos(items[i0]);
		const PT_DocPosition posDelEnd = s_outlineItemEnd(items, r1);
		if(!_moveDocRangeBefore(posDel, posDelEnd, posNewStart))
		{
			return false;
		}
	}
	else
	{
		const UT_sint32 w = r1 + 1;
		if(w >= n || !allBlocks(i0, r1) || !allBlocks(w, w) ||
		   !sameSection(i0, w))
		{
			return false;
		}
		UT_sint32 e = w;
		while((e + 1 < n) && hidden[e + 1])
		{
			e++;
		}
		if(!allBlocks(w, e) || !sameSection(i0, e))
		{
			return false;
		}
		/* moving [i0..r1] past [w..e] is the same as moving [w..e]
		 * before i0 — and i0's position survives the later cut */
		const PT_DocPosition posBefore = s_outlineItemPos(items[i0]);
		const PT_DocPosition posDel = s_outlineItemPos(items[w]);
		const PT_DocPosition posDelEnd = s_outlineItemEnd(items, e);
		if(!_moveDocRangeBefore(posDel, posDelEnd, posBefore))
		{
			return false;
		}
		/* our range sits posDelEnd - posDel positions later now */
		posNewStart = posBefore + (posDelEnd - posDel);
	}
	/* the selection rides the moved range (wordcraft: the selection
	 * moves with the paragraphs — repeat Alt+Shift+Up keeps moving) */
	{
		const UT_sint32 iSel0 =
			static_cast<UT_sint32>(posStart) -
			static_cast<UT_sint32>(posMoved);
		const UT_sint32 iSel1 =
			static_cast<UT_sint32>(posEnd) -
			static_cast<UT_sint32>(posMoved);
		if(posEnd > posStart)
		{
			cmdSelect(posNewStart + iSel0, posNewStart + iSel1);
		}
		else
		{
			_setPoint(posNewStart + iSel1);
		}
	}
	if(isOutlineView())
	{
		_outlineRelayout();
	}
	_generalUpdate();
	return true;
}

/*!
 * Move Paragraph Up / Down (wordcraft para.moveUp/moveDown —
 * Alt+Shift+Up/Down): the paragraphs the selection touches swap with
 * the paragraph above or below them inside their own container.
 * Doc-section paragraphs go through cmdOutlineMove, which also
 * refuses tables, section boundaries and carries collapsed outline
 * items; paragraphs inside a table cell, frame or note swap with
 * their block sibling instead — that's the part cmdOutlineMove's
 * section-level item walk can't see.  The selection rides the moved
 * range.  Refused when the touched paragraphs aren't all siblings,
 * when the neighbour in the move direction isn't a block, or at the
 * container's edge.
 */
bool FV_View::cmdMoveParagraph(bool bUp)
{
	PT_DocPosition posStart = getPoint();
	PT_DocPosition posEnd = getSelectionAnchor();
	if(posEnd < posStart)
	{
		const PT_DocPosition t = posStart;
		posStart = posEnd;
		posEnd = t;
	}
	fl_BlockLayout * pB0 = getBlockAtPosition(posStart);
	fl_BlockLayout * pB1 = getBlockAtPosition(posEnd);
	if(!pB0 || !pB1)
	{
		return false;
	}
	fl_ContainerLayout * pParent = pB0->myContainingLayout();
	if(!pParent || pB1->myContainingLayout() != pParent)
	{
		/* not the same container — never cross cell/story edges */
		return false;
	}
	if(pParent->getContainerType() == FL_CONTAINER_DOCSECTION)
	{
		return cmdOutlineMove(bUp);
	}
	/* a selection that ends exactly on a paragraph's first position
	 * doesn't touch that paragraph */
	if(posEnd > posStart &&
	   posEnd == pB1->getPosition(true) + 1)
	{
		fl_ContainerLayout * pPrevSib = pB1->getPrev();
		if(pPrevSib &&
		   pPrevSib->getContainerType() == FL_CONTAINER_BLOCK &&
		   pPrevSib->myContainingLayout() == pParent)
		{
			pB1 = static_cast<fl_BlockLayout *>(pPrevSib);
		}
	}
	const PT_DocPosition posDel = pB0->getPosition(true);
	const PT_DocPosition posDelEnd =
		pB1->getPosition(true) + pB1->getLength();
	fl_ContainerLayout * pNeighbour =
		bUp ? pB0->getPrev() : pB1->getNext();
	if(!pNeighbour ||
	   pNeighbour->getContainerType() != FL_CONTAINER_BLOCK ||
	   pNeighbour->myContainingLayout() != pParent)
	{
		return false;
	}
	const UT_sint32 iSel0 =
		static_cast<UT_sint32>(posStart) - static_cast<UT_sint32>(posDel);
	const UT_sint32 iSel1 =
		static_cast<UT_sint32>(posEnd) - static_cast<UT_sint32>(posDel);
	PT_DocPosition posNewStart = 0;
	if(bUp)
	{
		posNewStart = pNeighbour->getPosition(true);
		if(!_moveDocRangeBefore(posDel, posDelEnd, posNewStart))
		{
			return false;
		}
	}
	else
	{
		fl_BlockLayout * pNext = static_cast<fl_BlockLayout *>(pNeighbour);
		const PT_DocPosition posN = pNext->getPosition(true);
		const UT_sint32 iLen = pNext->getLength();
		if(!_moveDocRangeBefore(posN, posN + iLen, posDel))
		{
			return false;
		}
		/* our range sits iLen positions later now */
		posNewStart = posDel + iLen;
	}
	if(posEnd > posStart)
	{
		cmdSelect(posNewStart + iSel0, posNewStart + iSel1);
	}
	else
	{
		_setPoint(posNewStart + iSel1);
	}
	_generalUpdate();
	return true;
}

/*!
 * Alt+X — Toggle Unicode Character (wordcraft text.toggleUnicode):
 * the hex digits before the caret (up to six, an optional U+/u+
 * prefix goes with them) become the character they name — the
 * longest valid code wins — otherwise the single character before
 * the caret becomes its code ("%04X" — é ↔ 00E9).  A selection
 * inside one block converts the same way: all-hex becomes the
 * character, one character becomes its code.  Control characters,
 * surrogates and object placeholders don't convert; the replaced
 * text's formatting is kept and it's one undo step.
 */
static bool s_altXHexDigit(UT_UCS4Char c)
{
	return (c >= '0' && c <= '9') ||
		(c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

static UT_uint32 s_altXHexVal(UT_UCS4Char c)
{
	if(c >= '0' && c <= '9')
	{
		return c - '0';
	}
	if(c >= 'a' && c <= 'f')
	{
		return c - 'a' + 10;
	}
	return c - 'A' + 10;
}

static bool s_altXCodeable(UT_uint32 v)
{
	return v >= 0x20 && !(v >= 0x7f && v <= 0x9f) &&
		!(v >= 0xd800 && v <= 0xdfff) && v <= 0x10ffff;
}

bool FV_View::cmdToggleUnicodeChar(void)
{
	fl_BlockLayout * pBlock = getCurrentBlock();
	UT_return_val_if_fail(pBlock, false);
	const PT_DocPosition posBlock = pBlock->getPosition(true);
	UT_GrowBuf buf;
	if(!pBlock->getBlockBuf(&buf))
	{
		return false;
	}
	const UT_UCS4Char * pText =
		reinterpret_cast<const UT_UCS4Char *>(buf.getPointer(0));
	UT_return_val_if_fail(pText, false);
	const UT_sint32 iLen = static_cast<UT_sint32>(buf.getLength());

	PT_DocPosition posA = getPoint();
	PT_DocPosition posB = getSelectionAnchor();
	if(posB < posA)
	{
		const PT_DocPosition t = posA;
		posA = posB;
		posB = t;
	}

	UT_sint32 iStart = -1;   /* text offset of the span to replace */
	UT_sint32 iEnd = -1;
	UT_UCS4Char ch = 0;      /* char to insert, or 0 to insert a code */

	if(posB > posA)
	{
		const UT_sint32 i0 =
			static_cast<UT_sint32>(posA) - static_cast<UT_sint32>(posBlock) - 1;
		const UT_sint32 i1 =
			static_cast<UT_sint32>(posB) - static_cast<UT_sint32>(posBlock) - 1;
		if(i0 < 0 || i1 > iLen)
		{
			return false;
		}
		UT_sint32 c0 = i0;
		if(i1 - i0 > 2 && (pText[i0] == 'U' || pText[i0] == 'u') &&
		   pText[i0 + 1] == '+')
		{
			c0 = i0 + 2;
		}
		UT_uint32 v = 0;
		bool bHex = (i1 - c0) >= 1 && (i1 - c0) <= 6;
		for(UT_sint32 i = c0; bHex && i < i1; ++i)
		{
			if(!s_altXHexDigit(pText[i]))
			{
				bHex = false;
			}
			else
			{
				v = v * 16 + s_altXHexVal(pText[i]);
			}
		}
		if(bHex && s_altXCodeable(v))
		{
			iStart = i0;
			iEnd = i1;
			ch = static_cast<UT_UCS4Char>(v);
		}
		else if(i1 - i0 == 1 && s_altXCodeable(pText[i0]))
		{
			iStart = i0;
			iEnd = i1;
		}
		else
		{
			return false;
		}
	}
	else
	{
		const UT_sint32 iOff =
			static_cast<UT_sint32>(posA) - static_cast<UT_sint32>(posBlock) - 1;
		if(iOff < 0 || iOff > iLen)
		{
			return false;
		}
		UT_sint32 iRun = 0;
		while(iRun < 6 && iRun < iOff &&
			  s_altXHexDigit(pText[iOff - 1 - iRun]))
		{
			++iRun;
		}
		for(UT_sint32 n = iRun; n >= 1 && iStart < 0; --n)
		{
			UT_uint32 v = 0;
			for(UT_sint32 i = iOff - n; i < iOff; ++i)
			{
				v = v * 16 + s_altXHexVal(pText[i]);
			}
			if(!s_altXCodeable(v))
			{
				continue;
			}
			iStart = iOff - n;
			iEnd = iOff;
			ch = static_cast<UT_UCS4Char>(v);
			if(iStart >= 2 &&
			   (pText[iStart - 2] == 'U' || pText[iStart - 2] == 'u') &&
			   pText[iStart - 1] == '+')
			{
				iStart -= 2;
			}
		}
		if(iStart < 0)
		{
			if(iOff >= 1 && s_altXCodeable(pText[iOff - 1]))
			{
				iStart = iOff - 1;
				iEnd = iOff;
			}
			else
			{
				return false;
			}
		}
	}

	/* the replacement text: the decoded char or the char's %04X code */
	std::vector<UT_UCS4Char> vRep;
	if(ch)
	{
		vRep.push_back(ch);
	}
	else
	{
		char szCode[16];
		snprintf(szCode, sizeof(szCode), "%04X",
				 static_cast<unsigned>(pText[iStart]));
		for(const char * q = szCode; *q; ++q)
		{
			vRep.push_back(static_cast<UT_UCS4Char>(*q));
		}
	}

	const PT_DocPosition posStart = posBlock + 1 + iStart;
	_saveAndNotifyPieceTableChange();
	m_pDoc->beginUserAtomicGlob();
	const PP_AttrProp * pAP = nullptr;
	m_pDoc->getSpanAttrProp(pBlock->getStruxDocHandle(), iStart,
							true, &pAP);
	UT_uint32 iReal = 0;
	m_pDoc->deleteSpan(posStart, posStart + (iEnd - iStart),
					   nullptr, iReal);
	m_pDoc->insertSpan(posStart, vRep.data(), static_cast<UT_uint32>(vRep.size()),
					   pAP);
	m_pDoc->endUserAtomicGlob();
	_restorePieceTableState();
	_setPoint(posStart + static_cast<PT_DocPosition>(vRep.size()));
	_generalUpdate();
	return true;
}

/*!
 * Select Heading and Content (wordcraft outline.selectSubtree):
 * the heading at the caret plus everything under it.
 */
bool FV_View::cmdOutlineSelectSubtree(void)
{
	std::vector<FV_OutlineItem> items;
	getOutlineItems(items);
	if(items.empty())
	{
		return false;
	}
	const std::vector<UT_sint32> vTargets =
		s_outlineHeadingTargets(this, items);
	if(vTargets.empty())
	{
		return false;
	}
	const size_t h = static_cast<size_t>(vTargets.front());
	const size_t iEnd = s_outlineSubtreeEnd(items, h);
	const PT_DocPosition posBeg = s_outlineItemPos(items[h]);
	const PT_DocPosition posFin = s_outlineItemEnd(items, iEnd - 1);
	cmdSelect(posBeg, posFin);
	return true;
}

/*!
 * The plain text of a block, trimmed.
 */
static UT_UTF8String s_blockText(const FV_View * pView, fl_BlockLayout * pBlock)
{
	UT_UCS4Char * pText = pView->getTextBetweenPos(
		pBlock->getPosition(false),
		pBlock->getPosition(false) + pBlock->getLength() - 1);
	if(!pText)
	{
		return UT_UTF8String();
	}
	UT_UTF8String s(UT_UCS4String(pText).utf8_str());
	DELETEPV(pText);
	// strip embedded object markers (bookmarks, fields show as \x07)
	// and trim
	std::string t;
	for(const char * q = s.utf8_str(); *q; q++)
	{
		if(*q != 0x07)
		{
			t += *q;
		}
	}
	const size_t b = t.find_first_not_of(" \t\n");
	if(b == std::string::npos)
	{
		return UT_UTF8String();
	}
	const size_t e = t.find_last_not_of(" \t\n");
	return UT_UTF8String(t.substr(b, e - b + 1).c_str());
}

/*!
 * The caption label for a caption-styled block: "Figure" for a
 * "Figure Caption" style, or the word(s) before the number for a
 * plain "Caption" style.
 */
static bool s_blockCaptionLabel(fl_BlockLayout * pBlock,
								UT_UTF8String & sLabel,
								const UT_UTF8String & sText)
{
	UT_UTF8String sStyle;
	pBlock->getStyle(sStyle);
	const char * szStyle = sStyle.utf8_str();
	const size_t iLen = strlen(szStyle);  // NOSONAR cpp:S5813 — audited safe: argument is terminated by construction
	if(iLen > 8 && 0 == strcmp(szStyle + iLen - 8, " Caption"))
	{
		sLabel.assign(szStyle, iLen - 8);
		return sLabel.size() > 0;
	}
	if(0 == strcmp(szStyle, "Caption") ||
	   0 == strcmp(szStyle, "caption"))
	{
		// label = text before the first digit
		const char * p = sText.utf8_str();
		const char * d = strchr(p, ':');
		size_t n = 0;
		while(p[n] && !g_ascii_isdigit(p[n]) && p[n] != ':')
		{
			n++;
		}
		if(d && static_cast<size_t>(d - p) < n)
		{
			n = d - p;
		}
		while(n > 0 && p[n-1] == ' ')
		{
			n--;
		}
		if(n > 0)
		{
			sLabel.assign(p, n);
			return true;
		}
	}
	return false;
}

/*!
 * All cross-reference target display texts for a reference type:
 * "heading" (styled/outline-level blocks), "figure"/"table"/
 * "equation"/"label:<name>" (caption blocks by label) and
 * "bookmark" (user bookmarks). Mirrors the reference-type list of
 * Word's Cross-reference dialog.
 */
void FV_View::getXRefTargets(const char * szTo,
							 std::vector<std::string> & targets) const
{
	if(!szTo || !*szTo || 0 == strcmp(szTo, "bookmark"))
	{
		getXRefBookmarks(targets);
		return;
	}
	const bool bHeading = (0 == strcmp(szTo, "heading"));
	std::string sLabel;
	if(0 == strncmp(szTo, "label:", 6))
	{
		sLabel = szTo + 6;
	}
	else if(0 == strcmp(szTo, "figure"))
	{
		sLabel = "Figure";
	}
	else if(0 == strcmp(szTo, "table"))
	{
		sLabel = "Table";
	}
	else if(0 == strcmp(szTo, "equation"))
	{
		sLabel = "Equation";
	}
	else if(!bHeading)
	{
		return;
	}
	fl_SectionLayout * pSection = m_pLayout->getFirstSection();
	while(pSection)
	{
		for (fl_ContainerLayout * pL = pSection->getFirstLayout(); pL;
		     pL = pL->getNext())
		{
			if (pL->getContainerType() != FL_CONTAINER_BLOCK)
			{
				continue;
			}
			fl_BlockLayout * pBlock = static_cast<fl_BlockLayout *>(pL);
			if(bHeading)
			{
				UT_sint32 iLevel = 0;
				if(!_blockHeadingLevel(pBlock, iLevel))
				{
					continue;
				}
			}
			else
			{
				UT_UTF8String sText = s_blockText(
					this, pBlock);
				UT_UTF8String sLab;
				if(!s_blockCaptionLabel(pBlock, sLab, sText) ||
				   sLabel != sLab.utf8_str())
				{
					continue;
				}
			}
			UT_UTF8String sText = s_blockText(
				this, pBlock);
			if(sText.size())
			{
				targets.push_back(sText.utf8_str());
			}
		}
		pSection = static_cast<fl_SectionLayout *>(pSection->getNext());
	}
}

/*!
 * The caption labels present in the document, first-seen first —
 * drives the reference-type list so custom labels ("Plate Caption")
 * are cross-referenceable like Figure/Table/Equation.
 */
void FV_View::getXRefCaptionLabels(std::vector<std::string> & labels) const
{
	fl_SectionLayout * pSection = m_pLayout->getFirstSection();
	while(pSection)
	{
		for (fl_ContainerLayout * pL = pSection->getFirstLayout(); pL;
		     pL = pL->getNext())
		{
			if (pL->getContainerType() != FL_CONTAINER_BLOCK)
			{
				continue;
			}
			fl_BlockLayout * pBlock = static_cast<fl_BlockLayout *>(pL);
			UT_UTF8String sText = s_blockText(
				this, pBlock);
			UT_UTF8String sLab;
			if(!s_blockCaptionLabel(pBlock, sLab, sText))
			{
				continue;
			}
			bool bHave = false;
			for(const std::string & s : labels)
			{
				if(s == sLab.utf8_str())
				{
					bHave = true;
					break;
				}
			}
			if(!bHave)
			{
				labels.push_back(sLab.utf8_str());
			}
		}
		pSection = static_cast<fl_SectionLayout *>(pSection->getNext());
	}
}

/*!
 * The first block whose cross-reference display text equals (or,
 * failing that, begins with) szTarget under the given reference
 * type — see getXRefTargets for the types.
 */
fl_BlockLayout * FV_View::_findXRefBlock(const char * szTo,
										 const char * szTarget) const
{
	fl_BlockLayout * pPrefix = nullptr;
	fl_SectionLayout * pSection = m_pLayout->getFirstSection();
	while(pSection)
	{
		for (fl_ContainerLayout * pL = pSection->getFirstLayout(); pL;
		     pL = pL->getNext())
		{
			if (pL->getContainerType() != FL_CONTAINER_BLOCK)
			{
				continue;
			}
			fl_BlockLayout * pBlock = static_cast<fl_BlockLayout *>(pL);
			bool bCandidate = false;
			if(0 == strcmp(szTo, "heading"))
			{
				UT_sint32 iLevel = 0;
				bCandidate = _blockHeadingLevel(pBlock, iLevel);
			}
			else
			{
				UT_UTF8String sText = s_blockText(
					this, pBlock);
				UT_UTF8String sLab;
				const char * szLabel =
					(0 == strncmp(szTo, "label:", 6)) ? szTo + 6 :
					(0 == strcmp(szTo, "figure")) ? "Figure" :
					(0 == strcmp(szTo, "table")) ? "Table" :
					(0 == strcmp(szTo, "equation")) ? "Equation" : "";
				bCandidate = (*szLabel &&
							  s_blockCaptionLabel(pBlock, sLab, sText) &&
							  0 == strcmp(sLab.utf8_str(), szLabel));
			}
			if(!bCandidate)
			{
				continue;
			}
			UT_UTF8String sText = s_blockText(
				this, pBlock);
			if(0 == strcmp(sText.utf8_str(), szTarget))
			{
				return pBlock;
			}
			if(!pPrefix &&
			   0 == strncmp(sText.utf8_str(), szTarget, strlen(szTarget)))  // NOSONAR cpp:S5813 — audited safe: argument is terminated by construction
			{
				pPrefix = pBlock;
			}
		}
		pSection = static_cast<fl_SectionLayout *>(pSection->getNext());
	}
	return pPrefix;
}

/*!
 * Wrap the block's text in a hidden "_Ref<digits>" bookmark the way
 * Word does when a heading or caption is cross-referenced, reusing
 * one already covering the same extent. bNumberOnly narrows the
 * bookmark to the label+number part (up to the first ':') so a
 * REF to it shows the number only.
 */
UT_Error FV_View::_ensureRefBookmark(fl_BlockLayout * pBlock,
									 bool bNumberOnly,
									 std::string & sName)
{
	const PT_DocPosition posFirst = pBlock->getPosition(false);
	PT_DocPosition posLast = pBlock->getPosition(false) +
		pBlock->getLength() - 1;
	if(bNumberOnly)
	{
		UT_UCS4Char * pText = getTextBetweenPos(posFirst, posLast);
		if(pText)
		{
			UT_uint32 i = 0;
			while(pText[i] && pText[i] != ':')
			{
				i++;
			}
			// keep trailing spaces out of the bookmarked number
			while(i > 0 && pText[i-1] == ' ')
			{
				i--;
			}
			if(i > 0)
			{
				posLast = posFirst + i;
			}
			DELETEPV(pText);
		}
	}

	// reuse an existing _Ref bookmark covering exactly this extent
	std::vector<std::string> names;
	_getBookmarksWithPrefix("_Ref", names);
	for(const std::string & s : names)
	{
		FV_BookmarkSpan span;
		// the start marker takes one position itself, so the marked
		// text begins a step right of posFirst
		if(_findBookmarkSpan(s.c_str(), span) &&
		   span.posLast == posLast &&
		   (span.posFirst == posFirst || span.posFirst == posFirst + 1))
		{
			sName = s;
			return UT_OK;
		}
	}

	char name[BOOKMARK_NAME_SIZE + 1];
	snprintf(name, sizeof(name), "_Ref%09u",
			 _nextBookmarkSuffix("_Ref"));
	if(UT_OK != _bookmarkRange(posFirst, posLast, name))
	{
		return UT_ERROR;
	}
	sName = name;
	return UT_OK;
}

/*!
 * Wrap a document range in a bookmark without moving the selection:
 * the end marker goes in first so the start insert cannot shift it.
 */
UT_Error FV_View::_bookmarkRange(PT_DocPosition posStart,
								 PT_DocPosition posEnd,
								 const char * szName)
{
	UT_return_val_if_fail(posEnd > posStart, UT_ERROR);
	PP_PropertyVector atts = {
		"name", szName,
		"type", "end"
	};
	if(!m_pDoc->insertObject(posEnd, PTO_Bookmark, atts, PP_NOPROPS))
	{
		return UT_ERROR;
	}
	atts[3] = "start";
	if(!m_pDoc->insertObject(posStart, PTO_Bookmark, atts, PP_NOPROPS))
	{
		return UT_ERROR;
	}
	return UT_OK;
}

/*!
 * Delete the generated section wrapped by the named marker bookmark,
 * markers included. Returns the position where the section used to
 * start so it can be regenerated in place, or 0 when absent.
 */
PT_DocPosition FV_View::_deleteGeneratedSection(const char * szMarker)
{
	FV_BookmarkSpan span;
	if(!_findBookmarkSpan(szMarker, span))
	{
		return 0;
	}
	PP_AttrProp * pAP = nullptr;
	UT_uint32 iRealDeleteCount = 0;
	if(!m_pDoc->deleteSpan(span.posStart, span.posEnd + 1, pAP,
						   iRealDeleteCount, true))
	{
		return 0;
	}
	return span.posStart;
}

/*!
 * Write a generated section (index, table of authorities,
 * bibliography) at the point wrapped in a marker bookmark so that it
 * can be updated or removed later. Each entry becomes a paragraph in
 * the given style holding "text<tab>page"; page numbers are live
 * page_ref fields onto the entry bookmarks.
 */
void FV_View::_writeGeneratedSection(const char * szMarker,
									 const char * szHeading,
									 const char * szHeadingStyle,
									 const std::vector<FV_RefEntry> & entries)
{
	_ensureRefStyle(szHeadingStyle,
		"font-family:Carlito; font-size:16pt; font-weight:bold; "
		"margin-bottom:24pt; text-align:left");
	_ensureRefStyle("Ref Section 1",
		"font-family:Carlito; font-size:11pt; margin-bottom:0pt");
	_ensureRefStyle("Ref Section 2",
		"font-family:Carlito; font-size:11pt; margin-bottom:0pt; "
		"margin-left:0.25in");
	_ensureRefStyle("Ref Category",
		"font-family:Carlito; font-size:11pt; font-weight:bold; "
		"margin-top:12pt");

	// A live selection would be deleted by the paragraph breaks
	// below, so collapse it first.
	if(!isSelectionEmpty())
	{
		m_Selection.clearSelection();
	}
	// Write the section content first and record the position where
	// the first paragraph starts, then wrap it in the marker
	// bookmarks. Inserting the markers before the paragraph breaks
	// leaves them inside the wrong block.
	insertParagraphBreak();
	const PT_DocPosition posMark = getPoint();
	setStyle(szHeadingStyle);
	cmdCharInsert(std::string(szHeading), false);

	for(const FV_RefEntry & e : entries)
	{
		insertParagraphBreak();
		setStyle(e.iLevel > 1 ? "Ref Section 2"
				 : (e.bCategory ? "Ref Category" : "Ref Section 1"));
		if(e.sText.size())
		{
			cmdCharInsert(std::string(e.sText.utf8_str()), false);
		}
		bool bFirst = true;
		for(const std::string & bm : e.bookmarks)
		{
			cmdCharInsert(bFirst ? "\t" : ", ", false);
			bFirst = false;
			// XE \b/\i page formatting lives in idx.<n>.* metadata
			std::string sB, sI;
			const bool bBold =
				(0 == bm.compare(0, strlen(FV_BM_IDX_PREFIX),
								 FV_BM_IDX_PREFIX)) &&
				_getIdxMeta(bm, "bold", sB) && sB == "1";
			const bool bItalic =
				(0 == bm.compare(0, strlen(FV_BM_IDX_PREFIX),
								 FV_BM_IDX_PREFIX)) &&
				_getIdxMeta(bm, "italic", sI) && sI == "1";
			_insertPageRefField(bm.c_str(), bBold, bItalic);
		}
		for(const UT_UTF8String & lp : e.literalPages)
		{
			cmdCharInsert(bFirst ? "\t" : ", ", false);
			bFirst = false;
			cmdCharInsert(std::string(lp.utf8_str()), false);
		}
		for(const UT_UTF8String & see : e.seeRefs)
		{
			cmdCharInsert(bFirst ? "\t" : ", ", false);
			bFirst = false;
			cmdCharInsert(std::string(see.utf8_str()), false);
		}
	}

	// Close with a Normal paragraph so typing continues normally
	// after the section.
	insertParagraphBreak();
	setStyle("Normal");

	PP_PropertyVector atts = {
		"name", szMarker,
		"type", "end"
	};
	const PT_DocPosition posEnd = getPoint();
	m_pDoc->insertObject(posEnd, PTO_Bookmark, atts, PP_NOPROPS);
	atts[3] = "start";
	m_pDoc->insertObject(posMark, PTO_Bookmark, atts, PP_NOPROPS);
	// Leave the insertion point after the section so later inserts
	// do not split its paragraphs or the marker objects.
	setPoint(posEnd + 1);
}

/*!
 * Regenerate the section wrapped by the named marker at its current
 * position (or at the point when it does not exist yet).
 */
void FV_View::_regenerateSection(const char * szMarker,
								 const char * szHeading,
								 const char * szHeadingStyle,
								 const std::vector<FV_RefEntry> & entries)
{
	m_pDoc->beginUserAtomicGlob();
	_saveAndNotifyPieceTableChange();

	PT_DocPosition pos = _deleteGeneratedSection(szMarker);
	if(pos == 0)
	{
		pos = getPoint();
	}
	setPoint(pos);
	_writeGeneratedSection(szMarker, szHeading, szHeadingStyle, entries);
	insertParaBreakIfNeededAtPos(getPoint());
	_makePointLegal();

	_restorePieceTableState();
	_generalUpdate();
	m_pDoc->endUserAtomicGlob();
	notifyListeners(AV_CHG_MOTION | AV_CHG_ALL);
}

/*!
 * Remove the section wrapped by the named marker, mirroring Word's
 * "Remove Table of Contents" for the generated references sections.
 */
bool FV_View::cmdRemoveRefSection(const char * szMarker)
{
	m_pDoc->beginUserAtomicGlob();
	_saveAndNotifyPieceTableChange();
	PT_DocPosition pos = _deleteGeneratedSection(szMarker);
	if(pos > 0)
	{
		setPoint(pos);
		insertParaBreakIfNeededAtPos(getPoint());
		_makePointLegal();
	}
	_restorePieceTableState();
	_generalUpdate();
	m_pDoc->endUserAtomicGlob();
	notifyListeners(AV_CHG_MOTION | AV_CHG_ALL);
	return pos > 0;
}

bool FV_View::hasRefSection(const char * szMarker) const
{
	FV_BookmarkSpan span;
	return _findBookmarkSpan(szMarker, span);
}

/*!
 * Roman numeral for 1-3999 (Word's \* roman / \* ROMAN).
 */
static void s_formatRoman(UT_UTF8String & s, UT_uint32 n, bool bUpper)
{
	static const struct { UT_uint32 v; const char * l; const char * u; }
		s_R[] = {
			{1000, "m", "M"}, {900, "cm", "CM"}, {500, "d", "D"},
			{400, "cd", "CD"}, {100, "c", "C"}, {90, "xc", "XC"},
			{50, "l", "L"}, {40, "xl", "XL"}, {10, "x", "X"},
			{9, "ix", "IX"}, {5, "v", "V"}, {4, "iv", "IV"},
			{1, "i", "I"}
		};
	if(n == 0 || n > 3999)
	{
		UT_UTF8String_sprintf(s, "%u", n);
		return;
	}
	s.clear();
	for(const auto & r : s_R)
	{
		while(n >= r.v)
		{
			s += bUpper ? r.u : r.l;
			n -= r.v;
		}
	}
}

/*!
 * Format a caption sequence number the way the \* switch of Word's
 * SEQ field does: ARABIC (default), alphabetic/ALPHABETIC (a, b, …,
 * z, aa) and roman/ROMAN. OOXML numFmt names are accepted too.
 */
static UT_UTF8String s_formatSeqNum(UT_uint32 n, const char * szFormat)
{
	UT_UTF8String s;
	if(!szFormat || !*szFormat ||
	   0 == strcmp(szFormat, "ARABIC") || 0 == strcmp(szFormat, "decimal"))
	{
		UT_UTF8String_sprintf(s, "%u", n);
		return s;
	}
	if(0 == strcmp(szFormat, "alphabetic") ||
	   0 == strcmp(szFormat, "ALPHABETIC") ||
	   0 == strcmp(szFormat, "lowerLetter") ||
	   0 == strcmp(szFormat, "upperLetter"))
	{
		const bool bUpper = (0 == strcmp(szFormat, "ALPHABETIC") ||
							 0 == strcmp(szFormat, "upperLetter"));
		const char base = bUpper ? 'A' : 'a';
		if(n == 0)
		{
			UT_UTF8String_sprintf(s, "%u", n);
			return s;
		}
		s.clear();
		while(n > 0)
		{
			n--;
			char buf[2] = { static_cast<char>(base + (n % 26)), 0 };
			s = buf + s;
			n /= 26;
		}
		return s;
	}
	if(0 == strcmp(szFormat, "roman") || 0 == strcmp(szFormat, "ROMAN") ||
	   0 == strcmp(szFormat, "lowerRoman") ||
	   0 == strcmp(szFormat, "upperRoman"))
	{
		s_formatRoman(s, n, (0 == strcmp(szFormat, "ROMAN") ||
							 0 == strcmp(szFormat, "upperRoman")));
		return s;
	}
	UT_UTF8String_sprintf(s, "%u", n);
	return s;
}

/*!
 * Insert a numbered caption ("Figure 3", "Table IV", ...) in a
 * per-label "<Label> Caption" style above or below the current block,
 * mirroring Word's Insert Caption dialog.
 *
 * szFormat is the SEQ \* name (ARABIC/alphabetic/ALPHABETIC/roman/
 * ROMAN), szText an optional caption text appended after ": ",
 * bExcludeLabel drops the "Figure " prefix, iChapter (1-9) prepends
 * the count of preceding level-iChapter headings with szSeparator
 * (Word's "include chapter number"). With no SEQ field type in the
 * piece table the number is written literally, counted the way
 * SEQ \s resolves it: captions since the last chapter heading + 1.
 */
UT_Error FV_View::cmdInsertCaption(const char * szLabel, bool bAbove,
								   const char * szFormat, const char * szText,
								   bool bExcludeLabel, UT_uint32 iChapter,
								   const char * szSeparator)
{
	UT_return_val_if_fail(szLabel && *szLabel, UT_ERROR);
	fl_BlockLayout * pBL = getCurrentBlock();
	UT_return_val_if_fail(pBL, UT_ERROR);
	if(iChapter > 9)
	{
		iChapter = 0;
	}
	// Word offers these five separators only
	static const char * s_Seps[] = { "-", ".", ":", "—", "–" };
	const char * szSep = "-";
	if(szSeparator)
	{
		for(const char * s : s_Seps)
		{
			if(0 == strcmp(szSeparator, s))
			{
				szSep = s;
				break;
			}
		}
	}

	const UT_UTF8String sStyle =
		UT_UTF8String_sprintf("%s Caption", szLabel);
	_ensureRefStyle(sStyle.utf8_str(),
		"font-family:Carlito; font-size:11pt; margin-top:6pt; "
		"margin-bottom:6pt; text-align:centered");

	// Count the captions of this label before the insertion position,
	// the chapters (level-iChapter headings) before it, and the
	// captions since the last chapter — that is what SEQ \s would
	// number. For a below-caption the current block itself counts.
	const PT_DocPosition posBlock0 = pBL->getPosition(false);
	const PT_DocPosition posIns = bAbove
		? posBlock0 : posBlock0 + pBL->getLength() - 1;
	UT_uint32 iCapTotal = 0, iCapSinceChapter = 0, iChapters = 0;
	fl_SectionLayout * pSection = m_pLayout->getFirstSection();
	while(pSection)
	{
		// layout siblings are not all blocks — skip the rest
		for (fl_ContainerLayout * pL = pSection->getFirstLayout(); pL;
		     pL = pL->getNext())
		{
			if (pL->getContainerType() != FL_CONTAINER_BLOCK)
			{
				continue;
			}
			fl_BlockLayout * pBlock = static_cast<fl_BlockLayout *>(pL);
			if(pBlock->getPosition(false) >= posIns)
			{
				continue;
			}
			if(iChapter)
			{
				UT_sint32 iLevel = 0;
				if(_blockHeadingLevel(pBlock, iLevel) &&
				   iLevel == static_cast<UT_sint32>(iChapter))
				{
					iChapters++;
					iCapSinceChapter = 0;
					continue;
				}
			}
			UT_UTF8String sBlockStyle;
			pBlock->getStyle(sBlockStyle);
			if(0 == strcmp(sBlockStyle.utf8_str(), sStyle.utf8_str()))
			{
				iCapTotal++;
				iCapSinceChapter++;
			}
		}
		pSection = static_cast<fl_SectionLayout *>(pSection->getNext());
	}

	const UT_uint32 iNum = iChapter ? iCapSinceChapter + 1 : iCapTotal + 1;
	UT_UTF8String sText;
	if(!bExcludeLabel)
	{
		sText = szLabel;
		sText += " ";
	}
	if(iChapter)
	{
		sText += UT_UTF8String_sprintf("%u%s", iChapters, szSep);
	}
	sText += s_formatSeqNum(iNum, szFormat);
	if(szText && *szText)
	{
		sText += ": ";
		sText += szText;
	}
	const PT_DocPosition posBlock = pBL->getPosition(false);

	m_pDoc->beginUserAtomicGlob();
	_saveAndNotifyPieceTableChange();

	if(bAbove)
	{
		// Split at the block start: an empty paragraph is left above
		// holding the caption, the old text stays below.
		setPoint(posBlock + 1);
		insertParagraphBreak();
		setPoint(posBlock + 1);
		setStyle(sStyle.utf8_str());
		cmdCharInsert(std::string(sText.utf8_str()), false);
	}
	else
	{
		// Split at the block end: a new paragraph after the block
		// holds the caption.
		setPoint(posBlock + pBL->getLength() - 1);
		insertParagraphBreak();
		setStyle(sStyle.utf8_str());
		cmdCharInsert(std::string(sText.utf8_str()), false);
	}

	_restorePieceTableState();
	_generalUpdate();
	m_pDoc->endUserAtomicGlob();
	notifyListeners(AV_CHG_MOTION | AV_CHG_ALL);
	return UT_OK;
}

/*!
 * Insert a table of figures listing every caption paragraph of the
 * given label, implemented as a TOC whose single source style is
 * "<Label> Caption".
 */
UT_Error FV_View::cmdInsertTableOfFigures(const char * szLabel)
{
	UT_return_val_if_fail(szLabel && *szLabel, UT_ERROR);
	const UT_UTF8String sStyle =
		UT_UTF8String_sprintf("%s Caption", szLabel);
	const UT_UTF8String sProps = UT_UTF8String_sprintf(
		"toc-source-style1:%s; toc-source-style2:none; "
		"toc-source-style3:none; toc-source-style4:none; "
		"toc-dest-style1:Contents 1; toc-dest-style2:Contents 2; "
		"toc-dest-style3:Contents 3; toc-dest-style4:Contents 4; "
		"toc-has-label1:0; toc-has-label2:0; toc-has-label3:0; "
		"toc-has-label4:0; "
		"toc-heading:Table of Figures; "
		"toc-heading-style:Contents Header; toc-has-heading:1; "
		"toc-indent1:0in; toc-indent2:0.25in; toc-indent3:0.5in; "
		"toc-indent4:0.75in; "
		"toc-tab-leader1:dot; toc-tab-leader2:dot; "
		"toc-tab-leader3:dot; toc-tab-leader4:dot",
		sStyle.utf8_str());
	return _insertTOCWithProps(sProps.utf8_str());
}

/*!
 * Insert a cross-reference, mirroring Word's Cross-reference dialog:
 * szTo is the reference type — "heading", "figure", "table",
 * "equation", "label:<name>" or "bookmark"; szTarget the item text
 * (or bookmark name); szShow what to insert — "text" (the REFed
 * text), "number" (label+number of a caption/heading), "page" or
 * "abovebelow".
 *
 * Heading and caption targets get a hidden "_Ref<digits>" bookmark
 * wrapped around them, like Word, so the inserted field keeps
 * tracking the paragraph. Text and number references are live
 * bookmark_ref fields; page is a page_ref field.
 */
UT_Error FV_View::cmdInsertCrossReference(const char * szTo,
										  const char * szTarget,
										  const char * szShow)
{
	UT_return_val_if_fail(szTarget && *szTarget, UT_ERROR);
	const char * szKind = (szTo && *szTo) ? szTo : "bookmark";
	const char * szWhat = (szShow && *szShow) ? szShow : "text";
	const bool bText = (0 != strcmp(szWhat, "page") &&
						0 != strcmp(szWhat, "abovebelow"));

	m_pDoc->beginUserAtomicGlob();
	_saveAndNotifyPieceTableChange();

	std::string sBookmark;
	bool bRet = false;
	if(0 == strcmp(szKind, "bookmark"))
	{
		FV_BookmarkSpan span;
		if(_findBookmarkSpan(szTarget, span))
		{
			sBookmark = szTarget;
			bRet = true;
		}
	}
	else
	{
		fl_BlockLayout * pTarget = _findXRefBlock(szKind, szTarget);
		if(pTarget)
		{
			// "number" = the label+number part only (up to ':')
			bRet = (UT_OK == _ensureRefBookmark(
						pTarget, bText && 0 == strcmp(szWhat, "number"),
						sBookmark));
		}
	}

	if(bRet)
	{
		if(0 == strcmp(szWhat, "page"))
		{
			_insertPageRefField(sBookmark.c_str());
		}
		else
		{
			_insertBookmarkRefField(sBookmark.c_str(),
									(0 == strcmp(szWhat, "abovebelow"))
									? "abovebelow" : "text");
		}
	}

	_restorePieceTableState();
	_generalUpdate();
	m_pDoc->endUserAtomicGlob();
	notifyListeners(AV_CHG_MOTION | AV_CHG_ALL);
	return bRet ? UT_OK : UT_ERROR;
}

/*!
 * All bookmark names usable as cross-reference targets, i.e. every
 * bookmark not used internally by the references machinery.
 */
void FV_View::getXRefBookmarks(std::vector<std::string> & names) const
{
	const UT_sint32 iCount = m_pDoc->getBookmarkCount();
	for(UT_sint32 i = 0; i < iCount; i++)
	{
		const std::string & s = m_pDoc->getNthBookmark(i);
		if(s.empty() || s[0] == '_')
		{
			continue;
		}
		names.push_back(s);
	}
}

/*!
 * The index-entry metadata key for a "_idx_<n>" bookmark:
 * "idx.<n>.<key>". The XE field has no run type in the piece table,
 * so the entry options Word stores in XE switches (subentry,
 * cross-reference, page-range bookmark, bold/italic page) live in
 * document metadata keyed by the bookmark's number.
 */
static std::string s_idxMetaKey(const std::string & sBookmark,
								const char * szKey)
{
	const char * p = sBookmark.c_str();
	if(0 == strncmp(p, FV_BM_IDX_PREFIX, strlen(FV_BM_IDX_PREFIX)))
	{
		p += strlen(FV_BM_IDX_PREFIX);
	}
	return std::string("idx.") + p + "." + szKey;
}

bool FV_View::_getIdxMeta(const std::string & sBookmark,
						  const char * szKey, std::string & sVal) const
{
	return m_pDoc->getMetaDataProp(
		s_idxMetaKey(sBookmark, szKey), sVal) && !sVal.empty();
}

void FV_View::_setIdxMeta(const std::string & sBookmark,
						  const char * szKey, const char * szVal)
{
	m_pDoc->setMetaDataProp(s_idxMetaKey(sBookmark, szKey),
							(szVal && *szVal) ? szVal : "");
}

/*!
 * Mark the selection (or the given literal text when nothing is
 * selected) as an index entry, mirroring Word's Mark Entry. The XE
 * options are stored on the mark's metadata: szSub appends
 * ":subentry" to the entry, szSee replaces the page number with a
 * cross-reference ("See X"), szRange makes the page span of another
 * bookmark the entry's page ("5–7"), bBold/bItalic format the page
 * number, bAll marks the first whole-word match in every paragraph
 * (Word's Mark All).
 */
UT_Error FV_View::cmdMarkIndexEntry(const char * szEntry,
									const char * szSub,
									const char * szSee,
									const char * szRange,
									bool bBold, bool bItalic, bool bAll)
{
	if(szRange && *szRange)
	{
		FV_BookmarkSpan span;
		UT_return_val_if_fail(_findBookmarkSpan(szRange, span), UT_ERROR);
	}
	if(!bAll)
	{
		char name[BOOKMARK_NAME_SIZE + 1];
		snprintf(name, sizeof(name), FV_BM_IDX_PREFIX "%u",
				 _nextBookmarkSuffix(FV_BM_IDX_PREFIX));
		// write the mark's metadata before inserting the bookmark —
		// same order as cmdInsertCitation's bib.* records
		_setIdxMeta(name, "sub", szSub);
		_setIdxMeta(name, "see", szSee);
		_setIdxMeta(name, "range", szRange);
		_setIdxMeta(name, "bold", bBold ? "1" : "");
		_setIdxMeta(name, "italic", bItalic ? "1" : "");
		return _markTextAsBookmark(szEntry, name);
	}

	// Mark All: the first whole-word, same-case match of the entry
	// (or the selection's text) in every paragraph not already marked.
	UT_UTF8String sWant;
	if(szEntry && *szEntry)
	{
		sWant = szEntry;
	}
	else if(!isSelectionEmpty())
	{
		PT_DocPosition a = getPoint(), b = getSelectionAnchor();
		if(a > b)
		{
			std::swap(a, b);
		}
		UT_UCS4Char * pText = getTextBetweenPos(a, b);
		if(pText)
		{
			sWant = UT_UCS4String(pText).utf8_str();
			DELETEPV(pText);
		}
	}
	UT_return_val_if_fail(sWant.size(), UT_ERROR);
	// whole-word search needs the literal entry text
	const std::string sFind(sWant.utf8_str());

	// Blocks covered by a generated references section are skipped,
	// and paragraphs already holding this entry.
	FV_BookmarkSpan spanIdx, spanToa, spanBib;
	const bool bHaveIdx = _findBookmarkSpan("_genidx", spanIdx);
	const bool bHaveToa = _findBookmarkSpan("_gentoa", spanToa);
	const bool bHaveBib = _findBookmarkSpan("_genbib", spanBib);
	std::vector<std::string> marks;
	_getBookmarksWithPrefix(FV_BM_IDX_PREFIX, marks);

	// First pass (read-only): collect the match ranges. Inserting
	// bookmarks mid-iteration would rebuild runs under the block
	// chain walk.
	std::vector<std::pair<PT_DocPosition,PT_DocPosition>> hits;
	fl_SectionLayout * pSection = m_pLayout->getFirstSection();
	while(pSection)
	{
		for (fl_ContainerLayout * pL = pSection->getFirstLayout(); pL;
		     pL = pL->getNext())
		{
			if (pL->getContainerType() != FL_CONTAINER_BLOCK)
			{
				continue;
			}
			fl_BlockLayout * pBlock = static_cast<fl_BlockLayout *>(pL);
			const PT_DocPosition posB0 = pBlock->getPosition(false);
			const PT_DocPosition posB1 =
				pBlock->getPosition(false) + pBlock->getLength() - 1;
			if((bHaveIdx && posB0 >= spanIdx.posStart &&
				posB0 <= spanIdx.posEnd) ||
			   (bHaveToa && posB0 >= spanToa.posStart &&
				posB0 <= spanToa.posEnd) ||
			   (bHaveBib && posB0 >= spanBib.posStart &&
				posB0 <= spanBib.posEnd))
			{
				continue;
			}
			bool bMarked = false;
			for(const std::string & m : marks)
			{
				FV_BookmarkSpan sp;
				if(_findBookmarkSpan(m.c_str(), sp) &&
				   sp.posFirst >= posB0 && sp.posFirst <= posB1)
				{
					UT_UTF8String sM;
					if(_getBookmarkText(m.c_str(), sM) &&
					   0 == strcmp(sM.utf8_str(), sFind.c_str()))
					{
						bMarked = true;
						break;
					}
				}
			}
			if(bMarked)
			{
				continue;
			}
			UT_UCS4Char * pText = getTextBetweenPos(posB0, posB1);
			if(!pText)
			{
				continue;
			}
			const UT_UTF8String sBlock(UT_UCS4String(pText).utf8_str());
			// first whole-word, same-case match
			const char * p = sBlock.utf8_str();
			const size_t iW = sFind.size();
			size_t off = std::string::npos;
			for(const char * q = p; (q = strstr(q, sFind.c_str())); q++)
			{
				const char prev = (q == p) ? 0 : q[-1];
				const char next = q[iW];
				if(!g_ascii_isalnum(prev) && !g_ascii_isalnum(next))
				{
					off = q - p;
					break;
				}
			}
			if(off == std::string::npos)
			{
				DELETEPV(pText);
				continue;
			}
			// byte offset != doc offset for non-ASCII text — walk
			// the UCS4 buffer
			UT_uint32 iU = 0;
			size_t iB = 0;
			while(pText[iU] && iB < off)
			{
				iB += g_unichar_to_utf8(pText[iU], nullptr);
				iU++;
			}
			const PT_DocPosition posM0 = posB0 + iU;
			iB = 0;
			while(pText[iU] && iB < iW)
			{
				iB += g_unichar_to_utf8(pText[iU], nullptr);
				iU++;
			}
			DELETEPV(pText);
			if(iU > 0)
			{
				hits.push_back(std::make_pair(posM0, posB0 + iU));
			}
		}
		pSection = static_cast<fl_SectionLayout *>(pSection->getNext());
	}

	// Second pass: wrap each match. Every mark adds two objects, so
	// later match positions shift by the marks already inserted.
	m_pDoc->beginUserAtomicGlob();
	_saveAndNotifyPieceTableChange();

	UT_uint32 iMarked = 0;
	for(const auto & h : hits)
	{
		char name[BOOKMARK_NAME_SIZE + 1];
		snprintf(name, sizeof(name), FV_BM_IDX_PREFIX "%u",
				 _nextBookmarkSuffix(FV_BM_IDX_PREFIX));
		const PT_DocPosition shift = 2 * iMarked;
		if(UT_OK == _bookmarkRange(h.first + shift, h.second + shift,
								   name))
		{
			_setIdxMeta(name, "sub", szSub);
			_setIdxMeta(name, "see", szSee);
			_setIdxMeta(name, "range", szRange);
			_setIdxMeta(name, "bold", bBold ? "1" : "");
			_setIdxMeta(name, "italic", bItalic ? "1" : "");
			iMarked++;
		}
	}

	_restorePieceTableState();
	_generalUpdate();
	m_pDoc->endUserAtomicGlob();
	notifyListeners(AV_CHG_MOTION | AV_CHG_ALL);
	return iMarked ? UT_OK : UT_ERROR;
}

/*!
 * Mark the selection (or the given literal text) as a table of
 * authorities citation in the given category, mirroring Word's
 * Mark Citation.
 */
UT_Error FV_View::cmdMarkCitation(const char * szCategory,
								  const char * szCitation)
{
	UT_return_val_if_fail(szCategory && *szCategory, UT_ERROR);
	UT_UTF8String sPrefix =
		UT_UTF8String_sprintf(FV_BM_TOA_PREFIX "%s_", szCategory);
	UT_UTF8String sName =
		UT_UTF8String_sprintf("%s%u", sPrefix.utf8_str(),
							  _nextBookmarkSuffix(sPrefix.utf8_str()));
	return _markTextAsBookmark(szCitation, sName.utf8_str());
}

/*!
 * Bookmark the selection under the given name, or insert the literal
 * text first and bookmark it when the selection is empty.
 */
UT_Error FV_View::_markTextAsBookmark(const char * szText,
									  const char * szBookmark)
{
	if(isSelectionEmpty())
	{
		UT_return_val_if_fail(szText && *szText, UT_ERROR);
		const UT_UCS4String sUCS4(szText);
		const PT_DocPosition pos = getPoint();
		if(!m_pDoc->insertSpan(pos, sUCS4.ucs4_str(), static_cast<UT_uint32>(sUCS4.length())))
		{
			return UT_ERROR;
		}
		setPoint(pos);
		m_Selection.setMode(FV_SelectionMode_Single);
		m_Selection.setSelectionAnchor(static_cast<PT_DocPosition>(pos + sUCS4.length()));
	}
	UT_Error err = cmdInsertBookmark(szBookmark);
	// Drop the selection so a subsequent generated-section insert
	// cannot delete the marked text, and move the point after the
	// bookmark so paragraph breaks do not split its markers.
	m_Selection.clearSelection();
	FV_BookmarkSpan span;
	if(_findBookmarkSpan(szBookmark, span))
	{
		setPoint(span.posEnd + 1);
	}
	return err;
}

/*!
 * Collect all marked entries carrying the given bookmark prefix into
 * sorted, grouped reference entries ready for section generation.
 * Entry text may contain a ':' separating main entry and subentry.
 */
void FV_View::_collectMarkedEntries(const char * szPrefix,
									std::vector<FV_RefEntry> & entries) const
{
	std::vector<std::string> names;
	_getBookmarksWithPrefix(szPrefix, names);

	// Group identical entry text so repeated marks merge their page
	// numbers like Word does. The "sub"/"see"/"range" options of a
	// mark live in its idx.<n>.* metadata (the XE switches we have no
	// field type for).
	std::vector<UT_UTF8String> keys;
	std::vector<std::vector<std::string>> grouped;
	std::vector<std::vector<UT_UTF8String>> groupedSees;
	std::vector<std::vector<UT_UTF8String>> groupedRanges;
	for(const std::string & s : names)
	{
		UT_UTF8String sText;
		if(!_getBookmarkText(s.c_str(), sText) || !sText.size())
		{
			continue;
		}
		std::string sSub, sSee, sRange;
		_getIdxMeta(s, "sub", sSub);
		_getIdxMeta(s, "see", sSee);
		_getIdxMeta(s, "range", sRange);
		if(!sSub.empty())
		{
			sText += ":";
			sText += sSub.c_str();
		}
		bool bFound = false;
		for(UT_uint32 i = 0; i < keys.size(); i++)
		{
			if(0 == strcmp(keys[i].utf8_str(), sText.utf8_str()))
			{
				if(sSee.empty() && sRange.empty())
				{
					grouped[i].push_back(s);
				}
				else if(!sSee.empty())
				{
					groupedSees[i].push_back(sSee.c_str());
				}
				else
				{
					groupedRanges[i].push_back(sRange.c_str());
				}
				bFound = true;
				break;
			}
		}
		if(!bFound)
		{
			keys.push_back(sText);
			if(sSee.empty() && sRange.empty())
			{
				grouped.push_back({s});
				groupedSees.push_back({});
				groupedRanges.push_back({});
			}
			else
			{
				grouped.push_back({});
				groupedSees.push_back(
					sSee.empty() ? std::vector<UT_UTF8String>{}
						: std::vector<UT_UTF8String>{sSee.c_str()});
				groupedRanges.push_back(
					sRange.empty() ? std::vector<UT_UTF8String>{}
						: std::vector<UT_UTF8String>{sRange.c_str()});
			}
		}
	}

	// Sort by entry text, case-insensitive.
	std::vector<UT_uint32> order(keys.size());
	for(UT_uint32 i = 0; i < keys.size(); i++)
	{
		order[i] = i;
	}
	std::sort(order.begin(), order.end(),
			  [&](UT_uint32 a, UT_uint32 b)
			  {
				  gchar * ca = g_utf8_casefold(keys[a].utf8_str(), -1);
				  gchar * cb = g_utf8_casefold(keys[b].utf8_str(), -1);
				  const int r = g_utf8_collate(ca, cb);
				  g_free(ca);
				  g_free(cb);
				  return r < 0;
			  });

	for(UT_uint32 i : order)
	{
		const std::string sKey(keys[i].utf8_str());
		const size_t iColon = sKey.find(':');
		FV_RefEntry * pE = nullptr;
		if(iColon != std::string::npos && iColon + 1 < sKey.size())
		{
			// "Main:Sub" becomes a level-1 header plus a level-2 entry.
			FV_RefEntry eMain;
			eMain.sText = sKey.substr(0, iColon).c_str();
			eMain.iLevel = 1;
			eMain.bCategory = true;
			entries.push_back(eMain);
			FV_RefEntry eSub;
			eSub.sText = sKey.substr(iColon + 1).c_str();
			eSub.iLevel = 2;
			entries.push_back(eSub);
			pE = &entries.back();
		}
		else
		{
			FV_RefEntry e;
			e.sText = keys[i];
			e.iLevel = 1;
			entries.push_back(e);
			pE = &entries.back();
		}
		pE->bookmarks = grouped[i];
		pE->seeRefs = groupedSees[i];
		// a page-range mark renders the referenced bookmark's page
		// span literally ("5–7")
		for(const UT_UTF8String & sRange : groupedRanges[i])
		{
			FV_BookmarkSpan sp;
			if(_findBookmarkSpan(sRange.utf8_str(), sp))
			{
				const UT_uint32 p0 = _pageOfDocPosition(sp.posFirst);
				const UT_uint32 p1 = _pageOfDocPosition(sp.posLast);
				if(p0)
				{
					pE->literalPages.push_back(
						(p1 && p1 != p0)
						? UT_UTF8String_sprintf("%u–%u", p0, p1)
						: UT_UTF8String_sprintf("%u", p0));
					continue;
				}
			}
			pE->literalPages.push_back("?");
		}
	}
}

/*!
 * Insert (or regenerate) the alphabetical index of all _idx_ marked
 * entries, mirroring Word's Insert Index / Update Index with its
 * default letter headings (\h "A").
 */
UT_Error FV_View::cmdInsertIndex(void)
{
	std::vector<FV_RefEntry> entries;
	_collectMarkedEntries(FV_BM_IDX_PREFIX, entries);

	// Word's default index groups entries under a letter heading;
	// entries are already sorted, so emit one when the initial
	// changes.
	std::vector<FV_RefEntry> withLetters;
	UT_UCS4Char cLast = 0;
	for(const FV_RefEntry & e : entries)
	{
		if(e.sText.size() && !e.bCategory)
		{
			const UT_UCS4String sU(e.sText.utf8_str());
			const UT_UCS4Char c =
				sU.size() ? g_unichar_toupper(sU[0]) : 0;
			if(c && c != cLast)
			{
				FV_RefEntry eLetter;
				eLetter.sText = UT_UCS4String(&c, 1).utf8_str();
				eLetter.iLevel = 1;
				eLetter.bCategory = true;
				withLetters.push_back(eLetter);
				cLast = c;
			}
		}
		withLetters.push_back(e);
	}
	_regenerateSection("_genidx", "Index", "Index Heading", withLetters);
	return UT_OK;
}

/*!
 * Insert (or regenerate) the table of authorities of all _toa_ marked
 * citations, grouped by category like Word's Insert Table of
 * Authorities.
 */
UT_Error FV_View::cmdInsertTOA(void)
{
	static const char * s_Cats[] =
		{ "cases", "statutes", "regulations", "other" };
	static const char * s_CatNames[] =
		{ "Cases", "Statutes", "Regulations", "Other Authorities" };

	std::vector<FV_RefEntry> entries;
	for(UT_uint32 c = 0; c < G_N_ELEMENTS(s_Cats); c++)
	{
		const UT_UTF8String sPrefix =
			UT_UTF8String_sprintf(FV_BM_TOA_PREFIX "%s_", s_Cats[c]);
		std::vector<FV_RefEntry> catEntries;
		_collectMarkedEntries(sPrefix.utf8_str(), catEntries);
		if(catEntries.empty())
		{
			continue;
		}
		FV_RefEntry eCat;
		eCat.sText = s_CatNames[c];
		eCat.iLevel = 1;
		eCat.bCategory = true;
		entries.push_back(eCat);
		entries.insert(entries.end(), catEntries.begin(), catEntries.end());
	}
	_regenerateSection("_gentoa", "Table of Authorities",
					   "TOA Heading", entries);
	return UT_OK;
}

/*!
 * Insert an inline citation "(Author, Year)" bookmarked as _bib_<n>
 * and store the full source record in the document metadata as
 * bib.<n>.author/.year/.title/.publisher/.type, mirroring Word's
 * Insert Citation. szFields is pipe-separated:
 * "author|year|title|publisher|type".
 */
UT_Error FV_View::cmdInsertCitation(const char * szFields)
{
	UT_return_val_if_fail(szFields && *szFields, UT_ERROR);
	char fields[5][256] = {{0}};
	{
		const char * p = szFields;
		for(UT_uint32 i = 0; i < 5 && p; i++)
		{
			const char * q = strchr(p, '|');
			const size_t len = q ? static_cast<size_t>(q - p) : strlen(p);  // NOSONAR cpp:S5813 — audited safe: argument is terminated by construction
			strncpy(fields[i], p, len > 255 ? 255 : len);
			p = q ? q + 1 : nullptr;
		}
	}
	UT_return_val_if_fail(*fields[0] || *fields[2], UT_ERROR);

	const UT_uint32 n = _nextBookmarkSuffix(FV_BM_BIB_PREFIX);
	const std::string sKey = UT_UTF8String_sprintf("bib.%u", n).utf8_str();
	static const char * s_Names[5] =
		{ "author", "year", "title", "publisher", "type" };
	for(UT_uint32 i = 0; i < 5; i++)
	{
		if(*fields[i])
		{
			m_pDoc->setMetaDataProp(sKey + "." + s_Names[i], fields[i]);
		}
	}

	const UT_UTF8String sInline = *fields[0]
		? UT_UTF8String_sprintf("(%s, %s)", fields[0], fields[1])
		: UT_UTF8String_sprintf("(%s)", fields[2]);
	const UT_UTF8String sBookmark =
		UT_UTF8String_sprintf(FV_BM_BIB_PREFIX "%u", n);
	return _markTextAsBookmark(sInline.utf8_str(), sBookmark.utf8_str());
}

/*!
 * All stored bibliography source records for the Manage Sources
 * popover and the bibliography generator.
 */
void FV_View::getBibSources(std::vector<FV_BibSource> & sources) const
{
	const std::map<std::string,std::string> & meta = m_pDoc->getMetaData();
	for(const auto & kv : meta)
	{
		const std::string & key = kv.first;
		if(key.compare(0, 4, "bib.") != 0)
		{
			continue;
		}
		const size_t dot = key.find('.', 4);
		if(dot == std::string::npos)
		{
			continue;
		}
		const UT_uint32 n = static_cast<const UT_uint32>(strtoul(key.c_str() + 4, nullptr, 10));
		const std::string sField = key.substr(dot + 1);
		FV_BibSource * pSrc = nullptr;
		for(FV_BibSource & s : sources)
		{
			if(s.n == n)
			{
				pSrc = &s;
				break;
			}
		}
		if(!pSrc)
		{
			FV_BibSource s;
			s.n = n;
			sources.push_back(s);
			pSrc = &sources.back();
		}
		if(sField == "author") pSrc->author = kv.second;
		else if(sField == "year") pSrc->year = kv.second;
		else if(sField == "title") pSrc->title = kv.second;
		else if(sField == "publisher") pSrc->publisher = kv.second;
		else if(sField == "type") pSrc->type = kv.second;
	}
}

/*!
 * Delete a stored bibliography source and its inline _bib_<n>
 * bookmark, backing the Manage Sources list's delete action.
 */
void FV_View::cmdDeleteBibSource(UT_uint32 n)
{
	const std::string sKey = UT_UTF8String_sprintf("bib.%u", n).utf8_str();
	static const char * s_Names[5] =
		{ "author", "year", "title", "publisher", "type" };
	for(UT_uint32 i = 0; i < 5; i++)
	{
		m_pDoc->setMetaDataProp(sKey + "." + s_Names[i], "");
	}
	const UT_UTF8String sBookmark =
		UT_UTF8String_sprintf(FV_BM_BIB_PREFIX "%u", n);
	_deleteBookmark(sBookmark.utf8_str(), true);
	_generalUpdate();
}

/*!
 * Insert (or regenerate) the bibliography of all stored sources in
 * the requested style, mirroring Word's Bibliography gallery.
 * szStyle is "apa", "mla", "chicago" or "ieee".
 */
UT_Error FV_View::cmdInsertBibliography(const char * szStyle)
{
	UT_return_val_if_fail(szStyle && *szStyle, UT_ERROR);
	std::vector<FV_BibSource> sources;
	getBibSources(sources);
	UT_return_val_if_fail(!sources.empty(), UT_ERROR);

	std::sort(sources.begin(), sources.end(),
			  [](const FV_BibSource & a, const FV_BibSource & b)
			  {
				  if(a.author != b.author) return a.author < b.author;
				  return a.year < b.year;
			  });

	std::vector<FV_RefEntry> entries;
	for(const FV_BibSource & s : sources)
	{
		FV_RefEntry e;
		e.iLevel = 1;
		if(0 == strcmp(szStyle, "mla"))
		{
			// Author. Title. Publisher, Year.
			e.sText = UT_UTF8String_sprintf("%s. %s. %s, %s.",
				s.author.c_str(), s.title.c_str(),
				s.publisher.c_str(), s.year.c_str());
		}
		else if(0 == strcmp(szStyle, "chicago"))
		{
			// Author. Year. Title. Publisher.
			e.sText = UT_UTF8String_sprintf("%s. %s. %s. %s.",
				s.author.c_str(), s.year.c_str(),
				s.title.c_str(), s.publisher.c_str());
		}
		else if(0 == strcmp(szStyle, "ieee"))
		{
			// Author, "Title," Publisher, Year.
			e.sText = UT_UTF8String_sprintf("%s, \"%s,\" %s, %s.",
				s.author.c_str(), s.title.c_str(),
				s.publisher.c_str(), s.year.c_str());
		}
		else
		{
			// APA: Author (Year). Title. Publisher.
			e.sText = UT_UTF8String_sprintf("%s (%s). %s. %s.",
				s.author.c_str(), s.year.c_str(),
				s.title.c_str(), s.publisher.c_str());
		}
		entries.push_back(e);
	}
	_regenerateSection("_genbib", "Bibliography",
					   "Bibliography Heading", entries);
	return UT_OK;
}


/*****************************************************************/
UT_Error FV_View::cmdInsertField(const char* szName, const PP_PropertyVector & extra_attrs, const PP_PropertyVector & extra_props)
{
	bool bResult = true;

/*
  currently unused
  fl_BlockLayout* pBL = _findBlockAtPosition(getPoint());
*/

	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();
	_insertField(szName, extra_attrs, extra_props);


	// Signal PieceTable Changes have finished
	_restorePieceTableState();
	_generalUpdate();

	_fixInsertionPointCoords();
	if (!_ensureInsertionPointOnScreen())
	{
//
// Handle End of Paragraph case
//
		PT_DocPosition posEOD;
		getEditableBounds(true, posEOD);
		if(getPoint() == posEOD)
		{
			m_bPointEOL = true;
		}
		_fixInsertionPointCoords();
	}
	return bResult;
}

UT_Error FV_View::cmdInsertGraphic(const FG_ConstGraphicPtr& pFG)
{
	bool bDidGlob = false;

	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();

	if (!isSelectionEmpty() && !m_FrameEdit.isActive())
	{
		bDidGlob = true;
		m_pDoc->beginUserAtomicGlob();
		_deleteSelection();
	}
	else if(m_FrameEdit.isActive())
	{
	       m_FrameEdit.setPointInside();
	}
	/*
	  Create a unique identifier for the data item.
	*/
	UT_UUIDPtr uuid = m_pDoc->getNewUUID();
	UT_return_val_if_fail(uuid != nullptr, UT_ERROR);
	std::string s = uuid->toString().value_or("");

	UT_Error errorCode = _insertGraphic(pFG, s.c_str());
	if(m_FrameEdit.isActive())
	{
		m_FrameEdit.setMode(FV_FrameEdit_NOT_ACTIVE);
	}

	_restorePieceTableState();

	_generalUpdate();
	if (bDidGlob)
		m_pDoc->endUserAtomicGlob();
	_updateInsertionPoint();

	return errorCode;
}

UT_Error FV_View::cmdInsertPositionedGraphic(const FG_ConstGraphicPtr& pFG)
{
	fl_BlockLayout * pBlock = nullptr;
	fp_Run * pRun = nullptr;
	UT_sint32 xCaret, yCaret;
	UT_uint32 heightCaret;
	UT_sint32 xCaret2, yCaret2;
	bool bDirection;
	bool bEOL = false;
	_findPositionCoords(getPoint(), bEOL, xCaret, yCaret, xCaret2, yCaret2, heightCaret, bDirection, &pBlock, &pRun);
	UT_return_val_if_fail(pBlock,UT_ERROR);
	return	cmdInsertPositionedGraphic(pFG,xCaret,yCaret);

}


UT_Error FV_View::cmdInsertPositionedGraphic(const FG_ConstGraphicPtr& pFG, UT_sint32 mouseX, UT_sint32 mouseY)
{
	m_pDoc->beginUserAtomicGlob();

	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();

	if (!isSelectionEmpty())
	{
	       _clearSelection();
	}

	/*
	  Create a unique identifier for the data item.
	*/
	UT_UUIDPtr uuid = m_pDoc->getNewUUID();
	UT_return_val_if_fail(uuid != nullptr, UT_ERROR);
	std::string s = uuid->toString().value_or("");
	//
	// Find a document position close to the requested position
	//
	PT_DocPosition pos = getDocPositionFromXY(mouseX,mouseY);
	fl_BlockLayout * pBlock = getBlockAtPosition(pos);
	fp_Run *  pRun = nullptr;
	bool bEOL,bDir;
	bEOL = false;
	UT_sint32 x1,y1,x2,y2,iHeight;
	if(pBlock)
	{
		pRun = pBlock->findPointCoords(pos,bEOL,x1,y1,x2,y2,iHeight,bDir);
	}
	UT_nonnull_or_return(pRun, false);
	fp_Line * pLine = pRun->getLine();
	if(pLine == nullptr)
	{
	        return false;
	}

	// Also get max width, height

	fl_DocSectionLayout * pDSL = pBlock->getDocSectionLayout();
	double maxW = static_cast<double>(pDSL->getActualColumnWidth())*0.5/UT_LAYOUT_RESOLUTION;
	double maxH = static_cast<double>(pDSL->getActualColumnHeight())*0.5/ UT_LAYOUT_RESOLUTION;
	//
	// OK calculate all the properties of this image
	//
	std::string sWidth;
	std::string sHeight;
	double ratw = 1.0;
	double rath = 1.0;
	double rat = 1.0;
	double dw = static_cast<double>(pFG->getWidth());
	double dh = static_cast<double>(pFG->getHeight());

	/* SVG artwork without an intrinsic size returns 0 here and the
	 * frame would render as an invisible 0x0 box — fall back to a
	 * Word-like default extent */
	if (dw <= 0.0)
		dw = 1.5;
	if (dh <= 0.0)
		dh = 1.5;

	if(dw > maxW/2.)
	{
	     ratw = maxW/dw;
	}
	if(dh > maxH/2.)
	{
	     rath = maxH/dh;
	}
	if(ratw < rath)
	{
	    rat = ratw;
	}
	else
	{
	    rat = rath;
	}
	// This preserves the aspect ratio and limits the size of the images
	dw = dw*rat;
	dh = dh*rat;
	sWidth =  UT_formatDimensionedValue(dw,"in", nullptr);
	sHeight =  UT_formatDimensionedValue(dh,"in", nullptr);
//
// Create a dataid for the object
//

	const char * dataID = pFG->createDataItem(m_pDoc, s.c_str());
	if (!dataID)
	{
		return UT_ERROR;
	}
	std::string sFrameProps;
	std::string sProp;
	std::string sVal;
	sProp = "frame-type";
	sVal = "image";
	UT_std_string_setProperty(sFrameProps, sProp, sVal);
//
// Turn off the borders.
//
	sProp = "top-style";
	sVal = "none";
	UT_std_string_setProperty(sFrameProps, sProp, sVal);
	sProp = "right-style";
	UT_std_string_setProperty(sFrameProps, sProp, sVal);
	sProp = "left-style";
	UT_std_string_setProperty(sFrameProps, sProp, sVal);
	sProp = "bot-style";
	UT_std_string_setProperty(sFrameProps, sProp, sVal);
//
// Set width/Height
//
	sProp = "frame-width";
	sVal = sWidth;
	UT_std_string_setProperty(sFrameProps, sProp, sVal);
	sProp = "frame-height";
	sVal = sHeight;
	UT_std_string_setProperty(sFrameProps, sProp, sVal);
	double xpos = 0.0;
	double ypos= 0.0;

	sProp = "position-to";
	sVal = "column-above-text";
	UT_std_string_setProperty(sFrameProps, sProp, sVal);
	if(isInHdrFtr(pos))
	{
		clearHdrFtrEdit();
		warpInsPtToXY(0,0,false);
		pos = getPoint();
	}

//
// Now calculate the Y offset to the Column
//
	fp_Column * pCol = static_cast<fp_Column *>(pLine->getColumn());
	UT_sint32 ixoff,iyoff;
	fp_Page * pPage = pCol->getPage();
	pPage->getScreenOffsets(static_cast<fp_Container *>(pCol),ixoff,iyoff);
	iHeight = static_cast<UT_sint32>(dh*UT_LAYOUT_RESOLUTION);
	UT_sint32 iposy = mouseY - iyoff - iHeight/2;
	ypos = static_cast<double>(iposy)/static_cast<double>(UT_LAYOUT_RESOLUTION);
	sProp = "frame-col-ypos";
	sVal = UT_formatDimensionedValue(ypos,"in", nullptr);
	UT_std_string_setProperty(sFrameProps, sProp, sVal);
	sProp = "wrap-mode";
	sVal = "wrapped-both";
	UT_std_string_setProperty(sFrameProps, sProp, sVal);
	UT_sint32 iWidth = static_cast<UT_sint32>(dw * UT_LAYOUT_RESOLUTION);
	UT_sint32 iposx = mouseX - ixoff - iWidth/2;
	UT_sint32 iColW = static_cast<UT_sint32>(maxW*2.*UT_LAYOUT_RESOLUTION);
	if((iposx + iWidth) > (pCol->getX() + iColW))
	{
	  iposx = iColW - iWidth - pCol->getX();
	}
	if(iposx < pCol->getX())
	{
	      iposx = 0;
	}

	UT_DEBUGMSG(("iposx %d pCol->getX() %d \n",iposx,pCol->getX()));
	xpos =  static_cast<double>(iposx)/static_cast<double>(UT_LAYOUT_RESOLUTION);

	sProp = "frame-col-xpos";
	sVal = UT_formatDimensionedValue(xpos, "in", nullptr);
	UT_DEBUGMSG((" %s %s \n", sProp.c_str(), sVal.c_str()));
	UT_std_string_setProperty(sFrameProps, sProp, sVal);
//
// Wrapped Mode
//
	sProp = "wrap-mode";
	sVal = "wrapped-both";
	UT_std_string_setProperty(sFrameProps, sProp, sVal);
//
// Now define the Frame attributes strux
//
	PP_PropertyVector attributes = {
		PT_STRUX_IMAGE_DATAID, dataID,
		"props", sFrameProps
	};
//
// This should place the the frame strux immediately after the block containing
// position posXY.
// It returns the Frag_Strux of the new frame.
//
	fl_BlockLayout * pBL = pBlock;
	if((pBL == nullptr) || (pRun == nullptr))
	{
	  return UT_ERROR;
	}
	fl_BlockLayout * pPrevBL = pBL;
	while(pBL && ((pBL->myContainingLayout()->getContainerType() == FL_CONTAINER_ENDNOTE) || (pBL->myContainingLayout()->getContainerType() == FL_CONTAINER_FOOTNOTE) || (pBL->myContainingLayout()->getContainerType() == FL_CONTAINER_TOC)|| (pBL->myContainingLayout()->getContainerType() == FL_CONTAINER_FRAME)))
	{
        UT_DEBUGMSG(("Skipping Block %p \n", static_cast<void*>(pBL)));
		pPrevBL = pBL;
		pBL = pBL->getPrevBlockInDocument();
	}
	if(pBL == nullptr)
	{
		pBL = pPrevBL;
	}
	UT_ASSERT((pBL->myContainingLayout()->getContainerType() != FL_CONTAINER_HDRFTR) 
		  && (pBL->myContainingLayout()->getContainerType() != FL_CONTAINER_SHADOW));
	pos = pBL->getPosition();
	pf_Frag_Strux * pfFrame = nullptr;
	m_pDoc->insertStrux(pos, PTX_SectionFrame, attributes, PP_NOPROPS, &pfFrame);
	PT_DocPosition posFrame = pfFrame->getPos();
	m_pDoc->insertStrux(posFrame+1,PTX_EndFrame);
	insertParaBreakIfNeededAtPos(posFrame+2);

	// Signal PieceTable Changes have finished
	_restorePieceTableState();
	m_pDoc->endUserAtomicGlob();
	_generalUpdate();
	if(!isPointLegal())
	{
	      _makePointLegal();
	}
	_ensureInsertionPointOnScreen();
	notifyListeners(AV_CHG_MOTION | AV_CHG_ALL);
	return UT_OK;
}

/*!
 * This method inserts a MathML object and it's Latex representation
 * at the current insertion point.
 * It leaves the Object selected so it can be altered as needed.
 */
bool FV_View::cmdInsertLatexMath(UT_UTF8String & sLatex,
						   UT_UTF8String & sMath, bool compact)
{
  //
  // First create the Data Items
  //
        UT_UTF8String sMathName;
        UT_UTF8String sLatexName;
        sMathName = "MathLatex";
	sLatexName = "LatexMath";
	/*
	  Create a unique identifier for the data item.
	*/
	UT_UUIDPtr uuid = m_pDoc->getNewUUID();
	UT_return_val_if_fail(uuid != nullptr, false);
	auto result = uuid->toString();
	if (result.has_value()) {
		std::string s = result.value();
		sMathName += s;
		sLatexName += s;
	}

	UT_DEBUGMSG(("Inserting latex id name %s \n",sLatexName.utf8_str()));
	//
	// Insert these into the Piece Table
	//
	UT_ByteBufPtr mathBuf(new UT_ByteBuf);
	UT_ByteBufPtr latexBuf(new UT_ByteBuf);
	mathBuf->ins(0, reinterpret_cast<const UT_Byte *>(sMath.utf8_str()), static_cast<UT_uint32>(sMath.byteLength()));
	latexBuf->ins(0, reinterpret_cast<const UT_Byte *>(sLatex.utf8_str()), static_cast<UT_uint32>(sLatex.byteLength()));
	if (!m_pDoc->createDataItem(sMathName.utf8_str(), false, mathBuf, "", nullptr))
		return false;
	if (!m_pDoc->createDataItem(sLatexName.utf8_str(), false, latexBuf, "", nullptr))
		return false;

	// OK Insert the MathML Object
	PP_PropertyVector atts = {
		"dataid", sMathName.utf8_str(),
		"latexid", sLatexName.utf8_str(),
		"props", ""
	};

	const gchar *cur_style = nullptr;
	getStyle(&cur_style);
	if((cur_style != nullptr) && (*cur_style) && (strcmp(cur_style,"None") != 0))
	{
		atts.push_back(PT_STYLE_ATTRIBUTE_NAME);
		atts.push_back(cur_style);
	}

	bool bDidGlob = false;
	PP_PropertyVector props;

	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();
	PT_DocPosition pos = getPoint();
	if (!isSelectionEmpty())
	{
		getCharFormat(props, false, pos);
		bDidGlob = true;
		m_pDoc->beginUserAtomicGlob();
		_deleteSelection();
	}
	else
	{
		getCharFormat(props, false, pos);
	}
	pos = getPoint();

	std::string sNewProps;
	ASSERT_PV_SIZE(props);
	for(auto iter = props.cbegin(); iter != props.cend(); iter += 2) {
		UT_std_string_setProperty(sNewProps, *iter, *(iter + 1));
	}

	UT_std_string_setProperty(sNewProps, "display", compact ? "inline": "block");
	atts[5] = sNewProps;
	m_pDoc->insertObject(pos, PTO_Math, atts, PP_NOPROPS);

	if (bDidGlob)
		m_pDoc->endUserAtomicGlob();

	_generalUpdate();
	_restorePieceTableState();
	cmdSelect(pos,pos+1);
	return true;
}

/*!
 * This method inserts a MathML object at the point presented.
 * It assumes that a data item with a name of the supplied filename has
 * already been inserted.
 */
bool FV_View::cmdInsertMathML(const char * szUID,PT_DocPosition pos)
{
	UT_DebugOnly<PT_DocPosition> posDebug = pos;
	UT_DEBUGMSG(("Insert Math Object at %d name %s \n",static_cast<PT_DocPosition>(posDebug),szUID));

	PP_PropertyVector atts = {
		"dataid", szUID
	};
	const gchar *cur_style = nullptr;
	getStyle(&cur_style);
	if((cur_style != nullptr) && (*cur_style) && (strcmp(cur_style,"None") != 0))
	{
		atts.push_back(PT_STYLE_ATTRIBUTE_NAME);
		atts.push_back(cur_style);
	}
	bool bDidGlob = false;

	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();

	if (!isSelectionEmpty())
	{
		bDidGlob = true;
		m_pDoc->beginUserAtomicGlob();
		_deleteSelection();
	}
	_makePointLegal();
	PP_PropertyVector props;
	getCharFormat(props, false, getPoint());
	m_pDoc->insertObject(getPoint(), PTO_Math, atts, props);

	if (bDidGlob)
		m_pDoc->endUserAtomicGlob();

	_generalUpdate();

	_restorePieceTableState();
	_updateInsertionPoint();
	return true;
}


/*!
 * This method inserts a Embed object at the point presented.
 * The calling routine should pass in a pointer to bytebuf that represents the
 * object.
 * Also needed are strings for the Mime-type and the type of Embeded object.
 *
 * eg for a GNOME-Office chart we'll have MIME-TYPE "application/chart+xml"
 * and sProps="embed-type: GOChart";
 */
bool FV_View::cmdInsertEmbed(const UT_ConstByteBufPtr & pBuf, PT_DocPosition pos, const char * szMime, const char * szProps,
							 const UT_ConstByteBufPtr & pSnapshot, const char * szSnapshotMime)
{
	std::string sUID = "obj-";
	UT_UUIDPtr uuid = m_pDoc->getNewUUID();
	UT_return_val_if_fail(uuid != nullptr, false);
	auto result = uuid->toString();
	if (result) {
		sUID += result.value();
	}

	PP_PropertyVector atts = {
		"dataid", sUID,
		"props", ""
	};
	const gchar *cur_style = nullptr;
	UT_String sBuf(reinterpret_cast<const char *>(pBuf->getPointer(0)),pBuf->getLength());
	UT_DEBUGMSG(("Chart text is... \n %s \n",sBuf.c_str()));
	bool created = m_pDoc->createDataItem(sUID.c_str(), false, pBuf, szMime, nullptr);
	if(!created)
	{
	    return created;
	}
	/* poster data item in the embed-manager "snapshot-png-<dataid>"
	 * slot so the object has something to render before it is ever
	 * played/edited (and on platforms without a playback backend) */
	if (pSnapshot && pSnapshot->getLength())
	{
		std::string sSnapID = "snapshot-png-";
		sSnapID += sUID;
		m_pDoc->createDataItem(sSnapID.c_str(), false, pSnapshot,
							   (szSnapshotMime && *szSnapshotMime) ?
							   szSnapshotMime : "image/png", nullptr);
	}
	getStyle(&cur_style);
	if((cur_style != nullptr) && (*cur_style) && (strcmp(cur_style,"None") != 0))
	{
		atts.push_back(PT_STYLE_ATTRIBUTE_NAME);
		atts.push_back(cur_style);
	}
	bool bDidGlob = false;
	PP_PropertyVector props;

	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();

	if (!isSelectionEmpty())
	{
		bDidGlob = true;
		m_pDoc->beginUserAtomicGlob();
		_deleteSelection();
		// Reevaluate pos after deleting the selection
		pos = getPoint();
	}
	getCharFormat(props, false, pos);

	std::string sFullProps;
	for(auto iter = props.cbegin(); iter != props.cend(); iter += 2) {
		UT_std_string_setProperty(sFullProps, *iter, *(iter + 1));
	}

	UT_DEBUGMSG(("Supplied props %s \n", szProps));
	UT_std_string_addPropertyString(sFullProps, szProps);
	UT_DEBUGMSG(("Property String at Update Object is %s \n", sFullProps.c_str()));
	atts[3] = sFullProps;
	m_pDoc->insertObject(pos, PTO_Embed, atts, PP_NOPROPS);
	if (bDidGlob)
		m_pDoc->endUserAtomicGlob();

	_generalUpdate();

	_restorePieceTableState();
	_updateInsertionPoint();
	cmdSelect(pos,pos+1);
	return true;
}

/*!
 * This method updates the Embedded object currently selected with a new
 * object defined with the supplied bytebuffer, as well as strings to represent
 * the MIME/Type and Object type.
 * 
 * eg for a GNOME-Office chart we'll have MIME-TYPE "application/chart+xml"
 * and sProps="embed-type: GOChart";
 */
bool FV_View::cmdUpdateEmbed(const UT_ConstByteBufPtr & pBuf, const char * szMime, const char * szProps)
{
	if (isSelectionEmpty())
	{
	     return false;
	}
	PT_DocPosition pos1 = getPoint();
	PT_DocPosition pos2 = getSelectionAnchor();
	PT_DocPosition posTemp = 0;
	if(pos2 < pos1)
	{
	  posTemp = pos2;
	  pos2 = pos1;
	  pos1 = posTemp;
	}
	fl_BlockLayout * pBL =	getCurrentBlock();
	if(!pBL)
		return false;
	fp_Run * pRun;
	UT_sint32 xPoint,yPoint,xPoint2,yPoint2,iPointHeight;
	bool bDirection;
	pRun = pBL->findPointCoords(pos1, false, xPoint,
								yPoint, xPoint2, yPoint2,
								iPointHeight, bDirection);
	if(pRun && (pRun->getType() != FPRUN_EMBED) )
	{
	  pos1 = pos2;
	}
	pRun = pBL->findPointCoords(pos1, false, xPoint,
								yPoint, xPoint2, yPoint2,
								iPointHeight, bDirection);
	if(pRun == nullptr)
	{
	  return false;
	}
	if(pRun->getType() != FPRUN_EMBED)
	{
	  return false;
	}

	std::string sUID="obj-";
	UT_UUIDPtr uuid = m_pDoc->getNewUUID();
	UT_return_val_if_fail(uuid != nullptr, false);
	auto result = uuid->toString();
	if (result) {
		sUID += result.value();
	}
	PP_PropertyVector atts = {
		"dataid", sUID,
		"props", ""
	};

	bool bres = m_pDoc->createDataItem(sUID.c_str(),false,pBuf, szMime, nullptr);
	UT_return_val_if_fail(bres,false)

	const gchar *cur_style = nullptr;
	getStyle(&cur_style);
	if((cur_style != nullptr) && (*cur_style) && (strcmp(cur_style,"None") != 0))
	{
		atts.push_back(PT_STYLE_ATTRIBUTE_NAME);
		atts.push_back(cur_style);
	}
	PP_PropertyVector props;

	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();
	m_pDoc->beginUserAtomicGlob();
	getCharFormat(props, false, pos1);
	std::string sFullProps;

	ASSERT_PV_SIZE(props);

	for (auto iter = props.cbegin(); iter != props.cend(); iter += 2) {
		xxx_UT_DEBUGMSG(("Update Embed Prop %s val %s \n", props[i], props[i+1]));
	    UT_std_string_setProperty(sFullProps, *iter, *(iter + 1));
	}

	UT_DEBUGMSG(("Supplied props %s \n", szProps));
	UT_std_string_addPropertyString(sFullProps, szProps);
	atts[3] = sFullProps;
	UT_DEBUGMSG(("Property String at Update Object is %s \n", sFullProps.c_str()));
	_deleteSelection();
	m_pDoc->insertObject(pos1, PTO_Embed, atts, PP_NOPROPS);
	m_pDoc->endUserAtomicGlob();

	_generalUpdate();
	_restorePieceTableState();
	_updateInsertionPoint();
	cmdSelect(pos1,pos1+1);
	return true;
}

/*!
 * This method updates the Embedded object in pRun with a new
 * object defined with the supplied bytebuffer, as well as strings to represent
 * the MIME/Type and Object type.
 * 
 * eg for a GNOME-Office chart we'll have MIME-TYPE "application/chart+xml"
 * and sProps="embed-type: GOChart";
 */
bool FV_View::cmdUpdateEmbed(fp_Run * pRun, const UT_ConstByteBufPtr & pBuf, const char * szMime, const char * szProps)
{
	if(pRun == nullptr || pRun->getType() != FPRUN_EMBED)
	{
	  return false;
	}
	PT_DocPosition pos;
	bool flag;
	pRun->mapXYToPosition(0, 0, pos, flag, flag, flag);
	cmdSelect (pos, pos+1);
	std::string sUID = "obj-";
	std::string s;
	UT_UUIDPtr uuid = m_pDoc->getNewUUID();
	UT_return_val_if_fail(uuid != nullptr, false);
	auto result = uuid->toString();
	if (result) {
		sUID += result.value();
	}

	PP_PropertyVector atts = {
		"dataid", sUID,
		"props", ""
	};
	bool bres = m_pDoc->createDataItem(sUID.c_str(), false, pBuf, szMime, nullptr);
	UT_return_val_if_fail(bres, false)
	const gchar *cur_style = nullptr;
	getStyle(&cur_style);
	if((cur_style != nullptr) && (*cur_style) && (strcmp(cur_style,"None") != 0))
	{
		atts.push_back(PT_STYLE_ATTRIBUTE_NAME);
		atts.push_back(cur_style);
	}

	PP_PropertyVector props;

	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();
	m_pDoc->beginUserAtomicGlob();
	getCharFormat(props, false, pos);

	std::string sFullProps;
	ASSERT_PV_SIZE(props);
	for(auto iter = props.cbegin(); iter != props.cend(); iter += 2) {

		bool remove = false;
		const std::string & prop = *iter;
		// Filter out size properties
		if (prop == "width" || prop == "height" ||
			prop == "descent" || prop == "ascent") {
			remove = true;
		}
	    xxx_UT_DEBUGMSG(("Update Embed Prop %s val %s \n",props[i],props[i+1]));
	    UT_std_string_setProperty(sFullProps, prop, remove ? "" : *(iter + 1));
	}
	UT_DEBUGMSG(("Supplied props %s \n", szProps));
	UT_std_string_addPropertyString(sFullProps, szProps);
	atts[3] = sFullProps;
	UT_DEBUGMSG(("Property String at Update Object is %s \n", sFullProps.c_str()));
	m_pDoc->changeSpanFmt(PTC_AddFmt, pos, pos + 1, atts, PP_NOPROPS);
	m_pDoc->endUserAtomicGlob();

	_generalUpdate();
	_restorePieceTableState();
	_updateInsertionPoint();
	cmdSelect(pos,pos+1);
	return true;
}

/*!
 * This method deletes the Embedded object in pRun.
 */
bool FV_View::cmdDeleteEmbed(fp_Run * pRun)
{
	if(pRun == nullptr || pRun->getType() != FPRUN_EMBED)
	{
	  return false;
	}
	PT_DocPosition pos;
	bool flag;
	pRun->mapXYToPosition(0, 0, pos, flag, flag, flag);
	cmdSelect (pos, pos+1);
	_saveAndNotifyPieceTableChange();
	m_pDoc->beginUserAtomicGlob();
	_deleteSelection();
	m_pDoc->endUserAtomicGlob();

	_generalUpdate();
	_restorePieceTableState();
	_updateInsertionPoint();
	cmdSelect(pos,pos);
	return true;
}

/*!
 * This method inserts an image at the strux of type iStruxType at the 
 * point given by ipos.
 * This is useful for speficifying images as backgrounds to pages and cells.
 */
UT_Error FV_View::cmdInsertGraphicAtStrux(const FG_ConstGraphicPtr& pFG, PT_DocPosition iPos, PTStruxType iStruxType)
{
	bool bDidGlob = false;

	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();

	/*
	  Create a unique identifier for the data item.
	*/
	UT_UUIDPtr uuid = m_pDoc->getNewUUID();
	UT_return_val_if_fail(uuid != nullptr, UT_ERROR);
	std::string s = uuid->toString().value_or("");

	UT_Error errorCode = pFG->insertAtStrux(m_pDoc,
											m_pG->getDeviceResolution(),
											iPos,
											iStruxType, s.c_str());

	_restorePieceTableState();

	_generalUpdate();
	if (bDidGlob)
		m_pDoc->endUserAtomicGlob();
	_updateInsertionPoint();

	return errorCode;
}

#ifdef ENABLE_SPELL
void FV_View::cmdContextSuggest(UT_uint32 ndx, fl_BlockLayout * ppBL,
								const fl_PartOfBlockPtr& ppPOB)
{
	// locate the squiggle
	PT_DocPosition pos = getPoint();
	fl_BlockLayout* pBL;
	fl_PartOfBlockPtr pPOB;

	if (!ppBL)
		pBL = _findBlockAtPosition(pos);
	else
		pBL = ppBL;
	UT_return_if_fail(pBL);

	if (!ppPOB && pBL->getSpellSquiggles())
		pPOB = pBL->getSpellSquiggles()->get(pos - pBL->getPosition());
	else
		pPOB = ppPOB;
	UT_return_if_fail(pPOB);

	// grab the suggestion
	UT_UCS4Char * replace = _lookupSuggestion(pBL, pPOB, ndx);

	if (!replace)
		return;

	// make the change
	UT_ASSERT(isSelectionEmpty());

	moveInsPtTo(static_cast<PT_DocPosition>(pBL->getPosition() + pPOB->getOffset()));
	extSelHorizontal(true, pPOB->getPTLength());

	UT_UCS4Char * selection = nullptr;
	getSelectionText(selection);
	/* no dictionary can legitimately be absent here (a multilingual doc
	 * can put the caret in a language with none, or none may be
	 * installed at all) — the replacement itself still applies */
	SpellChecker * checker = getDictForSelection();
	if (checker && selection)
		checker->correctWord (selection, UT_UCS4_strlen (selection),
							  replace, UT_UCS4_strlen (replace));
	cmdCharInsert(replace, UT_UCS4_strlen(replace));
	FREEP(selection);
	FREEP(replace);
}

void FV_View::cmdContextIgnoreAll(void)
{
	// locate the squiggle
	PT_DocPosition pos = getPoint();
	fl_BlockLayout* pBL = _findBlockAtPosition(pos);
	UT_return_if_fail(pBL);
	if (!pBL->getSpellSquiggles())
		return;
	const fl_PartOfBlockPtr& pPOB = pBL->getSpellSquiggles()->get(pos - pBL->getPosition());
	if(!pPOB) // this can happen with very rapid right-clicks
	{
		return;
	}

	// grab a copy of the word
	UT_GrowBuf pgb(1024);
	bool bRes = pBL->getBlockBuf(&pgb);
	UT_ASSERT(bRes);
	if(!bRes)
	{
		UT_WARNINGMSG(("getBlockBuf() failed in %s:%d",
					   __FILE__, __LINE__));
	}

	const UT_UCS4Char * pBuf = nullptr;
	UT_sint32 iLength = 0, iPTLength = 0, iBlockPos = 0;

	fl_BlockSpellIterator BSI(pBL, pPOB->getOffset());
	// the squiggle may be stale if the block text changed since
	if (!BSI.nextWordForSpellChecking(pBuf, iLength, iBlockPos, iPTLength) ||
		!pBuf || iLength <= 0)
	{
		return;
	}

	SpellChecker * checker = getDictForSelection();
	UT_return_if_fail(checker);

	// make the change
	checker->ignoreWord (static_cast<const UT_UCS4Char *>(pBuf), static_cast<size_t>(iLength));
	{
		// remove the squiggles, too
		fl_DocSectionLayout * pSL = m_pLayout->getFirstSection();
		if(pSL)
		{
			fl_BlockLayout* b = pSL->getNextBlockInDocument();
			while (b)
			{
				// TODO: just check and remove matching squiggles
				// for now, destructively recheck the whole thing
				m_pLayout->queueBlockForBackgroundCheck(FL_DocLayout::bgcrSpelling, b);
				b = static_cast<fl_BlockLayout *>(b->getNextBlockInDocument());
			}
		}
	}
}

void FV_View::cmdContextAdd(void)
{
	// locate the squiggle
	PT_DocPosition pos = getPoint();
	fl_BlockLayout* pBL = _findBlockAtPosition(pos);
	UT_return_if_fail(pBL);
	if (!pBL->getSpellSquiggles())
		return;
	const fl_PartOfBlockPtr& pPOB = pBL->getSpellSquiggles()->get(pos - pBL->getPosition());
	if(!pPOB) // this can happen with very rapid right-clicks
	{
		return;
	}

	// grab a copy of the word
	UT_GrowBuf pgb(1024);
	bool bRes = pBL->getBlockBuf(&pgb);
	UT_ASSERT(bRes);
	if(!bRes)
	{
		UT_WARNINGMSG(("getBlockBuf() failed in %s:%d",
					   __FILE__, __LINE__));
	}

	const UT_UCS4Char * pBuf = nullptr;
	UT_sint32 iLength = 0, iPTLength = 0, iBlockPos = 0;

	fl_BlockSpellIterator BSI(pBL, pPOB->getOffset());
	// the squiggle may be stale if the block text changed since
	if (!BSI.nextWordForSpellChecking(pBuf, iLength, iBlockPos, iPTLength) ||
		!pBuf || iLength <= 0)
	{
		return;
	}

	SpellChecker * checker = getDictForSelection();
	UT_return_if_fail(checker);

	// make the change
	if (checker->addToCustomDict (pBuf, iLength))
	{
		// remove the squiggles, too
		fl_DocSectionLayout * pSL = m_pLayout->getFirstSection();
		if(pSL)
		{
			fl_ContainerLayout* b = pSL->getNextBlockInDocument();
			while (b)
			{
				// TODO: just check and remove matching squiggles
				// for now, destructively recheck the whole thing
				if(b->getContainerType() == FL_CONTAINER_BLOCK)
				{
					m_pLayout->queueBlockForBackgroundCheck(FL_DocLayout::bgcrSpelling,
						static_cast<fl_BlockLayout *>(b));
					b = b->getNextBlockInDocument();
				}
				else
				{
					b = b->getNext();
				}
			}
		}
	}
}
#endif


/*!
 * Remove all the Headers or footers from the section owning the current Page.
\param bool isHeader remove the header if true, the footer if false.
*/
void FV_View::cmdRemoveHdrFtr( bool isHeader)
{
//
// Branch to Header/Footer sections.
//
	fp_ShadowContainer * pHFCon = nullptr;
	fl_HdrFtrShadow * pShadow = nullptr;
	fl_HdrFtrSectionLayout * pHdrFtr = nullptr;

	if(isHeader)
	{
		fp_Page * pPage = getCurrentPage();
		UT_return_if_fail(pPage);
		pHFCon = pPage->getHdrFtrP(FL_HDRFTR_HEADER);
		if(pHFCon == nullptr)
		{
			return;
		}
//
// Now see if we are in the header to be removed. If so, jump out.
//
		if (!isSelectionEmpty())
			_clearSelection();
		if(isHdrFtrEdit())
		{
			clearHdrFtrEdit();
			_setPoint(pPage->getFirstLastPos(true));
		}
	}
	else
	{
		fp_Page * pPage = getCurrentPage();
		UT_return_if_fail(pPage);
		pHFCon = pPage->getHdrFtrP(FL_HDRFTR_FOOTER);
		if(pHFCon == nullptr)
		{
			return;
		}
//
// Now see if we are in the Footer to be removed. If so, jump out.
//
		if (!isSelectionEmpty())
			_clearSelection();
		if(isHdrFtrEdit())
		{
			clearHdrFtrEdit();
			_setPoint(pPage->getFirstLastPos(false));
		}
	}
	pShadow = pHFCon->getShadow();
	UT_return_if_fail(pShadow);

	m_pDoc->beginUserAtomicGlob();

	_saveAndNotifyPieceTableChange();
//
// Save current document position.
//
	PT_DocPosition curPoint = getPoint();
//
// Get the hdrftrSectionLayout
// Get it's position.
// Find the last run in the Section and get it's position.
//
// Need code here to remove all the header/footers.
//
	pHdrFtr = pShadow->getHdrFtrSectionLayout();
	fl_DocSectionLayout * pDSL = pHdrFtr->getDocSectionLayout();
//
// Repeat this code 4 times to remove all the DocSection Layouts.
//
	setCursorWait();
	if(isHeader)
	{
		pHdrFtr = pDSL->getHeader();
		if(pHdrFtr)
		{
			_removeThisHdrFtr(pHdrFtr);
		}
		pHdrFtr = pDSL->getHeaderEven();
		if(pHdrFtr)
		{
			_removeThisHdrFtr(pHdrFtr);
		}
		pHdrFtr = pDSL->getHeaderFirst();
		if(pHdrFtr)
		{
			_removeThisHdrFtr(pHdrFtr);
		}
		pHdrFtr = pDSL->getHeaderLast();
		if(pHdrFtr)
		{
			_removeThisHdrFtr(pHdrFtr);
		}
	}
	else
	{
		pHdrFtr = pDSL->getFooter();
		if(pHdrFtr)
		{
			_removeThisHdrFtr(pHdrFtr);
		}
		pHdrFtr = pDSL->getFooterEven();
		if(pHdrFtr)
		{
			_removeThisHdrFtr(pHdrFtr);
		}
		pHdrFtr = pDSL->getFooterFirst();
		if(pHdrFtr)
		{
			_removeThisHdrFtr(pHdrFtr);
		}
		pHdrFtr = pDSL->getFooterLast();
		if(pHdrFtr)
		{
			_removeThisHdrFtr(pHdrFtr);
		}
	}
//
// After erarsing the cursor, Restore to the point before all this mess started.
//
	_setPoint(curPoint);

	// Signal PieceTable Changes have finished
	_restorePieceTableState();

	_generalUpdate();
	updateScreen(true); // fix 1803, force screen update/redraw

	_updateInsertionPoint();
	m_pDoc->endUserAtomicGlob();
	clearCursorWait();
	notifyListeners (AV_CHG_HDRFTR | AV_CHG_FMTSECTION);
}

/*!
 * Start edit header mode. If there is no header one will be inserted.
 * otherwise start editing the header on the current page.
 */
void FV_View::cmdEditHeader(void)
{
	_cmdEditHdrFtr(FL_HDRFTR_HEADER);
	notifyListeners (AV_CHG_HDRFTR | AV_CHG_FMTSECTION);
}

/*!
 * Start edit footer mode. If there is no footer one will be inserted.
 * otherwise start editing the footer on the current page.
 */
void FV_View::cmdEditFooter(void)
{
	_cmdEditHdrFtr(FL_HDRFTR_FOOTER);
	notifyListeners (AV_CHG_HDRFTR | AV_CHG_FMTSECTION);
}

void FV_View::cmdAcceptRejectRevision(bool bReject, UT_sint32 xPos, UT_sint32 yPos)
{
	UT_DEBUGMSG(( "FV_View::cmdAcceptRejectRevision [bReject=%d]\n",bReject ));

	PT_DocPosition iStart, iEnd;
	fl_BlockLayout * pBlock = nullptr;
	fp_Run *pRun = nullptr;

	// Signal PieceTable Change
	_saveAndNotifyPieceTableChange();

	if(isSelectionEmpty())
	{
		if(xPos || yPos) // if given 0,0 use current position
		{
			warpInsPtToXY(xPos, yPos,true);
		}

		pBlock = getCurrentBlock();
		PT_DocPosition iRelPos = getPoint() - pBlock->getPosition(false);

		pRun = pBlock->getFirstRun();
		while (pRun && pRun->getNextRun() && pRun->getBlockOffset()+ pRun->getLength() <= iRelPos)
			pRun= pRun->getNextRun();

		UT_return_if_fail(pRun);

		iStart = pBlock->getPosition(false) + pRun->getBlockOffset();
		iEnd = pBlock->getPosition(false) + pRun->getBlockOffset() + pRun->getLength();

	}
	else
	{
		iStart = getPoint();
		iEnd   = getSelectionAnchor();
	}

	// remove the selection, since things will get inserted, deleted, etc.
	_clearSelection();
	
	m_pDoc->acceptRejectRevision(bReject,iStart,iEnd,getRevisionOpsLevel());
	_restorePieceTableState();
	_generalUpdate();

	/* Word parity: a single accept/reject moves straight on to the
	 * next change, so a review pass is a series of clicks rather
	 * than a hunt for the next mark. find-next failing (no changes
	 * left) just leaves the caret where the operation settled it. */
	cmdFindRevision(true, 0, 0);
}

void FV_View::cmdSetRevisionLevel(UT_uint32 i)
{
	UT_return_if_fail( i <= PD_MAX_REVISION );
	// first set the same level in Doc; we do this unconditionally,
	// this way the doc will always save the level the user last used
	// NB: the doc id and the view id can be differnt if the user
	// changed it in some other view
	m_pDoc->setShowRevisionId(i);

	if(m_iViewRevision != i)
	{
		m_iViewRevision = i;

		// need to rebuild the doc to reflect the new level ...
		m_pLayout->rebuildFromHere(static_cast<fl_DocSectionLayout *>(m_pLayout->getFirstSection()));

		// we have to force redraw here, see bug 10486
		queueDraw(nullptr);

		// the revision level feeds the Display-for-Review mode
		// (Original vs the rest) - refresh the frame chrome
		notifyListeners(AV_CHG_MOTION);
	}
}

/*!
    finds the next/previous revision and sets selection to it
    TODO the selection will not cross block boundaries; it probably should

    \param bNext: if true the search is carried out in forward direction
    \return returns true on succes
*/
bool FV_View::cmdFindRevision(bool bNext, UT_sint32 xPos, UT_sint32 yPos)
{
	if(xPos || yPos)
	{
		// this is the case we were called from context menu ...
		warpInsPtToXY(xPos, yPos,true);
	}

	if(!isSelectionEmpty())
	{
		_moveToSelectionEnd(bNext);
	}
	
	fl_BlockLayout * pBL =	getCurrentBlock();

	if(!pBL)
		return false;

	fp_Run * pRun;
	UT_sint32 xPoint,yPoint,xPoint2,yPoint2,iPointHeight;
	bool bDirection;

	pRun = pBL->findPointCoords(getPoint(), false, xPoint,
								yPoint, xPoint2, yPoint2,
								iPointHeight, bDirection);

	if(!pRun)
		return false;

	// skip the run containing the point — "next" means strictly
	// after/before the caret
	pRun = bNext ? pRun->getNextRun() : pRun->getPrevRun();

	bool bFound = false;

	// the run chain is per-block: restart it on every block
	// advance, at the last run when scanning backwards
	auto lastRunOf = [](fl_BlockLayout * pB) -> fp_Run *
	{
		fp_Run * pR = pB ? pB->getFirstRun() : nullptr;
		while(pR && pR->getNextRun())
			pR = pR->getNextRun();
		return pR;
	};

	// two passes: from the caret in the requested direction, then
	// wrapped once from the document boundary — Find Next at the
	// end of the document continues from the top (and vice versa),
	// the same way find-again does
	const PT_DocPosition startPos = getPoint();
	for(int pass = 0; pass < 2 && !bFound; ++pass)
	{
		if(pass == 1)
		{
			moveInsPtTo(bNext ? FV_DOCPOS_BOD : FV_DOCPOS_EOD);
			pBL = getCurrentBlock();
			pRun = bNext ? (pBL ? pBL->getFirstRun() : nullptr)
						 : lastRunOf(pBL);
		}

		// getNext/PrevBlockInDocument already walks the whole
		// document tree (sections, tables, cells, frames)
		while(pBL && !bFound)
		{
			while(pRun)
			{
				if(pRun->containsRevisions() && !pRun->isHidden())
				{
					bFound = true;
					break;
				}

				pRun = bNext ? pRun->getNextRun()
							 : pRun->getPrevRun();
			}

			if(!bFound)
			{
				pBL = bNext ? pBL->getNextBlockInDocument()
							: pBL->getPrevBlockInDocument();
				pRun = bNext ? (pBL ? pBL->getFirstRun() : nullptr)
							 : lastRunOf(pBL);
			}
		}
	}

	if(!bFound)
	{
		// nothing found even after the wrap — leave the caret
		// where the search started rather than at the boundary
		moveInsPtTo(startPos);
		return false;
	}

	UT_return_val_if_fail(pRun && pBL, false);

	// we want to span the selection not only over this run, but also
	// all subesequent runs that contain the same revions
	// TODO: probably should do this across block/section boundaries
	fp_Run * pRun2 = bNext ? pRun->getNextRun() : pRun->getPrevRun();
	fp_Run * pOldRun2 = pRun;

	auto& pR1 = pRun->getRevisions();

	while(pRun2)
	{
		if(pRun2->containsRevisions() && !pRun2->isHidden())
		{
			// test the two runs, if their revions are the same
			// include this one as well
			auto& pR2 = pRun2->getRevisions();

			if(!(*pR1 == *pR2))
				break;
		}
		else
		{
			break;
		}

		pOldRun2 = pRun2;
		pRun2 = bNext ? pRun2->getNextRun() : pRun2->getPrevRun();
	}

	// backtrack (we want pRun2 to be the last run in the selection
	pRun2 = pOldRun2;
	UT_return_val_if_fail(pRun2, false);
	
	PT_DocPosition dpos1, dpos2;

	if(bNext)
	{
		dpos1 = pBL->getPosition() + pRun->getBlockOffset();
		dpos2 = pRun2->getBlock()->getPosition() + pRun2->getBlockOffset() + pRun2->getLength();
	}
	else
	{
		dpos1 = pRun2->getBlock()->getPosition() + pRun2->getBlockOffset();
		dpos2 = pBL->getPosition() + pRun->getBlockOffset() + pRun->getLength();
	}
	
	cmdSelect(dpos1, dpos2);
	
	return true;
}

void FV_View::_updateDatesBeforeSave(bool bOverwriteCreated)
{
    time_t now = time(nullptr);
    std::string timeStr = ctime(&now);
    
    if (bOverwriteCreated)
    {
        m_pDoc->setMetaDataProp(PD_META_KEY_DATE, timeStr);
    } else
    {
        std::string metaValue;
        if(!m_pDoc->getMetaDataProp(PD_META_KEY_DATE, metaValue))
        {
            m_pDoc->setMetaDataProp(PD_META_KEY_DATE, timeStr);
        }
    }
    
    m_pDoc->setMetaDataProp(PD_META_KEY_DATE_LAST_CHANGED, timeStr);
}


/*!
 * Sort the paragraphs touched by the selection alphabetically.
 *
 * Paragraph properties (lists, indentation, alignment) stay in place -
 * only the text content moves between paragraphs.  A paragraph's
 * replacement text takes the character formatting of its original
 * first character.
 */
bool FV_View::cmdSortParagraphs(bool bAscending)
{
	STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION

	UT_return_val_if_fail(!isSelectionEmpty(), false);
	UT_return_val_if_fail(getSelectionMode() == FV_SelectionMode_Single,
						  false);

	std::vector<fl_BlockLayout *> vecBlocks;
	getBlocksInSelection(&vecBlocks);
	UT_sint32 nBlocks = static_cast<UT_sint32>(vecBlocks.size());
	UT_return_val_if_fail(nBlocks >= 2, false);

	/* collect each block's text in document order */
	std::vector<UT_UCS4String> origText;
	origText.reserve(nBlocks);
	for (UT_sint32 i = 0; i < nBlocks; ++i)
	{
		fl_BlockLayout * pBL = vecBlocks[i];
		if (!pBL || pBL->getContainerType() != FL_CONTAINER_BLOCK)
			return false;
		PT_DocPosition pos = pBL->getPosition(true);
		UT_sint32 len = pBL->getLength();
		UT_UCS4Char * pText = len > 0
			? getTextBetweenPos(pos, pos + len) : nullptr;
		if (pText)
			origText.emplace_back(pText);
		else
			origText.emplace_back();
		DELETEPV(pText);
	}

	/* sorted copy - stable so equal lines keep their original order */
	std::vector<UT_UCS4String> sorted(origText);
	std::stable_sort(sorted.begin(), sorted.end(),
		[bAscending](const UT_UCS4String & a, const UT_UCS4String & b)
		{
			gint cmp = UT_go_utf8_collate_casefold(
				a.utf8_str(),
				b.utf8_str());
			return bAscending ? cmp < 0 : cmp > 0;
		});

	m_pDoc->beginUserAtomicGlob();
	for (UT_sint32 i = 0; i < nBlocks; ++i)
	{
		if (!UT_UCS4_strcmp(sorted[i].ucs4_str(),
							origText[i].ucs4_str()))
			continue;
		fl_BlockLayout * pBL = vecBlocks[i];
		/* getPosition(true) is the block strux frag position and
		 * getLength() counts it too - the text lives at pos+1 and
		 * is len-1 characters long.  Never touch the strux frag or
		 * the paragraph structure collapses. */
		PT_DocPosition posText = pBL->getPosition(true) + 1;
		UT_sint32 lenText = pBL->getLength() - 1;
		const UT_UCS4String & newText = sorted[i];
		if (newText.length())
		{
			/* insert before the old text so it inherits the first
			 * character's formatting, then remove the old text */
			m_pDoc->insertSpan(posText, newText.ucs4_str(),
							   static_cast<UT_uint32>(newText.length()));
		}
		if (lenText > 0)
		{
			UT_uint32 iCount = 0;
			m_pDoc->deleteSpan(static_cast<PT_DocPosition>(posText + newText.length()),
							   static_cast<PT_DocPosition>(posText + newText.length() + lenText),
							   nullptr, iCount);
		}
	}
	m_pDoc->endUserAtomicGlob();

	_generalUpdate();
	return true;
}

/*!
 * Quick paragraph-border presets for the ribbon Borders menu.
 * szWhich: bottom/top/left/right/none/all/outside/inside/insideh/hline.
 * Edges get a 0.5pt solid black border; "none" clears all four.
 */
bool FV_View::cmdParaBorder(const char * szWhich)
{
	UT_return_val_if_fail(szWhich && *szWhich, false);
	std::string which(szWhich);

	if (which == "hline")
	{
		/* horizontal rule: an empty current block just gets a bottom
		 * border, otherwise break the paragraph first */
		fl_BlockLayout * pBL = getCurrentBlock();
		UT_return_val_if_fail(pBL, false);
		if (pBL->getLength() > 1)
		{
			moveInsPtTo(FV_DOCPOS_EOB);
			insertParagraphBreak();
			pBL = getCurrentBlock();
			UT_return_val_if_fail(pBL, false);
		}
		PT_DocPosition pos = pBL->getPosition();
		const PP_PropertyVector props = {
			"bot-style", "solid",
			"bot-color", "000000",
			"bot-thickness", "0.5pt",
		};
		m_pDoc->changeStruxFmt(PTC_AddFmt, pos, pos,
							   PP_NOPROPS, props, PTX_Block);
		_generalUpdate();
		return true;
	}

	std::vector<fl_BlockLayout *> vBlock;
	getBlocksInSelection(&vBlock);
	UT_sint32 nBlocks = static_cast<UT_sint32>(vBlock.size());
	UT_return_val_if_fail(nBlocks > 0, false);

	bool on[4] = {false, false, false, false};	/* top bot left right */
	UT_sint32 iLastBlock = nBlocks;

	if (which == "top")			on[0] = true;
	else if (which == "bottom")	on[1] = true;
	else if (which == "left")	on[2] = true;
	else if (which == "right")	on[3] = true;
	else if (which == "all" || which == "outside")
		on[0] = on[1] = on[2] = on[3] = true;
	else if (which == "inside" || which == "insideh")
	{
		/* lines between stacked paragraphs: bottom edge on every
		 * block but the last */
		on[1] = true;
		if (nBlocks > 1)
			iLastBlock = nBlocks - 1;
	}
	else if (which != "none")
		return false;

	m_pDoc->beginUserAtomicGlob();
	/* edge property names must outlive props - static storage */
	static const char * edgeProps[4][3] = {
		{"top-style", "top-color", "top-thickness"},
		{"bot-style", "bot-color", "bot-thickness"},
		{"left-style", "left-color", "left-thickness"},
		{"right-style", "right-color", "right-thickness"},
	};
	for (UT_sint32 i = 0; i < iLastBlock; ++i)
	{
		fl_BlockLayout * pBL = vBlock[i];
		UT_nonnull_or_continue(pBL);
		PT_DocPosition pos = pBL->getPosition();
		PP_PropertyVector props;
		for (int e = 0; e < 4; ++e)
		{
			if (!on[e])
				continue;
			props.push_back(edgeProps[e][0]);
			props.push_back("solid");
			props.push_back(edgeProps[e][1]);
			props.push_back("000000");
			props.push_back(edgeProps[e][2]);
			props.push_back("0.5pt");
		}
		if (!props.empty())
			m_pDoc->changeStruxFmt(PTC_AddFmt, pos, pos,
								   PP_NOPROPS, props, PTX_Block);
	}
	if (which == "none")
	{
		for (UT_sint32 i = 0; i < nBlocks; ++i)
		{
			fl_BlockLayout * pBL = vBlock[i];
			UT_nonnull_or_continue(pBL);
			PT_DocPosition pos = pBL->getPosition();
			const PP_PropertyVector props = {
				"top-style", "", "bot-style", "",
				"left-style", "", "right-style", "",
				"top-color", "", "bot-color", "",
				"left-color", "", "right-color", "",
				"top-thickness", "", "bot-thickness", "",
				"left-thickness", "", "right-thickness", "",
			};
			m_pDoc->changeStruxFmt(PTC_RemoveFmt, pos, pos,
								   PP_NOPROPS, props, PTX_Block);
		}
	}
	m_pDoc->endUserAtomicGlob();
	_generalUpdate();
	return true;
}

/*****************************************************************/
/* Word-style content controls (OOXML w:sdt)                      */
/*                                                               */
/* A control is a single atomic field object of type              */
/* "content_control" whose sdt-* attributes hold the metadata:    */
/*   sdt-type        text | checkbox | dropdown | combo | date    */
/*   sdt-value       the control's current value                  */
/*   sdt-title       display title                                */
/*   sdt-tag         programmatic tag                             */
/*   sdt-placeholder prompt text when sdt-value is empty          */
/*   sdt-items       dropdown/combo items, ';' separated          */
/*                                                               */
/* While SDT design mode is off the control is read-only: the     */
/* attr-changing commands refuse and _deleteSelection blocks      */
/* deletion. The checkbox affordance (value flip) is a form-fill  */
/* action and works in both modes.                                */
/*****************************************************************/

void FV_View::setSDTDesignMode(bool b)
{
	if (m_bSDTDesignMode == b)
		return;
	m_bSDTDesignMode = b;
	updateScreen(false);
}

static bool s_isContentControlFrag(const pf_Frag * pf)
{
	if (!pf || pf->getType() != pf_Frag::PFT_Object)
		return false;
	const pf_Frag_Object * pfo = static_cast<const pf_Frag_Object *>(pf);
	if (pfo->getObjectType() != PTO_Field)
		return false;
	const fd_Field * fd = pfo->getField();
	return fd && fd->getFieldType() == fd_Field::FD_ContentControl;
}

bool FV_View::_rangeHasContentControl(PT_DocPosition pos1,
									  PT_DocPosition pos2) const
{
	if (pos1 >= pos2)
		return false;
	pf_Frag * pf = m_pDoc->getFragFromPosition(pos1);
	for (; pf && pf->getPos() < pos2; pf = pf->getNext())
	{
		if (s_isContentControlFrag(pf))
			return true;
	}
	return false;
}

bool FV_View::getContentControlAt(PT_DocPosition pos,
								  pf_Frag_Object ** ppObj,
								  PT_DocPosition * pObjPos) const
{
	/* the object occupies one char position: the caret may sit just
	 * before it (pos == objPos) or just after it (pos == objPos+1) */
	for (int i = 0; i < 2; ++i)
	{
		if (i == 1 && pos == 0)
			break;
		PT_DocPosition p = pos - static_cast<PT_DocPosition>(i);
		pf_Frag * pf = m_pDoc->getFragFromPosition(p);
		if (s_isContentControlFrag(pf))
		{
			if (ppObj)
				*ppObj = static_cast<pf_Frag_Object *>(pf);
			if (pObjPos)
				*pObjPos = p;
			return true;
		}
	}
	return false;
}

const gchar * FV_View::getContentControlAttr(PT_DocPosition pos,
											 const char* szAttr) const
{
	pf_Frag_Object * pfo = nullptr;
	if (!getContentControlAt(pos, &pfo, nullptr) || !pfo || !szAttr)
		return nullptr;
	const PP_AttrProp * pAP = nullptr;
	if (!m_pDoc->getAttrProp(pfo->getIndexAP(), &pAP) || !pAP)
		return nullptr;
	const gchar * v = nullptr;
	if (pAP->getAttribute(szAttr, v))
		return v;
	return nullptr;
}

UT_Error FV_View::cmdInsertContentControl(const char* szCtlType,
										const char* szTitle,
										const char* szTag,
										const char* szValue,
										const char* szItems,
										const char* szPlaceholder)
{
	PP_PropertyVector atts;
	if (szCtlType && *szCtlType)
	{
		atts.push_back("sdt-type");
		atts.push_back(szCtlType);
	}
	if (szTitle && *szTitle)
	{
		atts.push_back("sdt-title");
		atts.push_back(szTitle);
	}
	if (szTag && *szTag)
	{
		atts.push_back("sdt-tag");
		atts.push_back(szTag);
	}
	if (szValue && *szValue)
	{
		atts.push_back("sdt-value");
		atts.push_back(szValue);
	}
	if (szItems && *szItems)
	{
		atts.push_back("sdt-items");
		atts.push_back(szItems);
	}
	if (szPlaceholder && *szPlaceholder)
	{
		atts.push_back("sdt-placeholder");
		atts.push_back(szPlaceholder);
	}
	return cmdInsertField("content_control", atts, PP_NOPROPS);
}

bool FV_View::cmdContentControlSetProps(const PP_PropertyVector & attrs)
{
	if (!m_bSDTDesignMode)
		return false;
	pf_Frag_Object * pfo = nullptr;
	PT_DocPosition objPos = 0;
	if (!getContentControlAt(getPoint(), &pfo, &objPos) || !pfo)
		return false;
	if (attrs.empty())
		return false;

	_saveAndNotifyPieceTableChange();
	m_pDoc->beginUserAtomicGlob();
	bool bRes = m_pDoc->changeSpanFmt(PTC_AddFmt, objPos, objPos + 1,
									  attrs, PP_NOPROPS);
	m_pDoc->endUserAtomicGlob();
	_restorePieceTableState();
	_generalUpdate();
	_fixInsertionPointCoords();
	return bRes;
}

bool FV_View::cmdContentControlToggle(void)
{
	pf_Frag_Object * pfo = nullptr;
	PT_DocPosition objPos = 0;
	if (!getContentControlAt(getPoint(), &pfo, &objPos) || !pfo)
		return false;
	const gchar * szType = getContentControlAttr(objPos, "sdt-type");
	if (!szType || strcmp(szType, "checkbox") != 0)
		return false;
	const gchar * szVal = getContentControlAttr(objPos, "sdt-value");
	const bool bChecked = szVal && (!strcmp(szVal, "1") ||
									!strcmp(szVal, "true") ||
									!strcmp(szVal, "on"));
	PP_PropertyVector atts = { "sdt-value", bChecked ? "0" : "1" };

	_saveAndNotifyPieceTableChange();
	m_pDoc->beginUserAtomicGlob();
	bool bRes = m_pDoc->changeSpanFmt(PTC_AddFmt, objPos, objPos + 1,
									  atts, PP_NOPROPS);
	m_pDoc->endUserAtomicGlob();
	_restorePieceTableState();
	_generalUpdate();
	_fixInsertionPointCoords();
	return bRes;
}

bool FV_View::cmdContentControlRemove(void)
{
	if (!m_bSDTDesignMode)
		return false;
	pf_Frag_Object * pfo = nullptr;
	PT_DocPosition objPos = 0;
	if (!getContentControlAt(getPoint(), &pfo, &objPos) || !pfo)
		return false;

	_saveAndNotifyPieceTableChange();
	UT_uint32 iRealDeleteCount = 0;
	m_pDoc->beginUserAtomicGlob();
	m_pDoc->deleteSpan(objPos, objPos + 1, nullptr, iRealDeleteCount);
	m_pDoc->endUserAtomicGlob();
	_restorePieceTableState();
	_generalUpdate();
	_fixInsertionPointCoords();
	return true;
}

/*****************************************************************/
/* Zotero citations                                               */
/*****************************************************************/

UT_Error FV_View::cmdInsertZoteroCitation(const char* szKey,
										const char* szStyle,
										const char* szMode,
										const char* szText)
{
	PP_PropertyVector atts;
	if (szKey && *szKey)
	{
		atts.push_back("zotero-key");
		atts.push_back(szKey);
	}
	if (szStyle && *szStyle)
	{
		atts.push_back("zotero-style");
		atts.push_back(szStyle);
	}
	if (szMode && *szMode)
	{
		atts.push_back("zotero-mode");
		atts.push_back(szMode);
	}
	if (szText && *szText)
	{
		atts.push_back("zotero-text");
		atts.push_back(szText);
	}
	return cmdInsertField("zotero", atts, PP_NOPROPS);
}

/* walk the piece table for zotero field objects and re-fetch each
 * one's formatted text from the local Zotero service.  A field that
 * fails (service down, item gone) keeps its cached zotero-text —
 * refresh is best-effort per field, never destructive. */
bool FV_View::cmdZoteroRefresh(UT_uint32 & nUpdated, UT_uint32 & nFailed)
{
	nUpdated = 0;
	nFailed = 0;

	struct _zotRefresh {
		PT_DocPosition pos;
		std::string key, style, mode, text;
	};
	std::vector<_zotRefresh> jobs;

	pt_PieceTable * pPT = m_pDoc->getPieceTable();
	UT_return_val_if_fail(pPT, false);
	pf_Frag * pf = pPT->getFragments().getFirst();
	UT_return_val_if_fail(pf, false);
	while (pf && pf != pPT->getFragments().getLast())
	{
		if (pf->getType() == pf_Frag::PFT_Object)
		{
			pf_Frag_Object * pfo = static_cast<pf_Frag_Object *>(pf);
			if (pfo->getObjectType() == PTO_Field &&
				pfo->getField() &&
				pfo->getField()->getFieldType() == fd_Field::FD_Zotero)
			{
				const PP_AttrProp * pAP = nullptr;
				if (m_pDoc->getAttrProp(pfo->getIndexAP(), &pAP) && pAP)
				{
					_zotRefresh job;
					job.pos = pPT->getFragPosition(pfo);
					const gchar * v = nullptr;
					if (pAP->getAttribute("zotero-key", v) && v)
						job.key = v;
					if (pAP->getAttribute("zotero-style", v) && v)
						job.style = v;
					if (pAP->getAttribute("zotero-mode", v) && v)
						job.mode = v;
					if (pAP->getAttribute("zotero-text", v) && v)
						job.text = v;
					if (!job.key.empty())
						jobs.push_back(std::move(job));
				}
			}
		}
		pf = pf->getNext();
	}
	if (jobs.empty())
		return false;

	/* fetch everything first (network, fail-soft), then apply the
	 * attribute rewrites in one undo glob */
	for (_zotRefresh & job : jobs)
	{
		XAP_ZoteroItem item;
		std::string err;
		if (!XAP_zoteroFetchItem(job.key, job.style.c_str(), item, err))
		{
			++nFailed;
			continue;
		}
		const std::string & fresh =
			(job.mode == "bib") ? item.bib : item.citation;
		const std::string & text = fresh.empty() ? item.bib : fresh;
		if (text.empty() || text == job.text)
			continue;
		job.text = text;

		PP_PropertyVector atts = { "zotero-text", job.text.c_str() };
		if (nUpdated == 0)
		{
			_saveAndNotifyPieceTableChange();
			m_pDoc->beginUserAtomicGlob();
		}
		m_pDoc->changeSpanFmt(PTC_AddFmt, job.pos, job.pos + 1,
							  atts, PP_NOPROPS);
		++nUpdated;
	}
	if (nUpdated)
	{
		m_pDoc->endUserAtomicGlob();
		_restorePieceTableState();
		_generalUpdate();
		_fixInsertionPointCoords();
	}
	return true;
}
