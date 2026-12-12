/* Abinova
 * Copyright (C) 2026 Abinova contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 */

#pragma once

#include "ap_Dialog_Chart.h"

class AP_UnixDialog_Chart : public AP_Dialog_Chart
{
public:
	AP_UnixDialog_Chart(XAP_DialogFactory * pDlgFactory, XAP_Dialog_Id id);
	virtual ~AP_UnixDialog_Chart(void);

	virtual void runModal(XAP_Frame * pFrame) override;

	static XAP_Dialog * static_constructor(XAP_DialogFactory *, XAP_Dialog_Id id);

protected:
	GtkWidget * _constructWindow(void);

	GtkWidget *   m_windowMain;
	GtkWidget *   m_wText;
};
