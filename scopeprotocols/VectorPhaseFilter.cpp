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
#include "VectorPhaseFilter.h"

using namespace std;

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Construction / destruction

VectorPhaseFilter::VectorPhaseFilter(const string& color)
	: Filter(color, CAT_RF)
	, m_computePipeline("shaders/VectorPhase.spv", 3, sizeof(VectorPhaseConstants))
{
	AddStream(Unit(Unit::UNIT_DEGREES), "data", Stream::STREAM_TYPE_ANALOG);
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

string VectorPhaseFilter::GetProtocolName()
{
	return "Vector Phase";
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Actual decoder logic

void VectorPhaseFilter::Refresh(vk::raii::CommandBuffer& cmdBuf, shared_ptr<QueueHandle> queue)
{
	#ifdef HAVE_NVTX
		nvtx3::scoped_range nrange("VectorPhaseFilter::Refresh");
	#endif

	
	ClearMessages();

	//Calculate scaling factor for radians to degrees
	VectorPhaseConstants cfg;
	
	cfg.scale = 180 / M_PI;


	// Scalar processing
	bool veca = GetInput(0).GetType() == Stream::STREAM_TYPE_ANALOG;
	bool vecb = GetInput(1).GetType() == Stream::STREAM_TYPE_ANALOG;

	if(!veca && !vecb)
	{
		// Process scalar maths
		m_streams[0].m_stype = Stream::STREAM_TYPE_ANALOG_SCALAR;
		SetData(nullptr, 0);
		
		//Add value
		m_streams[0].m_value = atan2(GetInput(0).GetScalarValue(),GetInput(1).GetScalarValue())*cfg.scale;
		return;

	}
	else if(veca ^ vecb)
	{
		// One vector and one scalar
		// Or one scalar and one not connected.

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
				"Both inputs must be uniform analog or analog scalars. mixing is not possible");
			SetData(nullptr, 0);
			return;
		}


	}

	// Vector processing
	//Make sure we've got valid inputs
	if(!VerifyAllInputsOKAndUniformAnalog())
	{
		for(int i=0; i<2; i++)
		{
			if(!GetInput(i))
				AddErrorMessage("Missing inputs", string("No signal input connected to ") + m_inputs[i]->m_name );
			else
			{
				auto w = GetInputWaveform(i);
				if(!w)
					AddErrorMessage("Missing inputs", string("No waveform available at input ") + m_inputs[i]->m_name );
				else if(!dynamic_cast<UniformAnalogWaveform*>(w))
					AddErrorMessage("Invalid input", string("Expected uniform analog waveform at input ") + m_inputs[i]->m_name );
			}
		}

		SetData(nullptr, 0);
		return;
	}

	m_streams[0].m_stype = Stream::STREAM_TYPE_ANALOG;

	auto din_i = dynamic_cast<UniformAnalogWaveform*>(GetInputWaveform(0));
	auto din_q = dynamic_cast<UniformAnalogWaveform*>(GetInputWaveform(1));
	size_t len = min(din_i->size(), din_q->size());

	auto dout = SetupEmptyUniformAnalogOutputWaveform(din_i, 0);
	dout->Resize(len);
	
	cfg.len = len;

	cmdBuf.begin({});

	m_computePipeline.BindBufferNonblocking(0, din_i->m_samples, cmdBuf);
	m_computePipeline.BindBufferNonblocking(1, din_q->m_samples, cmdBuf);
	m_computePipeline.BindBufferNonblocking(2, dout->m_samples, cmdBuf, true);
	const uint32_t compute_block_count = GetComputeBlockCount(len, 64);
	m_computePipeline.Dispatch(cmdBuf, cfg,
		min(compute_block_count, 32768u),
		compute_block_count / 32768 + 1);

	cmdBuf.end();
	queue->SubmitAndBlock(cmdBuf);

	dout->m_samples.MarkModifiedFromGpu();
}
