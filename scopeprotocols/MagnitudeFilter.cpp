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
#include "MagnitudeFilter.h"

using namespace std;

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Construction / destruction

MagnitudeFilter::MagnitudeFilter(const string& color)
	: Filter(color, CAT_RF)
	, m_computePipeline("shaders/Magnitude.spv", 3, sizeof(uint32_t))
{
	AddStream(Unit(Unit::UNIT_VOLTS), "data", Stream::STREAM_TYPE_ANALOG);
	CreateInput<InputConstraintStreamTypes>(
		"I",
		initializer_list<Stream::StreamType>
		{
			Stream::STREAM_TYPE_ANALOG,
			Stream::STREAM_TYPE_ANALOG_SCALAR
		});
	CreateInput<InputConstraintStreamTypes>(
		"Q",
		initializer_list<Stream::StreamType>
		{
			Stream::STREAM_TYPE_ANALOG,
			Stream::STREAM_TYPE_ANALOG_SCALAR
		});
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Accessors

string MagnitudeFilter::GetProtocolName()
{
	return "Vector Magnitude";
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Actual decoder logic

void MagnitudeFilter::Refresh(
	[[maybe_unused]] vk::raii::CommandBuffer& cmdBuf,
	[[maybe_unused]] shared_ptr<QueueHandle> queue)
{
	#ifdef HAVE_NVTX
		nvtx3::scoped_range nrange("MagnitudeFilter::Refresh");
	#endif

	ClearMessages();

	//Make sure we've got valid inputs
	auto a = GetInputWaveform(0);
	auto b = GetInputWaveform(1);
	auto ua = dynamic_cast<UniformAnalogWaveform*>(a);
	auto ub = dynamic_cast<UniformAnalogWaveform*>(b);
	auto sa = dynamic_cast<SparseAnalogWaveform*>(a);
	auto sb = dynamic_cast<SparseAnalogWaveform*>(b);

	
	bool veca = GetInput(0).GetType() == Stream::STREAM_TYPE_ANALOG;
	bool vecb = GetInput(1).GetType() == Stream::STREAM_TYPE_ANALOG;


	if(!veca && !vecb)
	{
		// Process scalar maths
		m_streams[0].m_stype = Stream::STREAM_TYPE_ANALOG_SCALAR;
		SetData(nullptr, 0);
			//Set up units and complain if they're inconsistent
		SetYAxisUnits(m_inputs[0]->GetYAxisUnits(), 0);
		m_xAxisUnit = m_inputs[0]->GetXAxisUnits();
		if( (m_xAxisUnit != m_inputs[1]->GetXAxisUnits()) ||
			(m_inputs[0]->GetYAxisUnits() != m_inputs[1]->GetYAxisUnits()) )
		{
			AddErrorMessage("Inconsistent units", "The inputs have different X or Y axis units");
			SetData(nullptr, 0);
			return;
		}

		//Add value
		m_streams[0].m_value = sqrt(pow(GetInput(0).GetScalarValue(),2) + pow(GetInput(1).GetScalarValue(),2));
		return;

	}
	else if(veca ^ vecb)
	{

		if(veca && !GetInput(0))
		{
			// No signal on A
			AddErrorMessage("Missing inputs", string("No signal input connected to ") + m_inputs[0]->m_name );
		}
		else if(vecb && !GetInput(1))
		{
			// No signal on B
			AddErrorMessage("Missing inputs", string("No signal input connected to ") + m_inputs[1]->m_name );
		}
		else
		{
			// One scalar and one vector input.
			AddErrorMessage(
				"Inconsistent input types",
				"Both inputs must be sparse analog, uniform analog, or analog scalars. mixing is not possible");
			return;
		}


	}

	// Otherwise, process as two vectors (GPU)

	
	if(!VerifyAllInputsOK())
	{
		//Make sure we have valid inputs
		for(int i=0; i<2; i++)
		{
			if(!GetInput(i))
				AddErrorMessage("Missing inputs", string("No signal input connected to ") + m_inputs[i]->m_name );
			else
			{
				auto w = GetInputWaveform(i);
				if(!w)
					AddErrorMessage("Missing inputs", string("No waveform available at input ") + m_inputs[i]->m_name );
			}
		}
		return;
	}

	

	//Make sure inputs are the same type
	if(ua && ub)
	{}
	else if(sa && sb)
	{}
	else
	{
		AddErrorMessage(
			"Inconsistent input types",
			"Both inputs must be sparse analog, uniform analog, or analog scalars. mixing is not possible");
		return;
	}

	//Get input size, can only work on overlapping region
	uint32_t len = min(a->size(), b->size());

	//Copy Y axis units from input
	SetYAxisUnits(m_inputs[0]->GetYAxisUnits(), 0);

	cmdBuf.begin({});

	//Uniform path: set up output and bind buffers
	if(ua && ub)
	{
		auto cap = SetupEmptyUniformAnalogOutputWaveform(a, 0);
		cap->Resize(len);

		m_computePipeline.BindBufferNonblocking(0, ua->m_samples, cmdBuf);
		m_computePipeline.BindBufferNonblocking(1, ub->m_samples, cmdBuf);
		m_computePipeline.BindBufferNonblocking(2, cap->m_samples, cmdBuf, true);

		cap->MarkModifiedFromGpu();
	}

	//Sparse path: set up output and bind buffers
	else //if(sa && sb)
	{
		auto cap = SetupSparseOutputWaveform(sa, 0, 0, 0);
		cap->Resize(len);

		m_computePipeline.BindBufferNonblocking(0, sa->m_samples, cmdBuf);
		m_computePipeline.BindBufferNonblocking(1, sb->m_samples, cmdBuf);
		m_computePipeline.BindBufferNonblocking(2, cap->m_samples, cmdBuf, true);

		cap->MarkModifiedFromGpu();
	}

	//Shader dispatch is the same either way
	const uint32_t compute_block_count = GetComputeBlockCount(len, 64);
	m_computePipeline.Dispatch(cmdBuf, len,
		min(compute_block_count, 32768u),
		compute_block_count / 32768 + 1);

	cmdBuf.end();
	queue->SubmitAndBlock(cmdBuf);
}
