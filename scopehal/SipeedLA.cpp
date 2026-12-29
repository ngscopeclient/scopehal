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
	: SCPIDevice(transport, false)
	, SCPIInstrument(transport, false)
{
	auto conStr = transport->GetConnectionString();
	auto colon = conStr.find(":");
	if(colon == string::npos) {
		cerr << "SipeedLA: Invalid transport connection (VID:PID)\n";
		return;
	}
	int vid = stoi(conStr.substr(0, colon), nullptr, 16);
	int pid = stoi(conStr.substr(colon+1), nullptr, 16);

	if(libusb_init(&this->usbCtx) != 0) {
		cerr << "SipeedLA: Failed to initialize libusb\n";
		return;
	}
	this->usbDev = libusb_open_device_with_vid_pid(this->usbCtx, vid, pid);
	if(!this->usbDev) {
		cerr << "SipeedLA: Failed to open USB Device " << std::hex << vid << ":" << std::hex << pid << "\n";
		cerr << "Does your user have permissions to access the usb device?\n";
		libusb_exit(this->usbCtx);
		this->usbCtx = nullptr;
		return;
	}

	libusb_set_auto_detach_kernel_driver(this->usbDev, 1);
	if(libusb_claim_interface(this->usbDev, 0) != 0) {
		cerr << "SipeedLA: Failed to claim interface 0\n";
		libusb_close(this->usbDev);
		this->usbDev = nullptr;
		libusb_exit(this->usbCtx);
		this->usbCtx = nullptr;
		//return;
	}
	cout << "SipeedLA: Connected to LA\n";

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
	if(this->usbDev) {
		libusb_release_interface(this->usbDev, 0);
		libusb_close(this->usbDev);
	}
	if(this->usbCtx) {
		libusb_exit(this->usbCtx);
	}
}

string SipeedLA::GetDriverNameInternal() 
{
	return "sipeed_la";
}

void SipeedLA::Start()
{
	this->m_running = true;
}
void SipeedLA::Stop()
{
	this->m_running = false;
}
bool SipeedLA::IsTriggerArmed()
{
	return this->m_running;
}
Oscilloscope::TriggerMode SipeedLA::PollTrigger()
{
	return this->m_running ? TRIGGER_MODE_TRIGGERED : TRIGGER_MODE_STOP;
}

bool SipeedLA::AcquireData()
{
	if(this->usbDev == nullptr) {
		return false;
	}
	uint8_t nChannels = static_cast<uint8_t>(this->getChannelsUsed());
	if(nChannels != 2 && nChannels != 4 && nChannels != 8) {
		cerr << "Sipeed Error: Invalid nChannels given other than 2, 4 or 8. Abort.\n";
		return false;
	}
	if(this->m_sampleRateMhz > 160) {
		cerr << "Sipeed Error: Invalid MHz samplerate of over 160MHz given. Abort\n";
		return false;
	}
	uint16_t mhz = static_cast<uint16_t>(this->m_sampleRateMhz);

	ChannelsDownloadStarted();

	// Drain once before to prevent stale data
	std::vector<uint8_t> junk(64 * 1024);
	for(int i=0; i<32; i++) {
		int n = 0;
		libusb_bulk_transfer(this->usbDev, 0x81, junk.data(), junk.size(), &n, 50);
		if(n == 0)
			break;
		if(i == 32) {
			cerr << "SipeedLA: Failed to drain stream in 32 bulk transfers\n";
		}
	}
	// Clean state
	libusb_clear_halt(this->usbDev, 0x81);

	// Incase we only use 4 or 2 channels we have 2x or 4x the number of samples per buffer
	size_t nch = getChannelsUsed();
	uint64_t mult = nch == 4 ? 2 : nch == 2 ? 4 : 1;
	std::vector<uint8_t> buf(this->m_sampleDepth / mult);

	uint8_t cmd[4] = {static_cast<uint8_t>(mhz), static_cast<uint8_t>(mhz >> 8), nChannels, 0};
	if(libusb_control_transfer(this->usbDev,
				static_cast<int>(LIBUSB_REQUEST_TYPE_VENDOR) | static_cast<int>(LIBUSB_ENDPOINT_OUT), 0xB1, 0, 0, cmd, 4, 500) != 4) {
		cerr << "Sipeed failed to send ctrl data\n";
		return false;
	}

	int gotBytes;
	int rc = libusb_bulk_transfer(this->usbDev, 0x81, buf.data(), buf.size(), &gotBytes, 1000);
	if(rc != 0) {
		cerr << "Sipeed Error: Read got rc=" << rc << "\n";
		return false;
	}

	// Drain Stream
	for(int i=0; i<32; i++) {
		int n = 0;
		libusb_bulk_transfer(this->usbDev, 0x81, junk.data(), junk.size(), &n, 50);
		if(n == 0)
			break;
		if(i == 32) {
			cerr << "SipeedLA: Failed to drain stream in 32 bulk transfers\n";
		}
	}

	SequenceSet s;
	for(int ch=0; ch<nChannels; ch++) {
		if(!this->IsChannelEnabled(ch))
			continue;
		auto cap = new UniformDigitalWaveform;
		cap->m_timescale = FS_PER_SECOND / (mhz * 1000000LL);
		cap->m_triggerPhase = 0;
		cap->m_startTimestamp = time(nullptr);
		cap->m_startFemtoseconds = 0;
		cap->PrepareForCpuAccess();
		cap->Reserve(gotBytes);
		cap->m_samples.reserve(gotBytes * (8 / nChannels));

		// Read data
		for(int i=0; i<gotBytes; i++) {
			const uint8_t b = buf[i];
			if(nChannels == 8) {
				cap->m_samples.push_back((b & (1 << ch)) != 0);
			} else if (nChannels == 4) {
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

	this->m_running = false;
	return true;
}

bool SipeedLA::IsChannelEnabled(size_t ch)
{
	return this->m_channelsEnabled.test(ch);
}

void SipeedLA::EnableChannel(size_t ch)
{
	size_t nChanBefore = this->getChannelsUsed();
	this->m_channelsEnabled.set(ch);
	size_t nChanAfter = this->getChannelsUsed();
	// Incase we have increased the number of channels, that it decreases the samplerate we need to clip our current value
	if(nChanBefore != nChanAfter) {
		this->SetSampleRate(this->GetSampleRatesNonInterleaved().back());
		this->SetSampleDepth(this->GetSampleDepthsNonInterleaved().back());
	}
}

void SipeedLA::DisableChannel(size_t ch)
{
	this->m_channelsEnabled.reset(ch);
}

size_t SipeedLA::getChannelsUsed()
{
	if(this->m_channelsEnabled.to_ulong() >= 0x10)
		return 8;
	if(this->m_channelsEnabled.to_ulong() >= 4)
		return 4;
	return 2;
}

/*
 * Maximum bandwidth for Combo8 is 320MS.
 * Therefore
 * 2Ch => 160
 * 4CH => 80
 * 8CH => 40
*/

#define KHZ(x) (1000 * x)
#define MHZ(x) (1000 * KHZ(x))
std::vector<uint64_t> SipeedLA::GetSampleRatesNonInterleaved()
{
	size_t nChannels = this->getChannelsUsed();
	// Values taken for Sipeeds driver.
	// XXX: Validate wether arbitrary values are also valid
	std::vector<uint64_t> rates;
	rates.push_back(MHZ(1));
	rates.push_back(MHZ(2));
	rates.push_back(MHZ(4));
	rates.push_back(MHZ(5));
	rates.push_back(MHZ(8));
	rates.push_back(MHZ(10));
	rates.push_back(MHZ(16));
	rates.push_back(MHZ(20));
	rates.push_back(MHZ(32));
	rates.push_back(MHZ(40));
	if(nChannels < 8) {
		rates.push_back(MHZ(80));
		if(nChannels < 4) {
			rates.push_back(MHZ(160));
		}
	}
	return rates;
}

std::vector<uint64_t> SipeedLA::GetSampleDepthsNonInterleaved()
{
	// Incase we only use 4 or 2 channels we have 2x or 4x the number of samples per buffer
	size_t nch = getChannelsUsed();
	uint64_t mult = nch == 4 ? 2 : nch == 2 ? 4 : 1;

	std::vector<uint64_t> depths = {bufSize * mult};
	// max is 8M
	for(int i=0; i<8; i++) {
		depths.push_back(depths.back() * 2);
	}
	return depths;
}

uint64_t SipeedLA::GetSampleRate()
{
	return MHZ(this->m_sampleRateMhz);
}

void SipeedLA::SetSampleRate(uint64_t hertz)
{
	uint64_t mhz = hertz / MHZ(1);
	this->m_sampleRateMhz = mhz;
}
