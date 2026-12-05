/* Abinova
 * Copyright (C) 2002 Dom Lachowicz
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
#include <time.h>

#include "ut_string.h"
#include "ut_assert.h"
#include "ut_debugmsg.h"

// This header defines some functions for Unix dialogs,
// like centering them, measuring them, etc.
#include "xap_UnixDialogHelper.h"
#include "xap_GtkUtils.h"

#include "xap_App.h"
#include "xap_UnixApp.h"
#include "xap_Frame.h"

#include "ap_Strings.h"
#include "ap_Dialog_Id.h"
#include "ap_UnixDialog_MetaData.h"

/*****************************************************************/

XAP_Dialog * AP_UnixDialog_MetaData::static_constructor(XAP_DialogFactory * pFactory,
													 XAP_Dialog_Id id)
{
	AP_UnixDialog_MetaData * p = new AP_UnixDialog_MetaData(pFactory,id);
	return p;
}

AP_UnixDialog_MetaData::AP_UnixDialog_MetaData(XAP_DialogFactory * pDlgFactory,
										 XAP_Dialog_Id id)
	: AP_Dialog_MetaData(pDlgFactory,id)
{
}

AP_UnixDialog_MetaData::~AP_UnixDialog_MetaData(void)
{
}

void AP_UnixDialog_MetaData::runModal(XAP_Frame * pFrame)
{
	UT_return_if_fail(pFrame);
	
	// Build the window's widgets and arrange them
	m_windowMain = _constructWindow();
	UT_return_if_fail(m_windowMain);
	
	switch(abiRunModalDialog(GTK_DIALOG(m_windowMain), pFrame, this,
				   GTK_RESPONSE_CANCEL, false))
	{
		case GTK_RESPONSE_OK:
			eventOK();
			break;
		default:
			eventCancel();
			break ;
	}
	
	abiDestroyWidget(m_windowMain);
}

void AP_UnixDialog_MetaData::eventCancel ()
{
	setAnswer ( AP_Dialog_MetaData::a_CANCEL ) ;
}

#define GRAB_ENTRY_TEXT(name) txt = XAP_gtk_entry_get_text(GTK_EDITABLE(m_entry##name)) ; \
if( txt ) \
set##name ( txt )

void AP_UnixDialog_MetaData::eventOK ()
{
	setAnswer ( AP_Dialog_MetaData::a_OK ) ;
	
	// TODO: gather data
	const char * txt = nullptr ;
	
	GRAB_ENTRY_TEXT(Title);
	GRAB_ENTRY_TEXT(Subject);
	GRAB_ENTRY_TEXT(Author);
	GRAB_ENTRY_TEXT(Publisher);  
	GRAB_ENTRY_TEXT(CoAuthor);
	GRAB_ENTRY_TEXT(Category);
	GRAB_ENTRY_TEXT(Keywords);
	GRAB_ENTRY_TEXT(Languages);
	GRAB_ENTRY_TEXT(Source);
	GRAB_ENTRY_TEXT(Relation);
	GRAB_ENTRY_TEXT(Coverage);
	GRAB_ENTRY_TEXT(Rights);
	GRAB_ENTRY_TEXT(LastSavedBy);
	GRAB_ENTRY_TEXT(Manager);
	GRAB_ENTRY_TEXT(Company);
	GRAB_ENTRY_TEXT(Template);
	GRAB_ENTRY_TEXT(Status);
	
	GtkTextIter start, end;
	
	GtkTextBuffer *buffer = gtk_text_view_get_buffer (GTK_TEXT_VIEW (m_textDescription));
	gtk_text_buffer_get_iter_at_offset ( buffer, &start, 0 );
	gtk_text_buffer_get_iter_at_offset ( buffer, &end, -1 );
	
	char * editable_txt = gtk_text_buffer_get_text ( buffer, &start, &end, FALSE );
	
	if (editable_txt && strlen(editable_txt))  // NOSONAR cpp:S5813 — audited safe: argument is terminated by construction
	{
		setDescription ( editable_txt ) ;
	}
	g_free(editable_txt);
}

#undef GRAB_ENTRY_TEXT

GtkWidget * AP_UnixDialog_MetaData::_constructWindow ()
{
	GtkWidget * window;
	const XAP_StringSet * pSS = m_pApp->getStringSet();
	
	// load the dialog from the UI file
	GtkBuilder* builder = newDialogBuilderFromResource("ap_UnixDialog_MetaData.ui");

	// Update our member variables with the important widgets that 
	// might need to be queried or altered later
	window = GTK_WIDGET(gtk_builder_get_object(builder, "ap_UnixDialog_MetaData"));
	m_entryTitle = GTK_WIDGET(gtk_builder_get_object(builder, "enTitle"));
	m_entrySubject = GTK_WIDGET(gtk_builder_get_object(builder, "enSubject"));
	m_entryAuthor = GTK_WIDGET(gtk_builder_get_object(builder, "enAuthor"));
	m_entryPublisher = GTK_WIDGET(gtk_builder_get_object(builder, "enPublisher"));
	m_entryCoAuthor = GTK_WIDGET(gtk_builder_get_object(builder, "enContributors"));
	m_entryCategory = GTK_WIDGET(gtk_builder_get_object(builder, "enCategory"));
	m_entryKeywords = GTK_WIDGET(gtk_builder_get_object(builder, "enKeywords"));
	m_entryLanguages = GTK_WIDGET(gtk_builder_get_object(builder, "enLanguages"));
	m_textDescription = GTK_WIDGET(gtk_builder_get_object(builder, "tvDescription"));
	m_entrySource = GTK_WIDGET(gtk_builder_get_object(builder, "enSource"));
	m_entryRelation = GTK_WIDGET(gtk_builder_get_object(builder, "enRelation"));
	m_entryCoverage = GTK_WIDGET(gtk_builder_get_object(builder, "enCoverage"));
	m_entryRights = GTK_WIDGET(gtk_builder_get_object(builder, "enRights"));
	m_entryLastSavedBy = GTK_WIDGET(gtk_builder_get_object(builder, "enLastSavedBy"));
	m_entryManager = GTK_WIDGET(gtk_builder_get_object(builder, "enManager"));
	m_entryCompany = GTK_WIDGET(gtk_builder_get_object(builder, "enCompany"));
	m_entryTemplate = GTK_WIDGET(gtk_builder_get_object(builder, "enTemplate"));
	m_entryStatus = GTK_WIDGET(gtk_builder_get_object(builder, "enStatus"));
	m_valCreated = GTK_WIDGET(gtk_builder_get_object(builder, "valCreated"));
	m_valModified = GTK_WIDGET(gtk_builder_get_object(builder, "valModified"));
	m_valPrinted = GTK_WIDGET(gtk_builder_get_object(builder, "valPrinted"));
	m_valSavedBy = GTK_WIDGET(gtk_builder_get_object(builder, "valSavedBy"));
	m_valRevision = GTK_WIDGET(gtk_builder_get_object(builder, "valRevision"));
	m_valEditingTime = GTK_WIDGET(gtk_builder_get_object(builder, "valEditingTime"));
	m_valPages = GTK_WIDGET(gtk_builder_get_object(builder, "valPages"));
	m_valParas = GTK_WIDGET(gtk_builder_get_object(builder, "valParas"));
	m_valLines = GTK_WIDGET(gtk_builder_get_object(builder, "valLines"));
	m_valWords = GTK_WIDGET(gtk_builder_get_object(builder, "valWords"));
	m_valChars = GTK_WIDGET(gtk_builder_get_object(builder, "valChars"));
	
	// set the dialog title
	std::string s;
	pSS->getValueUTF8(AP_STRING_ID_DLG_MetaData_Title,s);
	abiDialogSetTitle(window, "%s", s.c_str());
	
	// localize the strings in our dialog, and set some userdata for some widgets
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbTitle")), pSS, AP_STRING_ID_DLG_MetaData_Title_LBL);
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbSubject")), pSS, AP_STRING_ID_DLG_MetaData_Subject_LBL);
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbAuthor")), pSS, AP_STRING_ID_DLG_MetaData_Author_LBL);
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbPublisher")), pSS, AP_STRING_ID_DLG_MetaData_Publisher_LBL);
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbContributors")), pSS, AP_STRING_ID_DLG_MetaData_CoAuthor_LBL);

	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbCategory")), pSS, AP_STRING_ID_DLG_MetaData_Category_LBL);
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbKeywords")), pSS, AP_STRING_ID_DLG_MetaData_Keywords_LBL);
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbLanguages")), pSS, AP_STRING_ID_DLG_MetaData_Languages_LBL);
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbDescription")), pSS, AP_STRING_ID_DLG_MetaData_Description_LBL);

	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbSource")), pSS, AP_STRING_ID_DLG_MetaData_Source_LBL);
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbRelation")), pSS, AP_STRING_ID_DLG_MetaData_Relation_LBL);
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbCoverage")), pSS, AP_STRING_ID_DLG_MetaData_Coverage_LBL);
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbRights")), pSS, AP_STRING_ID_DLG_MetaData_Rights_LBL);

	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbLastSavedBy")), pSS, AP_STRING_ID_DLG_MetaData_LastSavedBy_LBL);
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbManager")), pSS, AP_STRING_ID_DLG_MetaData_Manager_LBL);
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbCompany")), pSS, AP_STRING_ID_DLG_MetaData_Company_LBL);
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbTemplate")), pSS, AP_STRING_ID_DLG_MetaData_Template_LBL);
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbStatus")), pSS, AP_STRING_ID_DLG_MetaData_Status_LBL);

	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbCreated")), pSS, AP_STRING_ID_DLG_MetaData_Created_LBL);
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbModified")), pSS, AP_STRING_ID_DLG_MetaData_Modified_LBL);
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbPrinted")), pSS, AP_STRING_ID_DLG_MetaData_Printed_LBL);
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbSavedBy")), pSS, AP_STRING_ID_DLG_MetaData_LastSavedBy_LBL);
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbRevision")), pSS, AP_STRING_ID_DLG_MetaData_Revision_LBL);
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbEditingTime")), pSS, AP_STRING_ID_DLG_MetaData_EditingTime_LBL);
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbPages")), pSS, AP_STRING_ID_DLG_MetaData_Pages_LBL);
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbParas")), pSS, AP_STRING_ID_DLG_MetaData_Paragraphs_LBL);
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbLines")), pSS, AP_STRING_ID_DLG_MetaData_Lines_LBL);
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbWords")), pSS, AP_STRING_ID_DLG_MetaData_Words_LBL);
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbChars")), pSS, AP_STRING_ID_DLG_MetaData_Characters_LBL);

	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbGeneral_Tab")), pSS, AP_STRING_ID_DLG_MetaData_TAB_General);
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbSummary_Tab")), pSS, AP_STRING_ID_DLG_MetaData_TAB_Summary);
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbStatistics_Tab")), pSS, AP_STRING_ID_DLG_MetaData_TAB_Statistics);
	localizeLabel(GTK_WIDGET(gtk_builder_get_object(builder, "lbPermissions_Tab")), pSS, AP_STRING_ID_DLG_MetaData_TAB_Permission);
	
	// now set the text in all the fields
	std::string prop;
	
	#define SET_ENTRY_TXT(name) \
	prop = get##name () ; \
	if ( !prop.empty () ) { \
		XAP_gtk_entry_set_text(GTK_EDITABLE(m_entry##name), prop.c_str()) ; \
	}
	
	SET_ENTRY_TXT(Title)
	SET_ENTRY_TXT(Subject)
	SET_ENTRY_TXT(Author)
	SET_ENTRY_TXT(Publisher)
	SET_ENTRY_TXT(CoAuthor)
	SET_ENTRY_TXT(Category)
	SET_ENTRY_TXT(Keywords)
	SET_ENTRY_TXT(Languages)
	SET_ENTRY_TXT(Source)
	SET_ENTRY_TXT(Relation)
	SET_ENTRY_TXT(Coverage)
	SET_ENTRY_TXT(Rights)
	SET_ENTRY_TXT(LastSavedBy)
	SET_ENTRY_TXT(Manager)
	SET_ENTRY_TXT(Company)
	SET_ENTRY_TXT(Template)
	SET_ENTRY_TXT(Status)

	#undef SET_ENTRY_TXT

	#define SET_STAT_TXT(field, member) \
	prop = get##field () ; \
	if ( !prop.empty () ) { \
		gtk_label_set_text(GTK_LABEL(member), prop.c_str()) ; \
	}

	SET_STAT_TXT(StatCreated, m_valCreated)
	SET_STAT_TXT(StatModified, m_valModified)
	SET_STAT_TXT(StatPrinted, m_valPrinted)
	SET_STAT_TXT(StatRevision, m_valRevision)
	SET_STAT_TXT(StatEditingTime, m_valEditingTime)
	SET_STAT_TXT(StatPages, m_valPages)
	SET_STAT_TXT(StatParas, m_valParas)
	SET_STAT_TXT(StatLines, m_valLines)
	SET_STAT_TXT(StatWords, m_valWords)
	SET_STAT_TXT(StatChars, m_valChars)

	// the statistics tab shows the "last saved by" value too
	prop = getLastSavedBy () ;
	if ( !prop.empty () ) {
		gtk_label_set_text(GTK_LABEL(m_valSavedBy), prop.c_str()) ;
	}

	#undef SET_STAT_TXT
	
	prop = getDescription ();
	if ( !prop.empty() )
	{
		GtkTextBuffer * buffer = gtk_text_view_get_buffer ( GTK_TEXT_VIEW(m_textDescription) ) ;
		gtk_text_buffer_set_text ( buffer, prop.c_str(), -1 ) ;
	}	
	
	g_object_unref(G_OBJECT(builder));

	return window;
}
