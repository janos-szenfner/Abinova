/* -*- mode: C++; tab-width: 4; c-basic-offset: 4; indent-tabs-mode: t -*- */

/* AbiSource Application Framework
 * Copyright (C) 1998 AbiSource, Inc.
 * Copyright (C) 2009-2026 Hubert Figuière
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

/*
 * Port to Maemo Development Platform
 * Author: INdT - Renato Araujo <renato.filho@indt.org.br>
 */


#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <gtk/gtk.h>
#include <glib/gstdio.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include "ut_string.h"
#include "ut_assert.h"
#include "xap_UnixDialogHelper.h"
#include "xap_GtkComboBoxHelpers.h"
#include "xap_GtkUtils.h"
#include "xap_Dialog_Id.h"
#include "xap_Dlg_MessageBox.h"
#include "xap_UnixDlg_FileOpenSaveAs.h"
#include "xap_UnixApp.h"
#include "xap_Frame.h"
#include "xap_UnixFrameImpl.h"
#include "xap_Strings.h"
#include "xap_Prefs.h"
#include "ut_debugmsg.h"
#include "ut_string_class.h"
#include "ut_path.h"
#include "ut_png.h"
#include "ut_svg.h"
#include "ut_misc.h"
#include "fg_Graphic.h"
#include "fg_GraphicRaster.h"
#include "ie_impGraphic.h"

#include "gr_UnixImage.h"
#include "gr_Painter.h"
#include "gr_UnixCairoGraphics.h"
#include "ut_bytebuf.h"

#include <sys/stat.h>

#include "../../../wp/impexp/xp/ie_types.h"
#include "../../../wp/impexp/xp/ie_imp.h"
#include "../../../wp/impexp/xp/ie_exp.h"
#include "../../../wp/impexp/xp/ie_impGraphic.h"

#define PREVIEW_WIDTH  100
#define PREVIEW_HEIGHT 100

/* The preview decodes the selected file synchronously on the UI
 * thread; files past this size are not previewed so that choosing a
 * huge image cannot freeze the dialog. */
#define PREVIEW_MAX_FILE_SIZE (64 * 1024 * 1024)



/*****************************************************************/
XAP_Dialog * XAP_UnixDialog_FileOpenSaveAs::static_constructor(XAP_DialogFactory * pFactory,
															 XAP_Dialog_Id id)
{
	XAP_UnixDialog_FileOpenSaveAs * p = new XAP_UnixDialog_FileOpenSaveAs(pFactory,id);
	return p;
}

XAP_UnixDialog_FileOpenSaveAs::XAP_UnixDialog_FileOpenSaveAs(XAP_DialogFactory * pDlgFactory,
														   XAP_Dialog_Id id)
  : XAP_Dialog_FileOpenSaveAs(pDlgFactory,id), m_FC(nullptr), m_dialog(nullptr), m_preview(nullptr), m_bSave(true)
{
}

XAP_UnixDialog_FileOpenSaveAs::~XAP_UnixDialog_FileOpenSaveAs(void)
{
	g_clear_object(&m_previewPixbuf);
	DELETEP(m_previewGC);
}

/*****************************************************************/

static void s_dialog_response(GtkWidget * /* widget */,
						gint answer,
						XAP_Dialog_FileOpenSaveAs::tAnswer * ptr)
{
	switch (answer)
	{
		case GTK_RESPONSE_CANCEL:
		case GTK_RESPONSE_ACCEPT:
		case GTK_RESPONSE_OK:
			if (answer == GTK_RESPONSE_CANCEL)
				*ptr = XAP_Dialog_FileOpenSaveAs::a_CANCEL;
			else
				*ptr = XAP_Dialog_FileOpenSaveAs::a_OK;
			break;
		default:
			// do nothing
			break;
	}
}

static void dialog_response(GtkWidget *widget,
							gint answer,
							XAP_Dialog_FileOpenSaveAs::tAnswer * ptr) {
	s_dialog_response(widget, answer, ptr);
}

static gboolean s_delete_clicked(GtkWindow 	* /*widget*/,
							 gpointer 	 data)
{
	XAP_UnixDialog_FileOpenSaveAs *dlg = static_cast<XAP_UnixDialog_FileOpenSaveAs *>(data);
	dlg->onDeleteCancel();
	return FALSE;
}

static void s_preview_draw(GtkDrawingArea * /* area */,
			      cairo_t * cr,
			      int /* width */,
			      int /* height */,
			      gpointer ptr)
{
	XAP_UnixDialog_FileOpenSaveAs * dlg = static_cast<XAP_UnixDialog_FileOpenSaveAs *> (ptr);
	UT_ASSERT(dlg);
	if (dlg) {
		dlg->previewPicture(cr);
	}
}

static void s_filetypechanged(GtkWidget * w, GParamSpec */*pspec*/, gpointer p)
{
	XAP_UnixDialog_FileOpenSaveAs * dlg = static_cast<XAP_UnixDialog_FileOpenSaveAs *>(p);
	UT_ASSERT(dlg);
	if (dlg) {
		dlg->fileTypeChanged(w);
	}
}

static void s_encrypt_toggled(GtkWidget * /*w*/, gpointer p)
{
	XAP_UnixDialog_FileOpenSaveAs * dlg = static_cast<XAP_UnixDialog_FileOpenSaveAs *>(p);
	UT_ASSERT(dlg);
	if (dlg) {
		dlg->onEncryptToggled();
	}
}

static gboolean
fsel_key_released (GtkEventControllerKey * controller,
				   guint keyval,
				   guint /*keycode*/,
				   GdkModifierType /*state*/,
				   gpointer /*user_data*/)
{
	if (keyval == GDK_KEY_Escape) {
		GtkWidget * widget = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(controller));
		gtk_dialog_response(GTK_DIALOG(widget), GTK_RESPONSE_CANCEL);
		return TRUE;
	}

	return FALSE;
}

static void s_file_activated(GtkWidget * w, XAP_Dialog_FileOpenSaveAs::tAnswer * /*answer*/)
{
	// whenever the "file-activated" signal is called, it will also be followed
	// (or preceded?) by a "response" signal. That "response" signal will manage
	// the closing of the dialog for us. Now we don't want to close the dialog 
	// twice, hence the last 'false' parameter.
	// Hardly elegant, but none of this code is :/ It fixes bug #11647 too - MARCM.
	GtkWidget * dialog = gtk_widget_get_ancestor(w, GTK_TYPE_DIALOG);
	if (dialog)
		gtk_dialog_response(GTK_DIALOG(dialog), GTK_RESPONSE_ACCEPT);
}

/* GTK4: GtkFileChooserWidget dropped the "file-activated" signal (its
 * embed mechanism is private). Emulate it: double-click or Enter on a
 * regular file accepts the dialog; folders are left to the chooser's
 * internal navigation. */
static gboolean s_fc_selected_is_folder(GtkFileChooser * fc)
{
	GFile * f = gtk_file_chooser_get_file(fc);
	if (!f)
		return false;
	gboolean is_dir = (g_file_query_file_type(f, G_FILE_QUERY_INFO_NONE, nullptr)
					   == G_FILE_TYPE_DIRECTORY);
	g_object_unref(f);
	return is_dir;
}

static void s_fc_pressed(GtkGestureClick * /*gesture*/, gint n_press,
						 gdouble /*x*/, gdouble /*y*/, gpointer data)
{
	if (n_press < 2)
		return;
	GtkWidget * fc = GTK_WIDGET(data);
	if (s_fc_selected_is_folder(GTK_FILE_CHOOSER(fc)))
		return;
	s_file_activated(fc, nullptr);
}

static gboolean s_fc_key_pressed(GtkEventControllerKey * /*controller*/,
								 guint keyval, guint /*keycode*/,
								 GdkModifierType /*state*/, gpointer data)
{
	if (keyval != GDK_KEY_Return && keyval != GDK_KEY_KP_Enter)
		return FALSE;
	GtkWidget * fc = GTK_WIDGET(data);
	if (s_fc_selected_is_folder(GTK_FILE_CHOOSER(fc)))
		return FALSE;
	s_file_activated(fc, nullptr);
	return TRUE;
}

static void file_selection_changed  (GtkSelectionModel * /*model*/,
									guint /*position*/,
									guint /*n_items*/,
									gpointer           ptr)
{
  XAP_UnixDialog_FileOpenSaveAs * dlg = static_cast<XAP_UnixDialog_FileOpenSaveAs *> (ptr);

  UT_ASSERT(dlg);
  /* don't decode the image here: the draw callback picks the new
   * selection up on the next repaint and caches the result */
  if (dlg)
    dlg->previewInvalidate();
}

/* GTK4's GtkFileChooserWidget no longer emits "selection-changed"
 * itself, but the model of its embedded browse view is a
 * GtkSelectionModel that still does — find it so the preview keeps
 * tracking the selection. */
static GtkSelectionModel *
s_fc_find_selection_model (GtkWidget * w)
{
	if (!w)
		return nullptr;
	GtkSelectionModel * model = nullptr;
	if (GTK_IS_COLUMN_VIEW(w))
		model = gtk_column_view_get_model(GTK_COLUMN_VIEW(w));
	else if (GTK_IS_GRID_VIEW(w))
		model = gtk_grid_view_get_model(GTK_GRID_VIEW(w));
	else if (GTK_IS_LIST_VIEW(w))
		model = gtk_list_view_get_model(GTK_LIST_VIEW(w));
	if (model)
		return model;
	for (GtkWidget * c = gtk_widget_get_first_child(w); c;
		 c = gtk_widget_get_next_sibling(c))
	{
		model = s_fc_find_selection_model(c);
		if (model)
			return model;
	}
	return nullptr;
}

bool XAP_UnixDialog_FileOpenSaveAs::_run_main_loop(XAP_Frame * pFrame,
													 GtkWidget * filetypes_pulldown)
{
	/*
	  Run the dialog in a loop to catch bad filenames.
	  The location of this check being in this dialog loop
	  could be considered temporary.  Doing this matches the Windows
	  common control behavior (where the dialog checks everything
	  for the programmer), but lacks flexibility for different
	  uses of this dialog (file export, print export, directory
	  (not file) selection).

	  This check might need to be moved into the ap code which calls
	  this dialog, and certain interfaces exposed so that the
	  dialog is displayed throughout the verification.

	  For right now you can signal this check on and off with
	  bCheckWritePermission.
	*/

	std::string dialogFilename;		// this is the file name returned from the dialog
	std::string finalPathname;		// this is the file name after suffix addition, if any
	std::string finalPathnameCopy;	// one to mangle when looking for dirs, etc.

	std::size_t lastSlash;

	// if m_bSave is not set, we're looking to OPEN a file.
	// otherwise we are looking to SAVE a file.
	if (!m_bSave)
	{
		while (1)
		{
			auto answer = abiRunModalDialog(GTK_DIALOG(m_dialog), false);
			switch (answer) {
			case GTK_RESPONSE_CANCEL: 	// The easy way out
			case GTK_RESPONSE_DELETE_EVENT:
				return false;
				break;
			case GTK_RESPONSE_ACCEPT: {
				char *uri = xap_gtk_file_chooser_get_uri(m_FC);
				if (uri) {
					m_finalPathnameCandidate = uri;
					g_free(uri);
				}
				UT_ASSERT(!m_finalPathnameCandidate.empty());
				return true;
				break;
			}
			}
		}
	} else {
		while(1)
		{
			auto answer = abiRunModalDialog(GTK_DIALOG(m_dialog), false);
			if (answer == GTK_RESPONSE_CANCEL || answer == GTK_RESPONSE_DELETE_EVENT)			// The easy way out
				return false;
	
			// Give us a filename we can mangle

			const char* uri = xap_gtk_file_chooser_get_uri(m_FC);
			if (!uri) {
				dialogFilename.clear();
				continue;
			}
			dialogFilename = uri;
			FREEP(uri);
	
			// We append the suffix of the default type, so the user doesn't
			// have to.  This is adapted from the Windows front-end code
			// (xap_Win32Dlg_FileOpenSaveAs.cpp), since it should act the same.
			// If, however, the user doesn't want suffixes, they don't have to have them.  
			{
				//UT_uint32 end = g_strv_length(m_szSuffixes);
   				UT_sint32 nFileType = XAP_dropDownGetSelectedInt(GTK_DROP_DOWN(filetypes_pulldown));
	
				// set to first item, which should probably be auto detect
				// TODO : "probably" isn't very good.
				UT_uint32 nIndex = 0;
				
				// the index in the types table will match the index in the suffix
				// table.  nFileType is the data we are searching for.
				if(m_nTypeList != nullptr)
				{
					for (UT_uint32 i = 0; m_nTypeList[i]; i++)
					{
						if (m_nTypeList[i] == nFileType)
						{
							nIndex = i;
							break;
						}
					}
				}
				
				bool wantSuffix = true;
				XAP_Prefs *pPrefs= XAP_App::getApp()->getPrefs();
				pPrefs->getPrefsValueBool(XAP_PREF_KEY_UseSuffix, wantSuffix);
				UT_DEBUGMSG(("UseSuffix: %d\n", wantSuffix));

				if (nFileType > 0 && m_nTypeList != nullptr && getDialogId() != XAP_DIALOG_ID_FILE_SAVE_IMAGE) // 0 means autodetect
				{
					if (!UT_pathSuffix(dialogFilename).empty()) {
						// warn if we have a suffix that doesn't match the selected file type
						IE_ExpSniffer* pSniffer = IE_Exp::snifferForFileType(m_nTypeList[nIndex]);
						if (pSniffer && !pSniffer->recognizeSuffix(UT_pathSuffix(dialogFilename).c_str())) {
							std::string msg;
							const XAP_StringSet * pSS = m_pApp->getStringSet();
							pSS->getValueUTF8(XAP_STRING_ID_DLG_FOSA_ExtensionDoesNotMatch, msg);
							if (pFrame->showMessageBox(msg.c_str(), XAP_Dialog_MessageBox::b_YN, XAP_Dialog_MessageBox::a_NO) != XAP_Dialog_MessageBox::a_YES)
								continue;
						}
						finalPathname = dialogFilename;
					}
					else if (wantSuffix)                                
					{
						// if the file doesn't have a suffix already, and the file type
						// is normal (special types are negative, like auto detect),
						// and the user wants extensions, slap a suffix on it.						
						// add suffix based on selected file type
                        // UT_UTF8String suffix (IE_Exp::preferredSuffixForFileType(m_nTypeList[nIndex]));
						// UT_uint32 length = strlen(szDialogFilename) + suffix.size() + 1;
						
						// szFinalPathname = static_cast<char *>(UT_calloc(length,sizeof(char)));
						
						// if (szFinalPathname)                            						
						// {                                               
						// 	char * p = szFinalPathname;             
						// 	strcpy(p,szDialogFilename);             
						// 	strcat(p,suffix.utf8_str());                     
						// }                                               

						std::string n = m_appendDefaultSuffixFunctor( dialogFilename,
																	  m_nTypeList[nIndex] );
						finalPathname = n;
					} else {
						finalPathname = std::move(dialogFilename);
					}
				} else {
					// the file type is special (auto detect)
					// set to plain name, and let the auto detector in the
					// exporter figure it out
					finalPathname = std::move(dialogFilename);
				}

				// g_free szDialogFilename since it's been put into szFinalPathname (with
				// or without changes) and it's invalid (missing an extension which
				// might have been appended)                            
				
				dialogFilename.clear();
			}

			finalPathnameCopy = finalPathname;

			if (!_checkEncryptionPassword(pFrame))
				continue;

			if (UT_go_file_exists(finalPathnameCopy.c_str())) {
				// we have an existing file, ask to overwrite
				if (_askOverwrite_YesNo(pFrame, finalPathname.c_str()))	{
					m_finalPathnameCandidate = finalPathname;
					return true;
				}

				continue;
			}
				
			// We have a string that may contain a path, and may have a file
			// at the end.  First, strip off a file (if it exists), and test
			// for a matching directory.  We can then proceed with the file
			// if another stat of that dir passes.

			if (!finalPathnameCopy.empty()) {
				lastSlash = finalPathnameCopy.find_last_of(G_DIR_SEPARATOR_S "/");
			} else {
				lastSlash = 0;
			}

			if (!lastSlash)	{
				_notifyError_OKOnly(pFrame,XAP_STRING_ID_DLG_InvalidPathname);
				continue;
			}

			m_finalPathnameCandidate = finalPathname;
			return true;
		}
	} /* if m_bSave */
}

// Check the encryption widgets; if the password is acceptable, store it.
// Returns false (after notifying the user) when the dialog must not close.
bool XAP_UnixDialog_FileOpenSaveAs::_checkEncryptionPassword(XAP_Frame * pFrame)
{
	if (!m_wEncryptCheck || !gtk_widget_get_visible(m_wEncryptBox) ||
		!gtk_check_button_get_active(GTK_CHECK_BUTTON(m_wEncryptCheck)))
		return true;

	const gchar * password = gtk_editable_get_text(GTK_EDITABLE(m_wPasswordEntry));
	const gchar * confirm = gtk_editable_get_text(GTK_EDITABLE(m_wConfirmEntry));
	if (!password || !*password)
	{
		_notifyError_OKOnly(pFrame, XAP_STRING_ID_DLG_FOSA_PasswordEmpty);
		return false;
	}
	if (!confirm || strcmp(password, confirm) != 0)
	{
		_notifyError_OKOnly(pFrame, XAP_STRING_ID_DLG_FOSA_PasswordsMismatch);
		return false;
	}
	m_encryptionPassword = password;
	return true;
}


bool XAP_UnixDialog_FileOpenSaveAs::_askOverwrite_YesNo(XAP_Frame * pFrame, const char * fileName)
{
	return (pFrame->showMessageBox(XAP_STRING_ID_DLG_OverwriteFile,
				       XAP_Dialog_MessageBox::b_YN,
				       XAP_Dialog_MessageBox::a_NO, // should this be YES?
				       fileName)
		== XAP_Dialog_MessageBox::a_YES);
}
	
void XAP_UnixDialog_FileOpenSaveAs::_notifyError_OKOnly(XAP_Frame * pFrame, XAP_String_Id sid)
{
	pFrame->showMessageBox(sid,
			       XAP_Dialog_MessageBox::b_O,
			       XAP_Dialog_MessageBox::a_OK);
}

void XAP_UnixDialog_FileOpenSaveAs::_notifyError_OKOnly(XAP_Frame * pFrame,
							XAP_String_Id sid,
							const char * sz1)
{
	pFrame->showMessageBox(sid,
			       XAP_Dialog_MessageBox::b_O,
			       XAP_Dialog_MessageBox::a_OK,
			       sz1);
}

void XAP_UnixDialog_FileOpenSaveAs::fileTypeChanged(GtkWidget * w)
{
	if (!m_bSave)
		return;

	UT_sint32 nFileType = XAP_dropDownGetSelectedInt(GTK_DROP_DOWN(w));
	UT_DEBUGMSG(("File type widget is %p filetype number is %d \n",w,nFileType));

	if (m_wEncryptBox)
	{
		bool bShowEncrypt = false;
		if (nFileType > 0)
		{
			IE_ExpSniffer * pSniffer = IE_Exp::snifferForFileType(nFileType);
			bShowEncrypt = (pSniffer &&
							(pSniffer->recognizeSuffix(".odt") ||
							 pSniffer->recognizeSuffix(".abwn")));
		}
		gtk_widget_set_visible(m_wEncryptBox, bShowEncrypt);
	}

    // I have no idea for 0, but XAP_DIALOG_FILEOPENSAVEAS_FILE_TYPE_AUTO
    // definitely means "skip this"
	if((nFileType == 0) || (nFileType == XAP_DIALOG_FILEOPENSAVEAS_FILE_TYPE_AUTO))
	{
		return;
	}

	gchar * filename = xap_gtk_file_chooser_get_filename(m_FC);
	UT_String sFileName = filename;
	FREEP(filename);

	UT_String sSuffix = m_szSuffixes[nFileType-1];
	sSuffix = sSuffix.substr(1,sSuffix.length()-1);
	UT_sint32 i = 0;
	bool bFoundComma = false;
	for(i=0; i< static_cast<UT_sint32>(sSuffix.length()); i++)
	{
		if(sSuffix[i] == ';')
		{
			bFoundComma = true;
			break;
		}
	}
	if(bFoundComma)
	{
		sSuffix = sSuffix.substr(0,i);
	}

//
// Hard code a suffix
//
	if(strstr(sSuffix.c_str(),"gz") != nullptr)
	{
		sSuffix = ".zabw";
	}
	bool bFoundSuffix = false;
	for(i= static_cast<UT_sint32>(sFileName.length()-1); i> 0; i--)
	{
		if(sFileName[i] == '.')
		{
			bFoundSuffix = true;
			break;
		}
	}
	if(!bFoundSuffix)
	{
		return;
	}
	sFileName = sFileName.substr(0,i);
	sFileName += sSuffix;
	
	gtk_file_chooser_set_current_name(m_FC, UT_basename(sFileName.c_str()));
}

void XAP_UnixDialog_FileOpenSaveAs::onDeleteCancel()
{
	m_answer = a_CANCEL;
}

void XAP_UnixDialog_FileOpenSaveAs::onEncryptToggled()
{
	bool active = m_wEncryptCheck &&
		gtk_check_button_get_active(GTK_CHECK_BUTTON(m_wEncryptCheck));
	gtk_widget_set_sensitive(m_wPasswordEntry, active);
	gtk_widget_set_sensitive(m_wConfirmEntry, active);
}

/*****************************************************************/

void XAP_UnixDialog_FileOpenSaveAs::runModal(XAP_Frame * pFrame)
{
	const XAP_StringSet * pSS = m_pApp->getStringSet();
    std::string szTitle;
    std::string szFileTypeLabel;
	
	switch (m_id)
	{
		case XAP_DIALOG_ID_INSERT_PICTURE:
			{
				pSS->getValueUTF8(XAP_STRING_ID_DLG_IP_Title, szTitle);
				pSS->getValueUTF8(XAP_STRING_ID_DLG_FOSA_FileOpenTypeLabel, szFileTypeLabel);
				m_bSave = false;    
				break;
			}
		case XAP_DIALOG_ID_FILE_OPEN:
			{
				pSS->getValueUTF8(XAP_STRING_ID_DLG_FOSA_OpenTitle,szTitle);
				pSS->getValueUTF8(XAP_STRING_ID_DLG_FOSA_FileOpenTypeLabel,szFileTypeLabel);
				m_bSave = false;
				break;
			}
		case XAP_DIALOG_ID_FILE_IMPORT:
			{
				pSS->getValueUTF8(XAP_STRING_ID_DLG_FOSA_ImportTitle,szTitle);
				pSS->getValueUTF8(XAP_STRING_ID_DLG_FOSA_FileOpenTypeLabel,szFileTypeLabel);
				m_bSave = false;
				break;
			}
		case XAP_DIALOG_ID_INSERTMATHML:
			{
				pSS->getValueUTF8(XAP_STRING_ID_DLG_FOSA_InsertMath,szTitle);
				pSS->getValueUTF8(XAP_STRING_ID_DLG_FOSA_FileInsertMath,szFileTypeLabel);
				m_bSave = false;
				break;
			}
		case XAP_DIALOG_ID_INSERTOBJECT:
			{
				pSS->getValueUTF8(XAP_STRING_ID_DLG_FOSA_InsertObject,szTitle);
				pSS->getValueUTF8(XAP_STRING_ID_DLG_FOSA_FileInsertObject,szFileTypeLabel);
				m_bSave = false;
				break;
			}
		case XAP_DIALOG_ID_INSERT_FILE:
			{
				pSS->getValueUTF8(XAP_STRING_ID_DLG_FOSA_InsertTitle,szTitle);
				pSS->getValueUTF8(XAP_STRING_ID_DLG_FOSA_FileOpenTypeLabel,szFileTypeLabel);
				m_bSave = false;
				break;
			}
		case XAP_DIALOG_ID_FILE_SAVEAS:
		case XAP_DIALOG_ID_FILE_SAVE_IMAGE:
			{
				pSS->getValueUTF8(XAP_STRING_ID_DLG_FOSA_SaveAsTitle,szTitle);
				pSS->getValueUTF8(XAP_STRING_ID_DLG_FOSA_FileSaveTypeLabel,szFileTypeLabel);
				m_bSave = true;
				break;
			}
		case XAP_DIALOG_ID_FILE_EXPORT:
			{
				pSS->getValueUTF8(XAP_STRING_ID_DLG_FOSA_ExportTitle,szTitle);
				pSS->getValueUTF8(XAP_STRING_ID_DLG_FOSA_FileSaveTypeLabel,szFileTypeLabel);
				m_bSave = true;
				break;
			}
		case XAP_DIALOG_ID_PRINTTOFILE:
			{
				pSS->getValueUTF8(XAP_STRING_ID_DLG_FOSA_PrintToFileTitle,szTitle);
				pSS->getValueUTF8(XAP_STRING_ID_DLG_FOSA_FilePrintTypeLabel,szFileTypeLabel);
				m_bSave = true;
				break;
			}
		case XAP_DIALOG_ID_RECORDTOFILE:
			{
				pSS->getValueUTF8(XAP_STRING_ID_DLG_FOSA_RecordToFileTitle,szTitle);
				pSS->getValueUTF8(XAP_STRING_ID_DLG_FOSA_RecordToFileLabel,szFileTypeLabel);
				m_bSave = true;
				break;
			}
		case XAP_DIALOG_ID_REPLAYFROMFILE:
			{
				pSS->getValueUTF8(XAP_STRING_ID_DLG_FOSA_ReplayFromFileTitle,szTitle);
				pSS->getValueUTF8(XAP_STRING_ID_DLG_FOSA_ReplayFromFileLabel,szFileTypeLabel);
				m_bSave = false;
				break;
			}
		default:
			UT_ASSERT(UT_SHOULD_NOT_HAPPEN);
			m_bSave = false;
			break;
	}

	// NOTE: we use our string mechanism to localize the dialog's
	// NOTE: title and the error/confirmation message boxes.  we
	// NOTE: let GTK take care of the localization of the actual
	// NOTE: buttons and labels on the FileSelection dialog.

	// Get the GtkWindow of the parent frame
	XAP_UnixFrameImpl * pUnixFrameImpl = static_cast<XAP_UnixFrameImpl *>(pFrame->getFrameImpl());
	GtkWidget * parent = pUnixFrameImpl->getTopLevelWindow();

	if(parent && (GTK_IS_WINDOW(parent) != TRUE))
	{
        parent = GTK_WIDGET(gtk_widget_get_native(parent));
	}

	std::string cancel, validate;
	pSS->getValueUTF8(XAP_STRING_ID_DLG_Cancel, cancel);
	pSS->getValueUTF8(m_bSave ?
					  XAP_STRING_ID_DLG_Save :
					  XAP_STRING_ID_DLG_Open, validate);

	/* GTK4 dropped GtkFileChooserDialog's extra-widget and preview
	 * support, so embed a GtkFileChooserWidget in a plain GtkDialog. */
	m_dialog = gtk_dialog_new ();
	gtk_window_set_title(GTK_WINDOW(m_dialog), szTitle.c_str());
	if (parent && GTK_IS_WINDOW(parent))
		gtk_window_set_transient_for(GTK_WINDOW(m_dialog), GTK_WINDOW(parent));
	gtk_window_set_modal(GTK_WINDOW(m_dialog), TRUE);
	gtk_dialog_add_buttons(GTK_DIALOG(m_dialog),
						   cancel.c_str(), GTK_RESPONSE_CANCEL,
						   convertMnemonics(validate).c_str(), GTK_RESPONSE_ACCEPT,
						   static_cast<gchar*>(nullptr));
	gtk_dialog_set_default_response(GTK_DIALOG(m_dialog), GTK_RESPONSE_ACCEPT);
	gtk_window_set_default_size(GTK_WINDOW(m_dialog), 700, 500);

	GtkWidget * chooser = gtk_file_chooser_widget_new
		(!m_bSave ? GTK_FILE_CHOOSER_ACTION_OPEN : GTK_FILE_CHOOSER_ACTION_SAVE);
	m_FC = GTK_FILE_CHOOSER(chooser);
	gtk_widget_set_hexpand(chooser, TRUE);
	gtk_widget_set_vexpand(chooser, TRUE);

	GtkWidget * content = gtk_dialog_get_content_area(GTK_DIALOG(m_dialog));
	GtkWidget * main_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
	gtk_box_append(GTK_BOX(content), main_vbox);
	GtkWidget * chooser_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	gtk_box_append(GTK_BOX(main_vbox), chooser_hbox);
	gtk_widget_set_hexpand(chooser_hbox, TRUE);
	gtk_widget_set_vexpand(chooser_hbox, TRUE);
	gtk_box_append(GTK_BOX(chooser_hbox), chooser);

	/* In save mode GtkFileChooserWidget draws its "Name:" row at the
	 * top of the chooser.  Move the row's label + entry below the
	 * chooser into a shared grid with the file-type row, so the Name
	 * entry column lines up with the type selector column
	 * (LibreOffice-style save dialog: labels right-aligned, fields of
	 * equal width at the bottom).  The row is the first box inside
	 * the chooser's outer box (Name label + GtkFileChooserEntry). */
	GtkWidget * bottom_grid = nullptr;
	if (m_bSave)
	{
		GtkWidget * outer = gtk_widget_get_first_child(chooser);
		if (outer && GTK_IS_BOX(outer))
		{
			GtkWidget * name_row = gtk_widget_get_first_child(outer);
			if (name_row && GTK_IS_BOX(name_row))
			{
				/* GTK4 nests the "Name:" label + GtkFileChooserEntry
				 * inside a GtkGrid within that row. */
				GtkWidget * inner = gtk_widget_get_first_child(name_row);
				while (inner && !GTK_IS_GRID(inner))
					inner = gtk_widget_get_next_sibling(inner);
				GtkWidget * name_label = inner
					? gtk_widget_get_first_child(inner) : nullptr;
				GtkWidget * name_entry = name_label
					? gtk_widget_get_next_sibling(name_label) : nullptr;
				if (name_label && name_entry)
				{
					bottom_grid = gtk_grid_new();
					gtk_grid_set_column_spacing(GTK_GRID(bottom_grid), 15);

					g_object_ref(name_label);
					gtk_widget_unparent(name_label);
					gtk_grid_attach(GTK_GRID(bottom_grid), name_label, 0, 0, 1, 1);
					gtk_widget_set_halign(name_label, GTK_ALIGN_END);
					g_object_unref(name_label);

					g_object_ref(name_entry);
					gtk_widget_unparent(name_entry);
					gtk_grid_attach(GTK_GRID(bottom_grid), name_entry, 1, 0, 1, 1);
					gtk_widget_set_hexpand(name_entry, TRUE);
					g_object_unref(name_entry);

					gtk_widget_unparent(name_row);
				}
			}
		}
	}

	/* NB: abiSetupModalDialog() is deliberately deferred until after the
	 * folder/file seeding below — it shows the window, and seeding the
	 * file chooser while mapped cancels the in-flight folder
	 * enumeration, producing an "Operation was cancelled" banner. */
	GtkWidget * filetypes_pulldown = nullptr;

	std::string s;

	/*
	  Add a drop-down list of known types to facilitate a file-types selection.
	  We store an indexer in the user data for each menu item in the popup, so
	  we can read the type we need to return.
	*/

	if (m_id == XAP_DIALOG_ID_INSERT_PICTURE)
	{
		// a pooled dialog instance may carry the cache from a previous
		// run — drop it so a re-edited file previews fresh; the old
		// graphics is bound to the previous preview widget, recreate it
		g_clear_object(&m_previewPixbuf);
		m_previewUri.clear();
		DELETEP(m_previewGC);

		GtkWidget * preview = gtk_drawing_area_new();
		gtk_widget_set_visible(preview, TRUE);
		m_preview = preview;
		gtk_widget_set_size_request (preview, PREVIEW_WIDTH, PREVIEW_HEIGHT);
		
		// place the preview area inside a container to get a nice border
		GtkWidget * preview_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
		XAP_gtk_widget_set_margin(preview_hbox, 4);
		gtk_box_append(GTK_BOX(preview_hbox), preview);
			gtk_widget_set_hexpand(preview, TRUE);
			gtk_widget_set_vexpand(preview, TRUE);
		
		// attach the preview area beside the file chooser
		gtk_box_append(GTK_BOX(chooser_hbox), preview_hbox);

		// connect some signals
		GtkSelectionModel * selModel =
			s_fc_find_selection_model(GTK_WIDGET(m_FC));
		if (selModel)
			g_signal_connect (selModel, "selection-changed",
									G_CALLBACK (file_selection_changed), static_cast<gpointer>(this));
		gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(preview),
									   s_preview_draw, static_cast<gpointer>(this), nullptr);
	}

	// hbox for our pulldown menu (GTK does its pulldown this way */
	GtkWidget * pulldown_hbox = bottom_grid
		? bottom_grid : gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 15);
	gtk_widget_set_visible(pulldown_hbox, TRUE);

	// pulldown label (with_mnemonic: convertMnemonics() produced "_"
	// accelerators, which a plain label would render literally)
	GtkWidget * filetypes_label =
		gtk_label_new_with_mnemonic(convertMnemonics(szFileTypeLabel).c_str());
	g_object_set(G_OBJECT(filetypes_label),
						 "xalign", 1.0,	 "yalign", 0.5,
						 "justify", GTK_JUSTIFY_RIGHT, nullptr);

	if (bottom_grid)
		gtk_grid_attach(GTK_GRID(bottom_grid), filetypes_label, 0, 1, 1, 1);
	else
		gtk_box_append(GTK_BOX(pulldown_hbox), filetypes_label);
			gtk_widget_set_hexpand(filetypes_label, TRUE);

	// pulldown menu
	filetypes_pulldown = gtk_drop_down_new(nullptr, nullptr);
	gtk_widget_set_visible(filetypes_pulldown, TRUE);
	if (bottom_grid)
		gtk_grid_attach(GTK_GRID(bottom_grid), filetypes_pulldown, 1, 1, 1, 1);
	else
		gtk_box_append(GTK_BOX(pulldown_hbox), filetypes_pulldown);
			gtk_widget_set_hexpand(filetypes_pulldown, TRUE);
    gtk_label_set_mnemonic_widget(GTK_LABEL(filetypes_label), filetypes_pulldown);
	//
	// add the filters to the dropdown list
	//
	GtkDropDown* combo = GTK_DROP_DOWN(filetypes_pulldown);
	XAP_makeGtkDropDown(combo);

	// Auto-detect is always an option, but a special one, so we use
	// a pre-defined constant for the type, and don't use the user-supplied
	// types yet.
	pSS->getValueUTF8(XAP_STRING_ID_DLG_FOSA_FileTypeAutoDetect,s);
	XAP_appendDropDownTextAndInt(combo, s.c_str(), XAP_DIALOG_FILEOPENSAVEAS_FILE_TYPE_AUTO);

	UT_sint32 activeItemIndex = -1;
	
	// add list items
	if (m_szSuffixes)
	{
		UT_ASSERT(g_strv_length(static_cast<gchar **>( m_szSuffixes)) == g_strv_length(static_cast<gchar **>( m_szDescriptions)));
		
		// measure one list, they should all be the same length
		UT_uint32 end = g_strv_length(const_cast<gchar **>(reinterpret_cast<const gchar * const*>( m_szDescriptions)));  // NOSONAR cpp:S859 — g_strv_length only reads the array
	  
		for (UT_uint32 i = 0; i < end; i++)
		{
			// If this type is default, save its index (i) for later use
			if (m_nTypeList[i] == m_nDefaultFileType)
				activeItemIndex = i;
			
			XAP_appendDropDownTextAndInt(combo, m_szDescriptions[i], m_nTypeList[i]);
//
// Attach a callback when it is activated to change the file suffix
//
//			g_signal_connect(G_OBJECT(thismenuitem), "activate",
//							 G_CALLBACK(s_filetypechanged),	
//							 reinterpret_cast<gpointer>(this));
		}
	}

	m_wFileTypes_PullDown = filetypes_pulldown;
	// dialog; open dialog always does auto-detect
	// TODO: should this also apply to the open dialog?
	if (m_id == XAP_DIALOG_ID_FILE_SAVEAS
        || m_id == XAP_DIALOG_ID_FILE_SAVE_IMAGE
        || ( m_id == XAP_DIALOG_ID_FILE_EXPORT && activeItemIndex >= 0 )
        )
	{
		gtk_drop_down_set_selected(combo, activeItemIndex + 1);
	}
	else if (activeItemIndex >= 0)
	{
		/* an explicit file type was requested (e.g. Insert > RTF
		 * Document…) — preselect it instead of auto-detect */
		gtk_drop_down_set_selected(combo, activeItemIndex + 1);
	}
	else
	{
		gtk_drop_down_set_selected(combo, 0);
	}

	gtk_box_append(GTK_BOX(main_vbox), pulldown_hbox);

	// ODF encryption options: only relevant for save dialogs, shown when an
	// ODF exporter is picked in the file-type pulldown.
	if (m_bSave && (m_id == XAP_DIALOG_ID_FILE_SAVEAS || m_id == XAP_DIALOG_ID_FILE_EXPORT))
	{
		std::string encLabel, pwLabel, cfLabel;
		pSS->getValueUTF8(XAP_STRING_ID_DLG_FOSA_Encrypt, encLabel);
		pSS->getValueUTF8(XAP_STRING_ID_DLG_Password_Password, pwLabel);
		pSS->getValueUTF8(XAP_STRING_ID_DLG_FOSA_ConfirmPassword, cfLabel);

		GtkWidget * enc_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
		gtk_widget_set_margin_start(enc_hbox, 12);
		gtk_widget_set_margin_end(enc_hbox, 12);
		gtk_widget_set_margin_top(enc_hbox, 6);
		gtk_widget_set_margin_bottom(enc_hbox, 6);

		m_wEncryptCheck = gtk_check_button_new_with_label(encLabel.c_str());
		m_wPasswordEntry = gtk_entry_new();
		gtk_entry_set_visibility(GTK_ENTRY(m_wPasswordEntry), FALSE);
		gtk_widget_set_sensitive(m_wPasswordEntry, FALSE);
		gtk_widget_set_hexpand(m_wPasswordEntry, TRUE);

		m_wConfirmEntry = gtk_entry_new();
		gtk_entry_set_visibility(GTK_ENTRY(m_wConfirmEntry), FALSE);
		gtk_widget_set_sensitive(m_wConfirmEntry, FALSE);
		gtk_widget_set_hexpand(m_wConfirmEntry, TRUE);

		gtk_box_append(GTK_BOX(enc_hbox), m_wEncryptCheck);
		gtk_box_append(GTK_BOX(enc_hbox), gtk_label_new(pwLabel.c_str()));
		gtk_box_append(GTK_BOX(enc_hbox), m_wPasswordEntry);
		gtk_box_append(GTK_BOX(enc_hbox), gtk_label_new(cfLabel.c_str()));
		gtk_box_append(GTK_BOX(enc_hbox), m_wConfirmEntry);

		gtk_widget_set_visible(enc_hbox, false);
		m_wEncryptBox = enc_hbox;
		gtk_box_append(GTK_BOX(main_vbox), enc_hbox);

		g_signal_connect(G_OBJECT(m_wEncryptCheck), "toggled",
						 G_CALLBACK(s_encrypt_toggled), this);
	}

	// connect the signals for OK and CANCEL and the requisite clean-close signals
	g_signal_connect(G_OBJECT(m_dialog),
							 "close-request",
							 G_CALLBACK(s_delete_clicked),
							 this);

	GtkEventController *keyctrl = gtk_event_controller_key_new();
	gtk_event_controller_set_propagation_phase(keyctrl, GTK_PHASE_CAPTURE);
	g_signal_connect(G_OBJECT(keyctrl), "key-released",
			    G_CALLBACK(fsel_key_released), nullptr);
	gtk_widget_add_controller(m_dialog, keyctrl);

	g_signal_connect (G_OBJECT (m_dialog),
				"response",
				G_CALLBACK(dialog_response), &m_answer);
	
	GtkGesture *fc_click = gtk_gesture_click_new();
	gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(fc_click),
								  GDK_BUTTON_PRIMARY);
	g_signal_connect(fc_click, "pressed",
					 G_CALLBACK(s_fc_pressed), m_FC);
	gtk_widget_add_controller(GTK_WIDGET(m_FC),
							  GTK_EVENT_CONTROLLER(fc_click));

	GtkEventController *fc_key = gtk_event_controller_key_new();
	g_signal_connect(fc_key, "key-pressed",
					 G_CALLBACK(s_fc_key_pressed), m_FC);
	gtk_widget_add_controller(GTK_WIDGET(m_FC), fc_key);

	g_signal_connect(G_OBJECT(filetypes_pulldown), "notify::selected",
					 G_CALLBACK(s_filetypechanged),
					 reinterpret_cast<gpointer>(this));

	// the initial set_active() above ran before the "changed" handler
	// was connected; refresh encrypt-option visibility for the default type
	if (m_wEncryptBox)
	{
		UT_sint32 nFileType = XAP_dropDownGetSelectedInt(GTK_DROP_DOWN(filetypes_pulldown));
		bool bShowEncrypt = false;
		if (nFileType > 0)
		{
			IE_ExpSniffer * pSniffer = IE_Exp::snifferForFileType(nFileType);
			bShowEncrypt = (pSniffer &&
							(pSniffer->recognizeSuffix(".odt") ||
							 pSniffer->recognizeSuffix(".abwn")));
		}
		gtk_widget_set_visible(m_wEncryptBox, bShowEncrypt);
	}

	// use the persistence info and/or the suggested filename
	// to properly seed the dialog.

	gchar * szPersistDirectory = nullptr;	// we must g_free this
	if (m_initialPathname.empty()) {
		// the caller did not supply initial pathname
		// (or supplied an empty one).  see if we have
		// some persistent info.

		UT_ASSERT(!m_bSuggestName);
		if (!m_persistPathname.empty())	{
			// we have a pathname from a previous use,
			// extract the directory portion and start
			// the dialog there (but without a filename).

			szPersistDirectory = UT_go_dirname_from_uri(m_persistPathname.c_str(), FALSE);
			if (szPersistDirectory) {
				GFile * folder = g_file_new_for_commandline_arg(szPersistDirectory);
				gtk_file_chooser_set_current_folder(m_FC, folder, nullptr);
				g_object_unref(folder);
			}
		}
		else
		{
			// no initial pathname given and we don't have
			// a pathname from a previous use, so just let
			// it come up in the current working directory.
		}
	}
	else
	{
		// we have an initial pathname (the name of the document
		// in the frame that we were invoked on).  if the caller
		// wanted us to suggest a filename, use the initial
		// pathname as is.  if not, use the directory portion of
		// it.

		if (m_bSuggestName)
		{
			xxx_UT_DEBUGMSG(("Iniitial filename is %s \n",m_szInitialPathname));
			if(m_id == XAP_DIALOG_ID_FILE_SAVEAS)
			{
				std::string szInitialSuffix = UT_pathSuffix(m_initialPathname);
				std::string szSaveTypeSuffix = IE_Exp::preferredSuffixForFileType(m_nDefaultFileType).utf8_str();
				if(!szInitialSuffix.empty() && !szSaveTypeSuffix.empty() 
					&& (szSaveTypeSuffix != szInitialSuffix))
				{
					std::string sFileName = m_initialPathname;
					std::string::size_type i = sFileName.find_last_of('.');
                    
					if(i != std::string::npos)
					{
						// erase to the end()
						sFileName.erase(i);
						sFileName += szSaveTypeSuffix;
						m_initialPathname = std::move(sFileName);
					}
				}
			}
			if (UT_go_path_is_uri(m_initialPathname.c_str()) || UT_go_path_is_path(m_initialPathname.c_str())) {
				GFile * file = g_file_new_for_commandline_arg(m_initialPathname.c_str());
				gtk_file_chooser_set_file(m_FC, file, nullptr);
				g_object_unref(file);
			}
		}
		else
		{
			if (UT_go_path_is_uri(m_initialPathname.c_str()) || UT_go_path_is_path(m_initialPathname.c_str())) {
				szPersistDirectory = UT_go_dirname_from_uri(m_initialPathname.c_str(), FALSE);
				if (szPersistDirectory) {
					GFile * folder = g_file_new_for_commandline_arg(szPersistDirectory);
					gtk_file_chooser_set_current_folder(m_FC, folder, nullptr);
					g_object_unref(folder);
				}
			}
			else
			{
				// we are dealing with a plain filename, not an URI or path, so 
				// just let it come up in the current working directory.
			}
		}
	}

	// center and show the dialog (sets transient parent, default
	// response, help button); deferred from above — see comment there
	abiSetupModalDialog(GTK_DIALOG(m_dialog), pFrame, this,
						GTK_RESPONSE_ACCEPT);

	bool bResult = _run_main_loop(pFrame, filetypes_pulldown);

	if (bResult)
	{
		UT_ASSERT(!m_finalPathnameCandidate.empty());

		// store final path name and file type
		m_finalPathname = std::move(m_finalPathnameCandidate);
		m_finalPathnameCandidate.clear();

		// what a long ugly line of code
		m_nFileType = XAP_dropDownGetSelectedInt(GTK_DROP_DOWN(filetypes_pulldown));
	}

	if (m_dialog != nullptr) {
		gtk_window_destroy(GTK_WINDOW(m_dialog));
		m_dialog = nullptr;
		m_FC = nullptr;
		FREEP(szPersistDirectory);
	}

	return;
}

void XAP_UnixDialog_FileOpenSaveAs::previewInvalidate (void)
{
	if (m_preview)
		gtk_widget_queue_draw (m_preview);
}

/* Read + decode file_name into a pixbuf for the preview, or nullptr
 * when the file is unusable.  This runs on the UI thread, so it is
 * deliberately bounded: non-regular files, unreadable files, files
 * whose declared size exceeds PREVIEW_MAX_FILE_SIZE, and buffers the
 * image sniffers do not recognize all bail out before the decode. */
GdkPixbuf * XAP_UnixDialog_FileOpenSaveAs::decodePreview (const char * file_name)
{
	// are we dealing with a file or directory here?
	GStatBuf st;
	if (!g_stat (file_name, &st) && !S_ISREG(st.st_mode))
		return nullptr;

	GsfInput * input = UT_go_file_open (file_name, nullptr);
	if (!input)
		return nullptr;

	// gsf_input_size is a signed gsf_off_t and can be -1 on error;
	// clamping that through UT_MIN into UT_uint32 would wrap huge and
	// overflow Buf.
	const gsf_off_t inputSize = gsf_input_size(input);
	if (inputSize <= 0 || inputSize > PREVIEW_MAX_FILE_SIZE)
	{
		g_object_unref (G_OBJECT (input));
		return nullptr;
	}
	const UT_uint32 num_bytes = static_cast<UT_uint32>(inputSize);

	char Buf[4097] = "";  // 4096+nul ought to be enough
	UT_uint32 iNumbytes = static_cast<UT_uint32>(UT_MIN(inputSize, static_cast<gsf_off_t>(4096)));
	gsf_input_read(input, iNumbytes, reinterpret_cast<guint8 *>((Buf)));
	Buf[iNumbytes] = '\0';

	IEGraphicFileType ief = IE_ImpGraphic::fileTypeForContents(Buf,4096);
	if((ief == IEGFT_Unknown) || (ief == IEGFT_Bogus))
	{
		g_object_unref (G_OBJECT (input));
		return nullptr;
	}
	g_object_unref (G_OBJECT (input));
	input = UT_go_file_open (file_name, nullptr);
	if (!input)
		return nullptr;
	const UT_Byte * bytes = reinterpret_cast<const UT_Byte*>(gsf_input_read(input, num_bytes, nullptr));
	if(bytes == nullptr)
	{
		g_object_unref (G_OBJECT (input));
		return nullptr;
	}
	UT_ByteBuf * pBB = new UT_ByteBuf();
	pBB->append(bytes,num_bytes);
	g_object_unref (G_OBJECT (input));
	//
	// OK load the data into a GdkPixbuf
	//
	GdkPixbuf * pixbuf = pixbufForByteBuf ( pBB);
	delete pBB;
	return pixbuf;
}

gint XAP_UnixDialog_FileOpenSaveAs::previewPicture (cairo_t * cr)
{
	UT_return_val_if_fail (m_FC && m_preview && cr, 0);

	UT_ASSERT(XAP_App::getApp());

	const XAP_StringSet * pSS = m_pApp->getStringSet();
	UT_return_val_if_fail( pSS, 0 );

	/* do not try to scale an image to a 1x1 pibuf, this might happen when
	   the widget size has notbeen allocated or if there is no room for it,
	   that might freeze gdk_pixbuf */
	GtkAllocation alloc;
	alloc.x = alloc.y = 0;
	alloc.width = gtk_widget_get_width(m_preview);
	alloc.height = gtk_widget_get_height(m_preview);
	if (alloc.width <= 1 || alloc.height <= 1)
		return 0;

	/* The GTK4 draw callback hands us the widget's cairo_t: painting
	 * must land on it.  Keep one persistent graphics for the preview —
	 * the old code built a scratch graphics per call whose backing
	 * surface was deleted on return, so the preview never reached the
	 * screen at all (the decode still ran on every repaint). */
	if (!m_previewGC)
	{
		GR_UnixCairoAllocInfo ai(m_preview);
		m_previewGC =
			static_cast<GR_CairoGraphics*>( XAP_App::getApp()->newGraphics(ai));
	}
	GR_CairoGraphics* pGr = m_previewGC;

	GR_Font * fnt = pGr->findFont("Times New Roman",
								  "normal", "", "normal",
								  "", "12pt",
								  pSS->getLanguageName());
	pGr->setFont(fnt);

	std::string s;
	pSS->getValueUTF8(XAP_STRING_ID_DLG_IP_No_Picture_Label, s);
	UT_UTF8String str(s);

	/* Decode at most once per selected file; subsequent repaints of
	 * the preview area reuse the cached pixbuf. */
	gchar * file_name = xap_gtk_file_chooser_get_uri(m_FC);
	if (!file_name || m_previewUri != file_name)
	{
		UT_DEBUGMSG(("file_name %s \n", file_name ? file_name : "(null)"));
		g_clear_object(&m_previewPixbuf);
		m_previewUri.clear();
		if (file_name)
		{
			m_previewPixbuf = decodePreview(file_name);
			m_previewUri = file_name;
		}
	}
	g_free(file_name);

	int answer = 0;

	pGr->setCairo(cr);
	{
		GR_Painter painter(pGr);
		painter.clearArea(0, 0, pGr->tlu(alloc.width), pGr->tlu(alloc.height));

		if (!m_previewPixbuf)
		{
			painter.drawChars (str.ucs4_str().ucs4_str(), 0, static_cast<int>(str.size()), pGr->tlu(12), pGr->tlu(static_cast<int>(alloc.height / 2)) - pGr->getFontHeight(fnt)/2);
		}
		else
		{
			UT_sint32 iImageWidth  = gdk_pixbuf_get_width (m_previewPixbuf);
			UT_sint32 iImageHeight = gdk_pixbuf_get_height (m_previewPixbuf);
			double scale_factor = 1.0;
			if (alloc.width < iImageWidth || alloc.height < iImageHeight)
				scale_factor = MIN( static_cast<double>(alloc.width)/iImageWidth,
									static_cast<double>(alloc.height)/iImageHeight);

			UT_sint32 scaled_width  = static_cast<int>(scale_factor * iImageWidth);
			UT_sint32 scaled_height = static_cast<int>(scale_factor * iImageHeight);

			GR_UnixImage image(nullptr, static_cast<GdkPixbuf*>(g_object_ref(m_previewPixbuf)));
			image.scale(scaled_width,scaled_height);
			painter.drawImage(&image,
							  pGr->tlu(static_cast<int>((alloc.width  - scaled_width ) / 2)),
							  pGr->tlu(static_cast<int>((alloc.height - scaled_height) / 2)));

			answer = 1;
		}
	}
	pGr->setCairo(nullptr);

	return answer;
}

GdkPixbuf *  XAP_UnixDialog_FileOpenSaveAs::pixbufForByteBuf (UT_ByteBuf * pBB)
{
	if ( !pBB || !pBB->getLength() )
		return nullptr;

	GdkPixbuf * pixbuf = nullptr;

	bool bIsXPM = false;
	const char * szBuf = reinterpret_cast<const char *>(pBB->getPointer(0));
	if((pBB->getLength() > 9) && (strncmp (szBuf, "/* XPM */", 9) == 0))
	{
		bIsXPM = true;
	}

	if(bIsXPM)
	{
		UT_DEBUGMSG(("XPM is no longer supported\n"));
		UT_ASSERT_NOT_REACHED();
	}
	else
	{
		GError * err = nullptr;
		GdkPixbufLoader * ldr = nullptr;

		ldr = xap_gtk_pixbuf_loader_new_capped ();
		if (!ldr)
			{
				UT_DEBUGMSG (("GdkPixbuf: couldn't create loader! WTF?\n"));
				UT_ASSERT (ldr);
				return nullptr ;
			}

		if ( FALSE== gdk_pixbuf_loader_write (ldr, static_cast<const guchar *>(pBB->getPointer (0)),
											  static_cast<gsize>(pBB->getLength ()), &err) )
			{
				UT_DEBUGMSG(("DOM: couldn't write to loader: %s\n", err->message));
				g_error_free(err);
				gdk_pixbuf_loader_close (ldr, nullptr);
				g_object_unref (G_OBJECT(ldr));
				return nullptr ;
			}
		
		gdk_pixbuf_loader_close (ldr, nullptr);
		pixbuf = gdk_pixbuf_loader_get_pixbuf (ldr);

		// ref before closing the loader
		if ( pixbuf )
			g_object_ref (G_OBJECT(pixbuf));

		g_object_unref (G_OBJECT(ldr));

		// loaders that ignored the scaled-decode hint deliver the
		// full-size image — bound it here (consumes our reference)
		pixbuf = xap_gtk_pixbuf_enforce_limits (pixbuf);
	}

	return pixbuf;
}
