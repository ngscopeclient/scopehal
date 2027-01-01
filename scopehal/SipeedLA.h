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
	@brief Declaration of Sipeed SLogic LA
	@ingroup scopedrivers
*/

#ifndef SIPEEDLA_H
#define SIPEEDLA_H
#include <bitset>
#include "RemoteBridgeOscilloscope.h"

template<typename T>
struct RemoteValue
{
	T value;
	bool dirty;
};

/**
	@brief Slogic logic analyzer driver so far primarily for SLogic8U2
	@ingroup scopedrivers
*/
class SipeedLA : public virtual RemoteBridgeOscilloscope
{
public:
	SipeedLA(SCPITransport* transport);
	virtual ~SipeedLA();

	virtual std::vector<uint64_t> GetSampleDepthsNonInterleaved() override;
	virtual std::vector<uint64_t> GetSampleRatesNonInterleaved() override;
	virtual uint64_t GetSampleRate() override;
	virtual uint64_t GetSampleDepth() override;
	virtual void SetSampleRate(uint64_t x) override;
	virtual void SetSampleDepth(uint64_t x) override;

	virtual void EnableChannel(size_t ch) override;
	virtual void DisableChannel(size_t ch) override;

	virtual bool AcquireData() override;
	virtual OscilloscopeChannel* GetExternalTrigger() override;
	virtual Oscilloscope::TriggerMode PollTrigger() override;

	virtual unsigned int GetInstrumentTypes() const override
	{ return Instrument::INST_OSCILLOSCOPE; }
	virtual uint32_t GetInstrumentTypesForChannel(size_t) const override
	{ return Instrument::INST_OSCILLOSCOPE; }
	virtual std::vector<OscilloscopeChannel::CouplingType> GetAvailableCouplings(size_t) override
	{ return {OscilloscopeChannel::CouplingType::COUPLE_SYNTHETIC}; }
	virtual double GetChannelAttenuation(size_t) override
	{ return 0; }
	virtual void SetChannelAttenuation(size_t, double) override
	{}
	virtual unsigned int GetChannelBandwidthLimit(size_t)
	{ return 0; }
	virtual void SetChannelBandwidthLimit(size_t, unsigned int)
	{}

	// Interleaving
	virtual bool HasInterleavingControls() override
	{ return false; }
	virtual bool IsInterleaving()
	{ return false; }
	virtual bool SetInterleaving(bool) override
	{ return false; }
	virtual std::set<Oscilloscope::InterleaveConflict> GetInterleaveConflicts() override
	{ return {}; }
	virtual std::vector<uint64_t> GetSampleDepthsInterleaved() override
	{ return {}; }
	virtual std::vector<uint64_t> GetSampleRatesInterleaved() override
	{ return {}; }

public:
	static std::string GetDriverNameInternal()
	{ return "sipeed_la"; }
	OSCILLOSCOPE_INITPROC(SipeedLA);
private:
	RemoteValue<std::vector<uint64_t>> m_availDepths;
	RemoteValue<std::vector<uint64_t>> m_availRates;
	RemoteValue<uint64_t> m_srate;
	RemoteValue<uint64_t> m_sdepth;
	uint32_t m_lastSeq;
	std::vector<uint8_t> m_readBuffer;
};

#endif
