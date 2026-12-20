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

#include "../scopehal/scopehal.h"
#include "DivideFilter.h"

using namespace std;

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Construction / destruction

DivideFilter::DivideFilter(const string& color)
	: Filter(color, CAT_MATH)
	, m_format(m_parameters["Output Format"])
{
	AddStream(Unit(Unit::UNIT_VOLTS), "data", Stream::STREAM_TYPE_ANALOG);
	CreateInput<InputConstraintStreamTypes>(
		"a",
		initializer_list<Stream::StreamType>
		{
			Stream::STREAM_TYPE_ANALOG,
			Stream::STREAM_TYPE_ANALOG_SCALAR
		});
	CreateInput<InputConstraintStreamTypes>(
		"b",
		initializer_list<Stream::StreamType>
		{
			Stream::STREAM_TYPE_ANALOG,
			Stream::STREAM_TYPE_ANALOG_SCALAR
		});

	m_format = FilterParameter(FilterParameter::TYPE_ENUM, Unit(Unit::UNIT_COUNTS));
	m_format.AddEnumValue("Ratio", FORMAT_RATIO);
	m_format.AddEnumValue("dB", FORMAT_DB);
	m_format.AddEnumValue("Percent", FORMAT_PERCENT);
	m_format.SetIntVal(FORMAT_RATIO);
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Accessors

string DivideFilter::GetProtocolName()
{
	return "Divide";
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Actual decoder logic

void DivideFilter::Refresh(
	[[maybe_unused]] vk::raii::CommandBuffer& cmdBuf,
	[[maybe_unused]] shared_ptr<QueueHandle> queue)
{
	#ifdef HAVE_NVTX
		nvtx3::scoped_range nrange("DivideFilter::Refresh");
	#endif
	ClearMessages();

	bool veca = GetInput(0).GetType() == Stream::STREAM_TYPE_ANALOG;
	bool vecb = GetInput(1).GetType() == Stream::STREAM_TYPE_ANALOG;

	if(veca && vecb)
		DoRefreshVectorVector();
	else if(!veca && !vecb)
		DoRefreshScalarScalar();
	else if(veca)
		RefreshScalarVector(1, 0);
	else
		RefreshScalarVector(0, 1);
}

void DivideFilter::DoRefreshScalarScalar()
{
	m_streams[0].m_stype = Stream::STREAM_TYPE_ANALOG_SCALAR;
	SetData(nullptr, 0);

	//Get input values
	float fa = GetInput(0).GetScalarValue();
	float fb = GetInput(1).GetScalarValue();

	//If either unit is logarithmic, convert back to linear space
	if(GetInput(0).GetYAxisUnits() == Unit::UNIT_DBM)
		fa = pow(10, fa / 20);
	if(GetInput(1).GetYAxisUnits() == Unit::UNIT_DBM)
		fb = pow(10, fb / 20);

	//Different output formats possible besides just a direct division
	switch(m_format.GetEnumVal<OutputFormat>())
	{
		case FORMAT_RATIO:
			SetYAxisUnits(GetInput(0).GetYAxisUnits() / GetInput(1).GetYAxisUnits(), 0);
			m_streams[0].m_value = fa / fb;
			break;

		case FORMAT_PERCENT:
			SetYAxisUnits(Unit(Unit::UNIT_PERCENT), 0);
			m_streams[0].m_value = fa / fb;
			break;

		case FORMAT_DB:
			SetYAxisUnits(Unit(Unit::UNIT_DB), 0);
			m_streams[0].m_value = 20 * log10(fa / fb);
			break;

		default:
			break;
	}
}

void DivideFilter::RefreshScalarVector(size_t iScalar, size_t iVector)
{
	m_streams[0].m_stype = Stream::STREAM_TYPE_ANALOG;

	float scale = GetInput(iScalar).GetScalarValue();
	auto din = GetInputWaveform(iVector);
	if(!din)
	{
		AddErrorMessage("Missing inputs", "No waveform available at input");

		SetData(nullptr, 0);
		return;
	}
	din->PrepareForCpuAccess();
	auto len = din->size();

	auto sparse = dynamic_cast<SparseAnalogWaveform*>(din);
	auto uniform = dynamic_cast<UniformAnalogWaveform*>(din);

	//TODO: support different output formats

	//Copy units
	SetXAxisUnits(GetInput(iVector).GetXAxisUnits());
	SetYAxisUnits(GetInput(0).GetYAxisUnits() / GetInput(1).GetYAxisUnits(), 0);

	if(sparse)
	{
		//Set up the output waveform
		auto cap = SetupSparseOutputWaveform(sparse, 0, 0, 0);
		cap->Resize(len);
		cap->PrepareForCpuAccess();

		float* fin = (float*)__builtin_assume_aligned(sparse->m_samples.GetCpuPointer(), 16);
		float* fdst = (float*)__builtin_assume_aligned(cap->m_samples.GetCpuPointer(), 16);
		if(iVector == 0)
		{
			for(size_t i=0; i<len; i++)
				fdst[i] = fin[i] / scale;
		}
		else
		{
			for(size_t i=0; i<len; i++)
				fdst[i] = scale / fin[i];
		}

		cap->MarkModifiedFromCpu();
	}
	else
	{
		//Set up the output waveform
		auto cap = SetupEmptyUniformAnalogOutputWaveform(uniform, 0);
		cap->Resize(len);
		cap->PrepareForCpuAccess();

		float* fin = (float*)__builtin_assume_aligned(uniform->m_samples.GetCpuPointer(), 16);
		float* fdst = (float*)__builtin_assume_aligned(cap->m_samples.GetCpuPointer(), 16);
		if(iVector == 0)
		{
			for(size_t i=0; i<len; i++)
				fdst[i] = fin[i] / scale;
		}
		else
		{
			for(size_t i=0; i<len; i++)
				fdst[i] = scale / fin[i];
		}

		cap->MarkModifiedFromCpu();
	}
}

void DivideFilter::DoRefreshVectorVector()
{
	//Output units track the input (even if we don't have a valid second input)
	if(GetInput(0))
	{
		SetXAxisUnits(GetInput(0).GetXAxisUnits());
		SetYAxisUnits(GetInput(0).GetYAxisUnits() / GetInput(1).GetYAxisUnits(), 0);
	}

	//Make sure we've got valid inputs
	if(!VerifyAllInputsOK())
	{
		for(int i=0; i<2; i++)
		{
			if(!GetInput(i))
				AddErrorMessage("Missing inputs", string("No signal input connected to ") + m_inputs[i]->m_name );
			else if(!GetInputWaveform(i))
				AddErrorMessage("Missing inputs", string("No waveform available at input ") + m_inputs[i]->m_name );
		}

		SetData(nullptr, 0);
		return;
	}

	//Get the input data
	auto a = GetInputWaveform(0);
	auto b = GetInputWaveform(1);
	if(!a || !b)
	{
		if(!a)
			AddErrorMessage("Missing inputs", string("No waveform available at input ") + m_inputs[0]->m_name );
		if(!b)
			AddErrorMessage("Missing inputs", string("No waveform available at input ") + m_inputs[1]->m_name );

		SetData(nullptr, 0);
		return;
	}
	auto len = min(a->size(), b->size());

	//If the timebases are inconsistent, warn
	if(a->m_timescale != b->m_timescale)
	{
		AddWarningMessage(
			"Inconsistent timebases",
			"The inputs have different sample rates. This filter performs sample-wise division and will not give the expected result.");
	}

	a->PrepareForCpuAccess();
	b->PrepareForCpuAccess();

	auto sa = dynamic_cast<SparseAnalogWaveform*>(a);
	auto sb = dynamic_cast<SparseAnalogWaveform*>(b);
	auto ua = dynamic_cast<UniformAnalogWaveform*>(a);
	auto ub = dynamic_cast<UniformAnalogWaveform*>(b);

	//Uniform / uniform path
	float* fa = nullptr;
	float* fb = nullptr;
	float* fdst = nullptr;
	if(ua && ub)
	{
		//Set up the output waveform
		auto cap = SetupEmptyUniformAnalogOutputWaveform(ua, 0);
		cap->Resize(len);
		cap->PrepareForCpuAccess();
		cap->MarkModifiedFromCpu();

		fa = (float*)__builtin_assume_aligned(&ua->m_samples[0], 16);
		fb = (float*)__builtin_assume_aligned(&ub->m_samples[0], 16);
		fdst = (float*)__builtin_assume_aligned(&cap->m_samples[0], 16);
	}

	//Sparse / sparse path
	else if(sa && sb)
	{
		//Set up the output waveform and copy timestamps
		auto cap = SetupSparseOutputWaveform(sa, 0, 0, 0);
		cap->PrepareForCpuAccess();
		cap->MarkModifiedFromCpu();

		fa = (float*)__builtin_assume_aligned(&sa->m_samples[0], 16);
		fb = (float*)__builtin_assume_aligned(&sb->m_samples[0], 16);
		fdst = (float*)__builtin_assume_aligned(&cap->m_samples[0], 16);
	}

	else
	{
		AddErrorMessage("Invalid waveform types", "Mixed sparse and uniform inputs not supported");
		SetData(nullptr, 0);
		return;
	}

	//If either unit is logarithmic, convert back to linear space
	bool aIsLog = (GetInput(0).GetYAxisUnits() == Unit::UNIT_DBM);
	bool bIsLog = (GetInput(1).GetYAxisUnits() == Unit::UNIT_DBM);

	//Do the actual filter operation
	size_t i=0;
	switch(m_format.GetEnumVal<OutputFormat>())
	{
		case FORMAT_RATIO:
			SetYAxisUnits(GetInput(0).GetYAxisUnits() / GetInput(1).GetYAxisUnits(), 0);
			for(; i<len; i++)
				fdst[i] = fa[i] / fb[i];
			break;

		case FORMAT_PERCENT:
			SetYAxisUnits(Unit(Unit::UNIT_PERCENT), 0);
			for(; i<len; i++)
				fdst[i] = fa[i] / fb[i];
			break;

		case FORMAT_DB:
			SetYAxisUnits(Unit(Unit::UNIT_DB), 0);

			//If both are logarithmic, subtract
			if(aIsLog && bIsLog)
			{
				for(i=0; i<len; i++)
					fdst[i] = fa[i] - fb[i];
			}

			else
			{
				//TODO: handle one log and other not
				//fa = pow(10, fa / 20);
				//fb = pow(10, fb / 20);

				//If neither are log, divide
				for(i=0; i<len; i++)
					fdst[i] = 20 * log10(fa[i] / fb[i]);
			}

			break;

		default:
			break;

	}
}
