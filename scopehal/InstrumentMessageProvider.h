/***********************************************************************************************************************
*                                                                                                                      *
* libscopehal                                                                                                          *
*                                                                                                                      *
* Copyright (c) 2012-2026 Andrew D. Zonenberg and contributors                                                         *
* All rights reserved.                                                                                                 *
*                                                                                                                      *
* Redistribution and use in source and binary forms, with or without modification, are permitted provided that the     *
* following conditions are met:                                                                                        *
*                                                                                                                      *
*    * Redistributions of source code must retain the above copyright notice, this list of conditions, and the         *
*      following disclaimer.                                                                                           *
*                                                                                                                      *
*    * Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the       *
*      following disclaimer in the documentation and/or other materials provided with the distribution.                *
*                                                                                                                      *
*    * Neither the name of the author nor the names of any contributors may be used to endorse or promote products     *
*      derived from this software without specific prior written permission.                                           *
*                                                                                                                      *
* THIS SOFTWARE IS PROVIDED BY THE AUTHORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED   *
* TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL *
* THE AUTHORS BE HELD LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES        *
* (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR       *
* BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT *
* (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE       *
* POSSIBILITY OF SUCH DAMAGE.                                                                                          *
*                                                                                                                      *
***********************************************************************************************************************/

/**
	@file
	@author Daniel Bauer
	@brief Declaration of InstrumentMessageProvider
	@ingroup core
 */

#ifndef InstrumentMessageProvider_h
#define InstrumentMessageProvider_h

#include <vector>

#include "InstrumentMessage.h"

class InstrumentMessageProvider
{
public:

	InstrumentMessageProvider()
	{}
	~InstrumentMessageProvider()
	{}

	bool HasMessages() const
	{ return !m_messages.empty(); }

	const std::vector<InstrumentMessage>& GetMessages() const
	{ return m_messages; }

protected:

	void ClearMessages()
	{ m_messages.clear(); }

	///@brief Attach a new message to the instrument
	void AddMessage(const InstrumentMessage& msg)
	{ m_messages.push_back(msg); }
	
	///@brief Attach a new message to the instrument
	void AddMessage(InstrumentMessageType type, Severity severity, const std::string& title, const std::string& msg)
	{ AddMessage(InstrumentMessage(type, severity, title, msg)); }

	///@brief Attach a new message to the instrument
	void AddMessage(InstrumentMessageType type, Severity severity, const std::string& msg)
	{ AddMessage(type, severity, "", msg); }

	///@brief Add a new warning message
	void AddWarningMessage(const std::string& title, const std::string& msg)
	{ AddMessage(INST_MSG_UNKNOWN, Severity::WARNING, title, msg); }

private:
	std::vector<InstrumentMessage> m_messages;
};

#endif
