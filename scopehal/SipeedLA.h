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
#include <libusb-1.0/libusb.h>
#include <bitset>

/**
	@brief Slogic logic analyzer driver so far primarily for SLogic8U2
	@ingroup scopedrivers
*/
class SipeedLA : public SCPIOscilloscope
{
public:
	SipeedLA(SCPITransport* transport);
	virtual ~SipeedLA();

	virtual unsigned int GetInstrumentTypes() const { return Instrument::INST_OSCILLOSCOPE; }
	virtual uint32_t GetInstrumentTypesForChannel(size_t) const { return Instrument::INST_OSCILLOSCOPE; }
	virtual bool AcquireData() override;
	virtual bool IsChannelEnabled(size_t ch) override;
	virtual void EnableChannel(size_t i) override;
	virtual void DisableChannel(size_t i) override;
	virtual OscilloscopeChannel::CouplingType GetChannelCoupling(size_t ch) { (void) ch; return OscilloscopeChannel::CouplingType::COUPLE_SYNTHETIC; }
	virtual void SetChannelCoupling(size_t i, OscilloscopeChannel::CouplingType type) {(void) i; (void) type;}
	virtual std::vector<OscilloscopeChannel::CouplingType> GetAvailableCouplings(size_t ch) { return {GetChannelCoupling(ch)}; }
	virtual double GetChannelAttenuation(size_t ch) { (void) ch; return 1; }
	virtual void SetChannelAttenuation(size_t ch, double atten) {(void) ch; (void) atten;}
	virtual unsigned int GetChannelBandwidthLimit(size_t ch) { (void) ch; return 0; }
	virtual void SetChannelBandwidthLimit(size_t i, unsigned int limit_mhz) {(void) i; (void) limit_mhz; }
	virtual OscilloscopeChannel* GetExternalTrigger() { return nullptr; }
	virtual float GetChannelVoltageRange(size_t i, size_t stream) { (void) i; (void) stream; return 1; }
	virtual void SetChannelVoltageRange(size_t i, size_t stream, float range) {(void) i; (void) stream; (void) range;}
	virtual float GetChannelOffset(size_t ch, size_t stream) { (void) ch; (void) stream; return 0; }
	virtual void SetChannelOffset(size_t ch, size_t stream, float offset) {(void) ch; (void) stream, (void) offset; }
	virtual TriggerMode PollTrigger() override;
	virtual void PushTrigger() override {}
	virtual void PullTrigger() override {}
	virtual void Start() override;
	virtual void StartSingleTrigger() { this->Start(); }
	virtual void Stop() override;
	virtual void ForceTrigger() { this->Start(); }
	virtual bool IsTriggerArmed();
	virtual uint64_t GetSampleRate() override;
	virtual std::vector<uint64_t> GetSampleRatesNonInterleaved() override;
	virtual std::vector<uint64_t> GetSampleDepthsNonInterleaved() override;
	virtual void SetSampleDepth(uint64_t s) override { this->m_sampleDepth = s; }
	virtual uint64_t GetSampleDepth() override { return m_sampleDepth; }
	virtual void SetSampleRate(uint64_t) override;
	virtual void SetTriggerOffset(int64_t x) override { (void) x;}
	virtual int64_t GetTriggerOffset() override { return 0; }

	// Interleaved functionality
	virtual bool HasInterleavingControls() override { return false; }
	virtual std::vector<uint64_t> GetSampleRatesInterleaved() override { return this->GetSampleRatesNonInterleaved(); }
	virtual bool IsInterleaving() override { return false; }
	virtual bool SetInterleaving(bool) override { return false; }
	virtual std::set<InterleaveConflict> GetInterleaveConflicts() { return std::set<InterleaveConflict>(); }
	virtual std::vector<uint64_t> GetSampleDepthsInterleaved() override { return this->GetSampleDepthsNonInterleaved(); }

	static std::string GetDriverNameInternal();
	static std::vector<SCPIInstrumentModel> GetDriverSupportedModels()
	{
		return {
			{"SLogic8", {{ SCPITransportType::TRANSPORT_NULL, "359f:0300"}}}
		};
	}
	OSCILLOSCOPE_INITPROC(SipeedLA)
private:
	static constexpr size_t bufSize = 32768;
	uint64_t m_sampleRateMhz = 40;
	uint64_t m_sampleDepth = bufSize;
	size_t getChannelsUsed();
	std::bitset<8> m_channelsEnabled{0xFF};

	libusb_context* usbCtx = nullptr;
	libusb_device_handle* usbDev = nullptr;
	bool m_running = false;
};

#endif
