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
	@brief Declaration of InstrumentMessage
	@ingroup core
 */
#ifndef InstrumentMessage_H
#define InstrumentMessage_H

#include "LogMessage.h"

using namespace std;

/**
 * @brief The type of an InstrumentMessage, that can group issues together
 * @ingroup core
 **/
enum InstrumentMessageType
{
	INST_MSG_UNKNOWN,
	INST_MSG_CLIPPING,
	INST_MSG_OUT_OF_CAL,
	INST_MSG_SELF_TEST,
	INST_MSG_INVALID_PARAMS,
};

/**
 * @brief A Message to the user from an instrument
 * @ingroup core
 
 A instrument specific message, that can have a concrete type
**/
class InstrumentMessage : public LogMessage
{
public:
	InstrumentMessage(InstrumentMessageType type, Severity severity, const std::string& title, const std::string& msg)
		: LogMessage(severity, title, msg)
		, m_type(type)
	{}

	InstrumentMessageType GetType() const
	{ return m_type; }
private:
	InstrumentMessageType m_type;
};

inline string_view to_string(InstrumentMessageType type)
{
	static constexpr string_view names[] = {"Unknown",
		"Clipping",
		"Out of Cal",
		"Self Test",
		"Invalid Parameters",
	};
	int idx = static_cast<int>(type);
	if(idx < 0 || static_cast<size_t>(idx) >= std::size(names))
		idx = 0;
	return names[idx];
}

#endif
