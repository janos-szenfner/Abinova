/* Abinova
 * Copyright (C) 2026 Abinova contributors
 *
 * Chart data editor — the chart model in its line-based source form,
 * mirroring how equations are edited as their LaTeX source.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 */

#include <stdlib.h>

#include "ut_string.h"
#include "ut_assert.h"
#include "ut_debugmsg.h"

#include "xap_UnixDialogHelper.h"
#include "xap_App.h"
#include "xap_UnixApp.h"
#include "xap_Frame.h"

#include "ap_Strings.h"
#include "ap_Dialog_Id.h"
#include "ap_UnixDialog_Chart.h"

XAP_Dialog * AP_UnixDialog_Chart::static_constructor(XAP_DialogFactory * pFactory,
													 XAP_Dialog_Id id)
{
	return new AP_UnixDialog_Chart(pFactory,id);
}

AP_UnixDialog_Chart::AP_UnixDialog_Chart(XAP_DialogFactory * pDlgFactory,
										 XAP_Dialog_Id id)
	: AP_Dialog_Chart(pDlgFactory, id)
	, m_windowMain(nullptr)
	, m_wText(nullptr)
{
}

AP_UnixDialog_Chart::~AP_UnixDialog_Chart(void)
{
}

void AP_UnixDialog_Chart::runModal(XAP_Frame * pFrame)
{
	m_windowMain = _constructWindow();
	UT_return_if_fail(m_windowMain);

	GtkTextBuffer * buffer =
		gtk_text_view_get_buffer(GTK_TEXT_VIEW(m_wText));
	gtk_text_buffer_set_text(buffer, m_sSource.c_str(), -1);

	switch (abiRunModalDialog(GTK_DIALOG(m_windowMain),
							  pFrame, this, GTK_RESPONSE_OK, false))
	{
	case GTK_RESPONSE_OK:
	{
		GtkTextIter startIter, endIter;
		gtk_text_buffer_get_start_iter(buffer, &startIter);
		gtk_text_buffer_get_end_iter(buffer, &endIter);
		gchar * sz = gtk_text_buffer_get_text(buffer, &startIter,
											  &endIter, TRUE);
		m_sSource = sz ? sz : "";
		g_free(sz);
		m_answer = AP_Dialog_Chart::a_OK;
		break;
	}
	default:
		m_answer = AP_Dialog_Chart::a_CANCEL;
		break;
	}

	abiDestroyWidget(m_windowMain);
	m_windowMain = nullptr;
}

GtkWidget * AP_UnixDialog_Chart::_constructWindow(void)
{
	GtkWidget * window = gtk_dialog_new();
	gtk_window_set_title(GTK_WINDOW(window), "Edit Chart");
	gtk_window_set_default_size(GTK_WINDOW(window), 520, 460);

	gtk_dialog_add_button(GTK_DIALOG(window), "_Cancel", GTK_RESPONSE_CANCEL);
	gtk_dialog_add_button(GTK_DIALOG(window), "_OK", GTK_RESPONSE_OK);
	gtk_dialog_set_default_response(GTK_DIALOG(window), GTK_RESPONSE_OK);

	GtkWidget * content = gtk_dialog_get_content_area(GTK_DIALOG(window));
	gtk_widget_set_margin_top(content, 8);
	gtk_widget_set_margin_bottom(content, 8);
	gtk_widget_set_margin_start(content, 8);
	gtk_widget_set_margin_end(content, 8);

	GtkWidget * hint = gtk_label_new(
		"Edit the chart in its source form — one key per line:\n"
		"type: bar|line|pie|scatter|area, horizontal: yes, title: …,\n"
		"grouping: clustered|stacked|percentStacked, legend: right|left|top|bottom|off,\n"
		"categories: A, B, C, series: Name: v1, v2, v3 (scatter x after a pipe),\n"
		"series-color: RRGGBB, point-color: index RRGGBB");
	gtk_label_set_xalign(GTK_LABEL(hint), 0.0);
	gtk_widget_set_margin_bottom(hint, 6);
	gtk_box_append(GTK_BOX(content), hint);

	GtkWidget * scroll = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(scroll, TRUE);
	gtk_widget_set_hexpand(scroll, TRUE);
	m_wText = gtk_text_view_new();
	gtk_text_view_set_monospace(GTK_TEXT_VIEW(m_wText), TRUE);
	gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(m_wText), GTK_WRAP_WORD_CHAR);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), m_wText);
	gtk_box_append(GTK_BOX(content), scroll);

	return window;
}
