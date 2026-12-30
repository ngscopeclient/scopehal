/***********************************************************************************************************************
*                                                                                                                      *
* libscopeprotocols                                                                                                    *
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
	@author Andrew D. Zonenberg
	@brief Declaration of DisplayPortMainLinkDecoder
 */
#ifndef DisplayPortMainLinkDecoder_h
#define DisplayPortMainLinkDecoder_h

#include "PacketDecoder.h"

//needed for VideoScanlinePacket until we move it elsewhere
#include "DVIDecoder.h"

class DPMainLinkDataSymbol
{
public:

	enum SymbolType
	{
		TYPE_SCRAMBLER_DESYNC,
		TYPE_FILL,
		TYPE_FRAME_DESYNC,
		TYPE_ERROR,
		TYPE_BS,
		TYPE_SR,
		TYPE_PIXEL_DATA
	};

	DPMainLinkDataSymbol(SymbolType t=DPMainLinkDataSymbol::TYPE_ERROR, uint32_t data=0)
	 : m_type(t)
	 , m_data(data)
	{}

	SymbolType m_type;
	uint32_t m_data;

	bool operator== (const DPMainLinkDataSymbol& s) const
	{
		return (m_type == s.m_type) && (m_data == s.m_data);
	}
};

class DPMainLinkWaveform : public SparseWaveform<DPMainLinkDataSymbol>
{
public:
	DPMainLinkWaveform () : SparseWaveform<DPMainLinkDataSymbol>() {};
	virtual std::string GetText(size_t) override;
	virtual std::string GetColor(size_t) override;
};

class DisplayPortMainLinkDecoder : public PacketDecoder
{
public:
	DisplayPortMainLinkDecoder(const std::string& color);

	virtual void Refresh(vk::raii::CommandBuffer& cmdBuf, std::shared_ptr<QueueHandle> queue) override;

	static std::string GetProtocolName();
	virtual bool GetShowImageColumn() override;
	virtual const std::vector<std::string>& GetHeaders() override
	{ return m_myHeaders; }

	PROTOCOL_DECODER_INITPROC(DisplayPortMainLinkDecoder)

protected:
	uint8_t RunScrambler(uint16_t& state);
	bool RunScramblerSingle(uint16_t& state);
private:
	std::vector<std::string> m_myHeaders = {"Pixels"};
};

#endif
