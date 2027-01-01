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
	, m_srate(0, true)
	, m_sdepth(0, true)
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
		LogDebug("Loading up new rates");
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

uint64_t SipeedLA::GetSampleRate()
{
	lock_guard<recursive_mutex> lock(m_cacheMutex);
	if(this->m_srate.dirty)
	{
		LogDebug("Reloading sample rate");
		string resp = this->m_transport->SendCommandQueuedWithReply("RATE?");
		this->m_srate.value = stoull(resp);
		this->m_srate.dirty = false;
	}
	return this->m_srate.value;
}


uint64_t SipeedLA::GetSampleDepth()
{
	lock_guard<recursive_mutex> lock(m_cacheMutex);
	if(this->m_sdepth.dirty)
	{
		LogDebug("Reloading sample depth");
		string resp = this->m_transport->SendCommandQueuedWithReply("DEPTH?");
		this->m_sdepth.value = stoull(resp);
		this->m_sdepth.dirty = false;
	}
	return this->m_sdepth.value;
}

void SipeedLA::SetSampleDepth(uint64_t x)
{
	RemoteBridgeOscilloscope::SetSampleDepth(x);
	this->m_sdepth.dirty = true;
}
void SipeedLA::SetSampleRate(uint64_t x)
{
	RemoteBridgeOscilloscope::SetSampleRate(x);
	this->m_srate.dirty = true;
}

void SipeedLA::EnableChannel(size_t ch)
{
	LogDebug("Enabling channels %zu\n", ch);
	RemoteBridgeOscilloscope::EnableChannel(ch);
	lock_guard<recursive_mutex> lock(m_cacheMutex);
	this->m_availDepths.dirty = true;
	this->m_availRates.dirty = true;
	this->m_srate.dirty = true;
	this->m_sdepth.dirty = true;
}
void SipeedLA::DisableChannel(size_t ch)
{
	LogDebug("Disabling channels %zu\n", ch);
	RemoteBridgeOscilloscope::DisableChannel(ch);
	lock_guard<recursive_mutex> lock(m_cacheMutex);
	this->m_availDepths.dirty = true;
	this->m_availRates.dirty = true;
	this->m_srate.dirty = true;
	this->m_sdepth.dirty = true;
}

bool SipeedLA::AcquireData()
{
#pragma pack(push, 1)
	struct
	{
		//Sequence nu,ber
		uint32_t sequence;

		//Number of channels in the current waveform. The data is bit-packed
		uint16_t nChannels;
		// Number of samples in the current waveform
		uint64_t numBytes;

		//Sample interval.
		//May be different from m_srate if we changed the rate after the trigger was armed
		int64_t fs_per_sample;

	} wfmhdrs;
#pragma pack(pop)
	LogDebug("Trying to acquire\n");
	//Read global waveform settings (independent of each channel)
	if(!m_transport->ReadRawData(sizeof(wfmhdrs), reinterpret_cast<uint8_t*>(&wfmhdrs)))
		return false;

	ChannelsDownloadStarted();

	//Acknowledge receipt of this waveform
	m_lastSeq = wfmhdrs.sequence;
	m_transport->SendRawData(4, reinterpret_cast<uint8_t*>(&m_lastSeq));

	this->m_readBuffer.clear();
	this->m_readBuffer.resize(wfmhdrs.numBytes);
	if(!m_transport->ReadRawData(wfmhdrs.numBytes, this->m_readBuffer.data()))
		return false;

	SequenceSet s;
	uint64_t nSamples = this->GetSampleDepth();

	for(int ch=0; ch<wfmhdrs.nChannels; ch++) {
		if(!this->IsChannelEnabled(ch))
			continue;
		auto cap = new UniformDigitalWaveform;
		cap->m_timescale = FS_PER_SECOND / this->GetSampleRate();
		cap->m_triggerPhase = 0;
		cap->m_startTimestamp = time(nullptr);
		cap->m_startFemtoseconds = 0;
		cap->PrepareForCpuAccess();
		cap->Reserve(nSamples * 8 / wfmhdrs.nChannels);

		// Read data
		for(uint64_t i=0; i<wfmhdrs.numBytes; i++) {
			const uint8_t b = this->m_readBuffer[i];
			if(wfmhdrs.nChannels == 8) {
				cap->m_samples.push_back((b & (1 << ch)) != 0);
			} else if (wfmhdrs.nChannels == 4) {
				cap->m_samples.push_back((b & (1 << ch)) != 0);
				cap->m_samples.push_back((b & (1 << (ch+4))) != 0);
			} else {
				cap->m_samples.push_back((b & (1 << ch)) != 0);
				cap->m_samples.push_back((b & (1 << (ch+2))) != 0);
				cap->m_samples.push_back((b & (1 << (ch+4))) != 0);
				cap->m_samples.push_back((b & (1 << (ch+6))) != 0);
			}
		}

		cap->MarkModifiedFromCpu();
		s[GetOscilloscopeChannel(ch)] = cap;
	}
	m_pendingWaveformsMutex.lock();
	this->m_pendingWaveforms.push_back(s);
	m_pendingWaveformsMutex.unlock();
	ChannelsDownloadFinished();

	if(m_triggerOneShot)
		m_triggerArmed = false;

	return true;
}

Oscilloscope::TriggerMode SipeedLA::PollTrigger()
{
	if(!IsTriggerArmed())
		return TRIGGER_MODE_STOP;
	if(dynamic_cast<SCPITwinLanTransport*>(m_transport)->GetSecondarySocket().GetRxBytesAvailable() > 0)
	{
		return TRIGGER_MODE_TRIGGERED;
	}
	return TRIGGER_MODE_RUN;
}

OscilloscopeChannel* SipeedLA::GetExternalTrigger()
{
	return nullptr;
}