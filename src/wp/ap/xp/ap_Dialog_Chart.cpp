/* Abinova
 * Copyright (C) 2026 Abinova contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 */

#include "ap_Dialog_Chart.h"

AP_Dialog_Chart::AP_Dialog_Chart(XAP_DialogFactory * pDlgFactory, XAP_Dialog_Id id)
	: XAP_Dialog_NonPersistent(pDlgFactory,id)
	, m_answer(a_CANCEL)
{
}

AP_Dialog_Chart::~AP_Dialog_Chart(void)
{
}
