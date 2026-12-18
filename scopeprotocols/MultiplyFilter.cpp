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
	: Filter(color, CAT_MATH)
	, m_multiplyByConstantPipeline("shaders/MultiplyByConstant.spv", 2, sizeof(MultiplyByConstantConstants))
	, m_multiplyVectorVectorPipeline("shaders/MultiplyVectorVector.spv", 3, sizeof(uint32_t))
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
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Accessors

string MultiplyFilter::GetProtocolName()
{
	return "Multiply";
}

///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Actual decoder logic

void MultiplyFilter::Refresh(vk::raii::CommandBuffer& cmdBuf, shared_ptr<QueueHandle> queue)
{
	#ifdef HAVE_NVTX
		nvtx3::scoped_range nrange("MultiplyFilter::Refresh");
	#endif

	bool veca = GetInput(0).GetType() == Stream::STREAM_TYPE_ANALOG;
	bool vecb = GetInput(1).GetType() == Stream::STREAM_TYPE_ANALOG;

	ClearMessages();

	//Update units
	if(m_inputs[0] && m_inputs[1])
		SetYAxisUnits(m_inputs[0]->GetYAxisUnits() * m_inputs[1]->GetYAxisUnits(), 0);

	if(veca && vecb)
		RefreshVectorVector(cmdBuf, queue);
	else if(!veca && !vecb)
		RefreshScalarScalar();
	else if(veca)
		RefreshScalarVector(cmdBuf, queue, 1, 0);
	else
		RefreshScalarVector(cmdBuf, queue, 0, 1);
}

void MultiplyFilter::RefreshScalarScalar()
{
	m_streams[0].m_stype = Stream::STREAM_TYPE_ANALOG_SCALAR;
	SetData(nullptr, 0);

	//Multiply value
	m_streams[0].m_value = GetInput(0).GetScalarValue() * GetInput(1).GetScalarValue();
}

void MultiplyFilter::RefreshScalarVector(
	vk::raii::CommandBuffer& cmdBuf,
	shared_ptr<QueueHandle> queue,
	size_t iScalar,
	size_t iVector)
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

	//Push constants
	MultiplyByConstantConstants cfg;
	cfg.size = len;
	cfg.scale = GetInput(iScalar).GetScalarValue();

	cmdBuf.begin({});

	SparseAnalogWaveform* scap = nullptr;
	UniformAnalogWaveform* ucap = nullptr;

	if(sparse)
	{
		//Set up the output waveform
		scap = SetupSparseOutputWaveform(sparse, 0, 0, 0);

		m_multiplyByConstantPipeline.BindBufferNonblocking(0, sparse->m_samples, cmdBuf);
		m_multiplyByConstantPipeline.BindBufferNonblocking(1, scap->m_samples, cmdBuf, true);
	}
	else
	{
		//Set up the output waveform
		ucap = SetupEmptyUniformAnalogOutputWaveform(uniform, 0);
		ucap->Resize(len);

		m_multiplyByConstantPipeline.BindBufferNonblocking(0, uniform->m_samples, cmdBuf);
		m_multiplyByConstantPipeline.BindBufferNonblocking(1, ucap->m_samples, cmdBuf, true);
	}

	const uint32_t compute_block_count = GetComputeBlockCount(len, 64);
	m_multiplyByConstantPipeline.Dispatch(cmdBuf, cfg,
		min(compute_block_count, 32768u),
		compute_block_count / 32768 + 1);

	cmdBuf.end();
	queue->SubmitAndBlock(cmdBuf);

	if(scap)
		scap->m_samples.MarkModifiedFromGpu();
	else
		ucap->m_samples.MarkModifiedFromGpu();
}

void MultiplyFilter::RefreshVectorVector(vk::raii::CommandBuffer& cmdBuf, shared_ptr<QueueHandle> queue)
{
	m_streams[0].m_stype = Stream::STREAM_TYPE_ANALOG;

	//Copy units
	SetXAxisUnits(m_inputs[0]->GetXAxisUnits());

	//Make sure we've got valid inputs
	if(!VerifyAllInputsOK())
	{
		SetData(nullptr, 0);
		return;
	}

	//Get the input data
	auto a = GetInputWaveform(0);
	auto b = GetInputWaveform(1);
	auto len = min(a->size(), b->size());

	//If the timebases are inconsistent, warn
	if(a->m_timescale != b->m_timescale)
	{
		AddWarningMessage(
			"Inconsistent timebases",
			"The inputs have different sample rates. This filter performs sample-wise multiplication and will not give the expected result.");
	}

	//Type conversion
	auto sa = dynamic_cast<SparseAnalogWaveform*>(a);
	auto sb = dynamic_cast<SparseAnalogWaveform*>(b);
	auto ua = dynamic_cast<UniformAnalogWaveform*>(a);
	auto ub = dynamic_cast<UniformAnalogWaveform*>(b);

	cmdBuf.begin({});

	SparseAnalogWaveform* scap = nullptr;
	UniformAnalogWaveform* ucap = nullptr;
	if(sa && sb)
	{
		//Set up the output waveform
		scap = SetupSparseOutputWaveform(sa, 0, 0, 0);

		m_multiplyVectorVectorPipeline.BindBufferNonblocking(0, sa->m_samples, cmdBuf);
		m_multiplyVectorVectorPipeline.BindBufferNonblocking(1, sb->m_samples, cmdBuf);
		m_multiplyVectorVectorPipeline.BindBufferNonblocking(2, scap->m_samples, cmdBuf, true);
	}
	else if(ua && ub)
	{
		//Set up the output waveform
		ucap = SetupEmptyUniformAnalogOutputWaveform(ua, 0);
		ucap->Resize(len);

		m_multiplyVectorVectorPipeline.BindBufferNonblocking(0, ua->m_samples, cmdBuf);
		m_multiplyVectorVectorPipeline.BindBufferNonblocking(1, ub->m_samples, cmdBuf);
		m_multiplyVectorVectorPipeline.BindBufferNonblocking(2, ucap->m_samples, cmdBuf, true);
	}
	else
	{
		cmdBuf.end();

		AddErrorMessage("Invalid input configuration", "Inputs must be both sparse or both uniform, mixing is not allowed");
		SetData(nullptr, 0);
		return;
	}

	const uint32_t compute_block_count = GetComputeBlockCount(len, 64);
	m_multiplyVectorVectorPipeline.Dispatch(cmdBuf, (uint32_t)len,
		min(compute_block_count, 32768u),
		compute_block_count / 32768 + 1);

	cmdBuf.end();
	queue->SubmitAndBlock(cmdBuf);

	if(scap)
		scap->m_samples.MarkModifiedFromGpu();
	else
		ucap->m_samples.MarkModifiedFromGpu();
}
