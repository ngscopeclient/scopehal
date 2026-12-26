/***********************************************************************************************************************
*                                                                                                                      *
* libscopehal                                                                                                          *
*                                                                                                                      *
* Copyright (c) 2012-2024 Andrew D. Zonenberg and contributors                                                         *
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
	@author Tim Pattinson
	@brief Implementation of LibreVNASignalGenerator
	@ingroup rfgendrivers
 */

#include <charconv>
#include <system_error>

#include "scopehal.h"
#include "LibreVNASignalGenerator.h"

using namespace std;

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Construction / destruction

LibreVNASignalGenerator::LibreVNASignalGenerator(SCPITransport* transport)
	: SCPIDevice(transport),
	SCPIInstrument(transport),
	SCPIRFSignalGenerator()
		
{

	m_channels.push_back(new RFSignalGeneratorChannel(this, "Port 1", "#808080", 0));
	m_channels.push_back(new RFSignalGeneratorChannel(this, "Port 2", "#808080", 0));
	
	m_cachedFrequency = 0;
	m_cachedFrequencyValid = false;
	m_enabledChannel = 0;
	m_enabledChannelValid = false;

	m_cachedLeveldBm = 0;
	m_cachedLevelValid = false;

	m_enabledChannel = 0;
	m_enabledChannelValid = false;


	m_transport->SendCommandQueued("DEV:MODE GEN");

	string reply = m_transport->SendCommandQueuedWithReply("DEV:MODE?");
	if(strcmp(Trim(reply).c_str(),"GEN") !=0 ){
		LogError("LibreVNA not in GEN mode, reply: %s\n",reply.c_str());
	}

	LogDebug("Connected to %s \n",m_transport->SendCommandQueuedWithReply("*IDN?").c_str());
}

LibreVNASignalGenerator::~LibreVNASignalGenerator()
{
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// System info / configuration

string LibreVNASignalGenerator::GetDriverNameInternal()
{
	return "librevna_siggen";
}

unsigned int LibreVNASignalGenerator::GetInstrumentTypes() const
{
	return INST_RF_GEN;
}

uint32_t LibreVNASignalGenerator::GetInstrumentTypesForChannel(size_t i) const
{
	if(i < 2)
		return INST_RF_GEN;
	else
		return 0;
}

// RFSignalGenerator API

bool LibreVNASignalGenerator::GetChannelOutputEnable(int chan) 
{
	if(!m_enabledChannelValid)
	{
		updateActiveChannelFromDevice();
	}

	return chan==m_enabledChannel;
}

void LibreVNASignalGenerator::updateActiveChannelFromDevice()
{
	string reply = Trim(m_transport->SendCommandQueuedWithReply("GEN:PORT?"));
	m_enabledChannelValid = true;
	if(reply == "0")
		m_enabledChannel = -1;
	else if(reply == "1")
		m_enabledChannel = 0;
	else if(reply == "2")
		m_enabledChannel = 1;
	else
	{
		// unexpected
		LogError("Unexpected response to GEN:PORT?: %s\n",reply.c_str());
		m_enabledChannelValid = false;
	}
}

void LibreVNASignalGenerator::SetChannelOutputEnable(int chan, bool on) 
{
	if(on)
	{
		if(chan==0 || chan==1)
		{
			m_transport->SendCommandQueued("GEN:PORT "+to_string(chan+1));
			m_enabledChannel = chan;
		}
		else
		{
			LogError("Channel %d does not exist!\n",chan);
			return;
		}
			
	}else{
		if(chan == m_enabledChannel)
		{
			m_transport->SendCommandQueued("GEN:PORT 0");
			m_enabledChannel = 0;
		}
			
	}
	m_enabledChannelValid = true;
}

float LibreVNASignalGenerator::GetChannelOutputPower(int chan)
{
	if(!m_cachedLevelValid)
		updatePowerFromDevice();

	return m_cachedLevelValid? m_cachedLeveldBm : 0.0;
}

void LibreVNASignalGenerator::SetChannelOutputPower(int chan, float power)
{
	double pow_act = min(max(power,m_minPower),m_maxPower);
	if((chan)==m_enabledChannel)
	{
		char buf[100];

		snprintf(buf,sizeof(buf),"GEN:LVL %.3f",pow_act);
		m_transport->SendCommandQueued(string(buf));

		updatePowerFromDevice();
	}
}

void LibreVNASignalGenerator::updatePowerFromDevice(){
	
	string reply = Trim(m_transport->SendCommandQueuedWithReply("GEN:LVL?"));
	float power;
	if(from_chars(reply.data(),reply.data()+reply.size(),power).ec==errc())
	{
		m_cachedLeveldBm = power;
		m_cachedLevelValid = true;
	}
	else
	{
		m_cachedLevelValid = false;
	}

}

double LibreVNASignalGenerator::GetChannelCenterFrequency(int chan){
	if(chan==m_enabledChannel)
	{
		if(!m_cachedFrequencyValid)
			updateFrequencyFromDevice();
		
		return m_cachedFrequencyValid? m_cachedFrequency : 0.0;

	}
	else
	{
		return 0.0;
	}
}

void LibreVNASignalGenerator::updateFrequencyFromDevice()
{
	string reply = Trim(m_transport->SendCommandQueuedWithReply("GEN:FREQ?"));
	double freq;
	if(from_chars(reply.data(),reply.data()+reply.size(),freq).ec==errc())
	{
		m_cachedFrequency = freq;
		m_cachedFrequencyValid = true;
	}
	else
	{
		m_cachedFrequencyValid = false;
	}
}

void LibreVNASignalGenerator::SetChannelCenterFrequency(int chan,double freq)
{
	double freq_act = min(max(freq,m_minFreq),m_maxFreq);
	if(chan==m_enabledChannel)
	{
		m_transport->SendCommandQueued(string("GEN") + ":FREQ " + to_string(freq_act));

		updateFrequencyFromDevice();
	}
}