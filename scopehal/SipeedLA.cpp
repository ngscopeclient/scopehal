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
	cout << "Got transport: " << transport->GetConnectionString() << "\n";
	auto conStr = transport->GetConnectionString();
	auto colon = conStr.find(":");
	if(colon == string::npos) {
		cerr << "Invalid transport connection (VID:PID)\n";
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
	}
	cout << "Connected to LA\n";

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
	ChannelsDownloadStarted();
	std::vector<uint8_t> buf(64*1024);
	const uint16_t mhz = 20;
	uint8_t cmd[4] = {static_cast<uint8_t>(mhz), static_cast<uint8_t>(mhz >> 8), 8, 0};
	if(libusb_control_transfer(this->usbDev,
				LIBUSB_REQUEST_TYPE_VENDOR | LIBUSB_ENDPOINT_OUT, 0xB1, 0, 0, cmd, 4, 500) != 4) {
		cerr << "Sipeed failed to send ctrl data\n";
		return false;
	}

	int gotBytes;
	int rc = libusb_bulk_transfer(this->usbDev, 0x81, buf.data(), buf.size(), &gotBytes, 1000);
	if(rc != 0) {
		cerr << "Sipeed Error: Read got rc=" << rc << "\n";
		return false;
	}
	cout << "TODO: drain stream\n";

	m_pendingWaveformsMutex.lock();
	SequenceSet s;
	for(int ch=0; ch<8; ch++) {
		auto cap = new UniformDigitalWaveform;
		cap->m_timescale = FS_PER_SECOND / (mhz * 1000000LL);
		cap->m_triggerPhase = 0;
		cap->m_startTimestamp = time(nullptr);
		cap->m_startFemtoseconds = 0;
		cap->PrepareForCpuAccess();
		cap->Resize(gotBytes);

		for(int i = 0; i < gotBytes; i++)
			cap->m_samples[i] = (buf[i] >> ch) & 1;
		cap->MarkModifiedFromCpu();
		s[GetOscilloscopeChannel(ch)] = cap;
	}
	this->m_pendingWaveforms.push_back(s);
	m_pendingWaveformsMutex.unlock();
	ChannelsDownloadFinished();

	this->m_running = false;
	return true;
}
