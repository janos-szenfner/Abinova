/* Abinova
 * Copyright (C) 2026 Abinova contributors
 *
 * Chart data editor dialog — edits the chart model in its line-based
 * source form, mirroring how equations are edited as LaTeX source.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 */

#pragma once

#include "xap_Frame.h"
#include "xap_Dialog.h"
#include "ut_string_class.h"

class ABI_EXPORT AP_Dialog_Chart : public XAP_Dialog_NonPersistent
{
public:
	AP_Dialog_Chart(XAP_DialogFactory * pDlgFactory, XAP_Dialog_Id id);
	virtual ~AP_Dialog_Chart(void);

	enum tAnswer: uint8_t { a_OK, a_CANCEL };

	tAnswer getAnswer(void) const { return m_answer; }

	void setSource(const std::string & s) { m_sSource = s; }
	const std::string & getSource(void) const { return m_sSource; }

protected:
	tAnswer     m_answer;
	std::string m_sSource;
};
