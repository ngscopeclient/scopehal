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
	@author Andrew D. Zonenberg
	@brief Declaration of LibreVNASignalGenerator
	@ingroup rfgendrivers
 */

#ifndef LibreVNASignalGenerator_h
#define LibreVNASignalGenerator_h

/**
	@brief Siglent vector signal generators

	Tested on SSG5000X-V series. May also support 3000X but not tested.

	@ingroup rfgendrivers
 */
class LibreVNASignalGenerator
	: public virtual SCPIRFSignalGenerator
{
public:
	LibreVNASignalGenerator(SCPITransport* transport);
	virtual ~LibreVNASignalGenerator();

	//Instrument
	virtual unsigned int GetInstrumentTypes() const override;
	virtual uint32_t GetInstrumentTypesForChannel(size_t i) const override;

	virtual bool AcquireData() override {return true;}

	//RF signal generator base stuff
	virtual bool GetChannelOutputEnable(int chan) override;
	virtual void SetChannelOutputEnable(int chan, bool on) override;
	virtual float GetChannelOutputPower(int chan) override;
	virtual void SetChannelOutputPower(int chan, float power) override;
	virtual double GetChannelCenterFrequency(int chan) override;
	virtual void SetChannelCenterFrequency(int chan, double freq) override;

	//Analog modulation (not available)
	virtual bool IsAnalogModulationAvailable([[maybe_unused]]int chan) override
	{return false;}

	virtual void SetAnalogModulationEnable([[maybe_unused]]int chan, [[maybe_unused]]bool on) override
	{}

	virtual bool GetAnalogModulationEnable([[maybe_unused]]int chan) override
	{return false;}

	virtual void SetAnalogFMEnable([[maybe_unused]]int chan,[[maybe_unused]] bool on) override
	{}

	virtual bool GetAnalogFMEnable([[maybe_unused]]int chan) override
	{return false;}

	inline virtual std::vector<FunctionGenerator::WaveShape> GetAnalogFMWaveShapes() override
	{
		std::vector<FunctionGenerator::WaveShape> ret;
		return ret;
	}

	virtual FunctionGenerator::WaveShape GetAnalogFMWaveShape([[maybe_unused]]int chan) override
	{return FunctionGenerator::SHAPE_SINE;}

	virtual void SetAnalogFMWaveShape([[maybe_unused]]int chan,[[maybe_unused]] FunctionGenerator::WaveShape shape) override
	{}

	virtual void SetAnalogFMDeviation([[maybe_unused]]int chan, [[maybe_unused]]int64_t deviation) override
	{}

	virtual int64_t GetAnalogFMDeviation([[maybe_unused]]int chan) override
	{return 0;}

	virtual void SetAnalogFMFrequency([[maybe_unused]]int chan, [[maybe_unused]] int64_t frequency) override
	{}

	virtual int64_t GetAnalogFMFrequency([[maybe_unused]]int chan) override
	{return 0;}

	virtual bool IsVectorModulationAvailable([[maybe_unused]]int chan) override
	{return false;}

	// Device supports this, but it is not present in SCPI API.
	virtual bool IsSweepAvailable([[maybe_unused]]int chan) override
	{return false;}

public:
	static std::string GetDriverNameInternal();
	VSG_INITPROC(LibreVNASignalGenerator)

private:
	bool m_cachedFrequencyValid;
	double m_cachedFrequency;
	int m_enabledChannel;
	bool m_enabledChannelValid;

	float m_cachedLeveldBm;
	bool m_cachedLevelValid;


	void updateActiveChannelFromDevice();
	void updatePowerFromDevice();
	void updateFrequencyFromDevice();

	const float m_maxPower = 0.0;
	const float m_minPower = -40.0;

	const double m_minFreq =0;
	const double m_maxFreq =6e9;

};

#endif
