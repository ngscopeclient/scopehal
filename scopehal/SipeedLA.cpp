/***********************************************************************************************************************
*                                                                                                                      *
* libscopehal                                                                                                          *
*                                                                                                                      *
* Copyright (c) 2026 Andrew D. Zonenberg and contributors                                                         *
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
	@file SipeedLA.h
	@author Daniel Bauer
	@brief Implementation of Sipeed SLogic LA. Currently it only supports the Slogic8 as it uses a different protocol than the 16- and 32-bit variants.
	@ingroup scopedrivers
*/

#include "scopehal.h"
#include "SipeedLA.h"
#include <iostream>

using namespace std;

SipeedLA::SipeedLA(SCPITransport* transport)
	: SCPIDevice(transport)
	, SCPIInstrument(transport)
	, RemoteBridgeOscilloscope(transport)
{
	m_availRates.dirty = true;
	m_availDepths.dirty = true;

    char lbl[8];
    for(int i=0; i<8; i++)
    {
        snprintf(lbl, sizeof(lbl), "D%d", i);
        m_channels.push_back(new OscilloscopeChannel(
            this,
            lbl,
            GetDefaultChannelColor(i),
            Unit(Unit::UNIT_FS), Unit(Unit::UNIT_COUNTS),
            Stream::STREAM_TYPE_DIGITAL,
            i)
		);
    }
}

SipeedLA::~SipeedLA()
{
}

vector<uint64_t> SipeedLA::GetSampleDepthsNonInterleaved()
{
	lock_guard<recursive_mutex> lock(m_cacheMutex);
	if(this->m_availDepths.dirty) {
		this->m_availDepths.value.clear();
		string resp = this->m_transport->SendCommandQueuedWithReply("DEPTHS?");

		stringstream ss(resp);
		string token;
		while(getline(ss, token, ','))
		{
			this->m_availDepths.value.push_back(stoull(token));
		}
		this->m_availDepths.dirty = false;
	}
	return m_availDepths.value;
}

vector<uint64_t> SipeedLA::GetSampleRatesNonInterleaved()
{
	lock_guard<recursive_mutex> lock(m_cacheMutex);
	if(this->m_availRates.dirty) {
		this->m_availRates.value.clear();
		string resp = this->m_transport->SendCommandQueuedWithReply("RATES?");

		stringstream ss(resp);
		string token;
		while(getline(ss, token, ','))
		{
			uint64_t fs = stoull(token);
			uint64_t hz = FS_PER_SECOND / fs;
			this->m_availRates.value.push_back(hz);
		}
		this->m_availRates.dirty = false;
	}
	return m_availRates.value;
}
void SipeedLA::EnableChannel(size_t ch)
{
	RemoteBridgeOscilloscope::EnableChannel(ch);
	this->m_availDepths.dirty = true;
	this->m_availRates.dirty = true;
}
void SipeedLA::DisableChannel(size_t ch)
{
	RemoteBridgeOscilloscope::DisableChannel(ch);
	this->m_availDepths.dirty = true;
	this->m_availRates.dirty = true;
}

bool SipeedLA::AcquireData()
{
	return true;
}

Oscilloscope::TriggerMode SipeedLA::PollTrigger()
{
	return TRIGGER_MODE_STOP;
}

OscilloscopeChannel* SipeedLA::GetExternalTrigger()
{
	return nullptr;
}
