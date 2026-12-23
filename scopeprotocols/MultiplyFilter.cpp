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
#include "MultiplyFilter.h"

using namespace std;

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Construction / destruction

MultiplyFilter::MultiplyFilter(const string& color)
	: ArithmeticFilter(color, "Multiply", "a", "b")
	, m_multiplyByConstantPipeline("shaders/MultiplyByConstant.spv", 2, sizeof(MultiplyByConstantConstants))
{
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Accessors

string MultiplyFilter::GetProtocolName()
{
	return "Multiply";
}

///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Actual decoder logic

// TODO: Long term this should be generalized in the Arithmetic Filter
void MultiplyFilter::DoRefreshScalarVector(vk::raii::CommandBuffer& cmdBuf, size_t iScalar, size_t iVector)
{
	m_streams[0].m_stype = Stream::STREAM_TYPE_ANALOG;

	auto din = GetInputWaveform(iVector);
	if(!din)
	{
		AddErrorMessage("Missing input", "One or more inputs are unconnected");
		SetData(nullptr, 0);
		return;
	}

	auto len = din->size();

	auto sparse = dynamic_cast<SparseAnalogWaveform*>(din);
	auto uniform = dynamic_cast<UniformAnalogWaveform*>(din);

	//Copy units
	SetXAxisUnits(GetInput(iVector).GetXAxisUnits());

	SparseAnalogWaveform* scap = nullptr;
	UniformAnalogWaveform* ucap = nullptr;
	if(sparse) {
		//Set up the output waveform
		scap = SetupSparseOutputWaveform(sparse, 0, 0, 0);
	} else {
		//Set up the output waveform
		ucap = SetupEmptyUniformAnalogOutputWaveform(uniform, 0);
		ucap->Resize(len);
	}

	{
		NamedDebugRange debugRange(cmdBuf, "MultiplyFilter");

		//Push constants
		MultiplyByConstantConstants cfg;
		cfg.size = len;
		cfg.scale = GetInput(iScalar).GetScalarValue();

		m_multiplyByConstantPipeline.BindBufferNonblocking(0, sparse ? sparse->m_samples : uniform->m_samples, cmdBuf);
		m_multiplyByConstantPipeline.BindBufferNonblocking(1, scap ? scap->m_samples : ucap->m_samples, cmdBuf, true);
		const uint32_t compute_block_count = GetComputeBlockCount(len, 64);
		m_multiplyByConstantPipeline.Dispatch(cmdBuf, cfg,
			min(compute_block_count, 32768u),
			compute_block_count / 32768 + 1);
	}
	if(scap)
		scap->m_samples.MarkModifiedFromGpu();
	else
		ucap->m_samples.MarkModifiedFromGpu();
}


float MultiplyFilter::DoScalarScalarOp(float a, float b, bool isAngular)
{
	(void) isAngular;
	return a * b;
}

uint32_t MultiplyFilter::GetExecutionCapabilitiesMask()
{
	// for now, only vector-vector is done on gpu
	bool veca = GetInput(0).GetType() == Stream::STREAM_TYPE_ANALOG;
	bool vecb = GetInput(1).GetType() == Stream::STREAM_TYPE_ANALOG;

	if(veca || vecb) {
		return
			static_cast<uint32_t>(ExecutionCapabilities::CommandBufferAppend) |
			static_cast<uint32_t>(ExecutionCapabilities::CommandBufferTailCall) |
			static_cast<uint32_t>(ExecutionCapabilities::VulkanOnly);

	} else {
		// The rest is done on CPU
		return 0;
	}
}
