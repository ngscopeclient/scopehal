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
#include "ArithmeticFilter.h"

using namespace std;

ArithmeticFilter::ArithmeticFilter(
	const string& color, const string& opName, const string& lblInA, const string& lblInB)
	: Filter(color, CAT_MATH)
	, m_computePipelineVectorVector("shaders/" + opName + "VectorVector.spv", 3, sizeof(ArithmeticFilterConstants))
	, m_computePipelineScalarVector("shaders/" + opName + "ScalarVector.spv", 2, sizeof(ArithmeticScalarVectorConstants))
{
	AddStream(Unit(Unit::UNIT_VOLTS), "data", Stream::STREAM_TYPE_ANALOG);
	CreateInput<InputConstraintStreamTypes>(
		lblInA,
		initializer_list<Stream::StreamType>
		{
			Stream::STREAM_TYPE_ANALOG,
			Stream::STREAM_TYPE_ANALOG_SCALAR
		});
	CreateInput<InputConstraintStreamTypes>(
		lblInB,
		initializer_list<Stream::StreamType>
		{
			Stream::STREAM_TYPE_ANALOG,
			Stream::STREAM_TYPE_ANALOG_SCALAR
		});
}

ArithmeticFilter::~ArithmeticFilter()
{
}

uint32_t ArithmeticFilter::GetExecutionCapabilitiesMask()
{
	// for now, only vector-vector is done on gpu
	bool veca = GetInput(0).GetType() == Stream::STREAM_TYPE_ANALOG;
	bool vecb = GetInput(1).GetType() == Stream::STREAM_TYPE_ANALOG;

	// Also modulo arithmetic is not done in shader, therefore no gpu acceleration for degree
	if(HasAngularImplementation() && GetYAxisUnits(0) == Unit::UNIT_DEGREES)
		return 0;

	if(veca || vecb)
	{
		return
			static_cast<uint32_t>(ExecutionCapabilities::CommandBufferAppend) |
			static_cast<uint32_t>(ExecutionCapabilities::CommandBufferTailCall) |
			static_cast<uint32_t>(ExecutionCapabilities::VulkanOnly);
	}
	else
	{
		// scalar-scalar is done on CPU
		return 0;
	}
}

void ArithmeticFilter::Refresh(vk::raii::CommandBuffer& cmdBuf, [[maybe_unused]] shared_ptr<QueueHandle> queue)
{
#ifdef HAVE_NVTX
	nvtx3::scoped_range range("SubtractFilter::Refresh");
#endif
	ClearMessages();

	// Already set units as early as possible, so that we can spawn in our parent signals plot
	if(GetInput(0))
	{
		m_xAxisUnit = m_inputs[0]->GetXAxisUnits();
		SetYAxisUnits(m_inputs[0]->GetYAxisUnits(), 0);
	}

	bool vecA = GetInput(0).GetType() == Stream::STREAM_TYPE_ANALOG;
	bool vecB = GetInput(1).GetType() == Stream::STREAM_TYPE_ANALOG;
	bool scalA = GetInput(0).GetType() == Stream::STREAM_TYPE_ANALOG_SCALAR;
	bool scalB = GetInput(1).GetType() == Stream::STREAM_TYPE_ANALOG_SCALAR;

	// Ensure, that both inputs are either vector or scalar
	if(!(vecA || scalA) || !(vecB || scalB))
	{
		AddErrorMessage("Missing input", "One or both inputs are unconnected or invalid");
		SetData(nullptr, 0);
		m_streams[0].m_stype = Stream::STREAM_TYPE_UNDEFINED;
		return;
	}

	// Warn on inequal Y-axis values
	if(m_inputs[0]->GetYAxisUnits() != m_inputs[1]->GetYAxisUnits())
	{
		AddWarningMessage("Differing Y-Axis units", "Inputs have different Y-Axis units. This might be unwanted");
	}

	if(vecA && vecB)
		this->DoRefreshVectorVector(cmdBuf);
	else if(scalA && scalB)
		this->DoRefreshScalarScalar();
	else if(vecA)
		this->DoRefreshScalarVector(cmdBuf, 1, 0);
	else /* vecB */
		this->DoRefreshScalarVector(cmdBuf, 0, 1);
}

void ArithmeticFilter::DoRefreshScalarScalar()
{
	this->m_streams[0].m_stype = Stream::STREAM_TYPE_ANALOG_SCALAR;
	SetData(nullptr, 0);
	this->m_streams[0].m_value = this->DoScalarScalarOp(
		GetInput(0).GetScalarValue(), GetInput(1).GetScalarValue(), GetYAxisUnits(0), GetYAxisUnits(1));
}

void ArithmeticFilter::DoRefreshScalarVector(vk::raii::CommandBuffer& cmdBuf, size_t iScalar, size_t iVector)
{
	this->m_streams[0].m_stype = Stream::STREAM_TYPE_ANALOG;

	float scale = GetInput(iScalar).GetScalarValue();
	auto din = GetInputWaveform(iVector);

	if(din == nullptr)
	{
		AddErrorMessage("Missing input", "One or both inputs are unconnected or invalid");
		SetData(nullptr, 0);
		m_streams[0].m_stype = Stream::STREAM_TYPE_UNDEFINED;
		return;
	}
	auto len = din->size();

	auto sparse = dynamic_cast<SparseAnalogWaveform*>(din);
	auto uniform = dynamic_cast<UniformAnalogWaveform*>(din);

	SparseAnalogWaveform* scap = nullptr;
	UniformAnalogWaveform* ucap = nullptr;
	if(sparse)
	{
		scap = SetupSparseOutputWaveform(sparse, 0, 0, 0);
	}
	else
	{
		ucap = SetupEmptyUniformAnalogOutputWaveform(uniform, 0);
		ucap->Resize(len);
	}

	if(this->HasAngularImplementation() && GetYAxisUnits(0) == Unit::UNIT_DEGREES)
	{
		din->PrepareForCpuAccess();
		if(scap)
			scap->PrepareForCpuAccess();
		else
			ucap->PrepareForCpuAccess();
		this->DoAngularScalarVectorOp(scap ? scap->m_samples : ucap->m_samples,
			sparse ? sparse->m_samples : uniform->m_samples,
			scale,
			len,
			iScalar);
		if(scap)
			scap->MarkModifiedFromCpu();
		else
			ucap->MarkModifiedFromCpu();
	}
	else
	{
		// otherwise gpu
		din->PrepareForGpuAccess();
		if(scap)
			scap->PrepareForGpuAccess();
		else
			ucap->PrepareForGpuAccess();
		{
			NamedDebugRange debugRange(cmdBuf, "ArithmeticFilter");

			//Push constants
			ArithmeticScalarVectorConstants cfg;
			cfg.size = len;
			cfg.scale = GetInput(iScalar).GetScalarValue();
			cfg.iScalar = iScalar;

			m_computePipelineScalarVector.BindBufferNonblocking(
				0, sparse ? sparse->m_samples : uniform->m_samples, cmdBuf);
			m_computePipelineScalarVector.BindBufferNonblocking(
				1, scap ? scap->m_samples : ucap->m_samples, cmdBuf, true);
			const uint32_t compute_block_count = GetComputeBlockCount(len, 64);
			m_computePipelineScalarVector.Dispatch(
				cmdBuf, cfg, min(compute_block_count, 32768u), compute_block_count / 32768 + 1);
		}
		if(scap)
			scap->m_samples.MarkModifiedFromGpu();
		else
			ucap->m_samples.MarkModifiedFromGpu();
	}
}

void ArithmeticFilter::DoRefreshVectorVector(vk::raii::CommandBuffer& cmdBuf)
{
	auto din_a = GetInputWaveform(0);
	auto din_b = GetInputWaveform(1);
	auto sdin_a = dynamic_cast<SparseAnalogWaveform*>(din_a);
	auto sdin_b = dynamic_cast<SparseAnalogWaveform*>(din_b);
	auto udin_a = dynamic_cast<UniformAnalogWaveform*>(din_a);
	auto udin_b = dynamic_cast<UniformAnalogWaveform*>(din_b);

	if(din_a == nullptr || din_b == nullptr)
	{
		AddErrorMessage("Missing input", "One or both inputs are unconnected or invalid");
		SetData(nullptr, 0);
		m_streams[0].m_stype = Stream::STREAM_TYPE_UNDEFINED;
		return;
	}

	if(m_inputs[0]->GetXAxisUnits() != m_inputs[1]->GetXAxisUnits())
	{
		AddErrorMessage("Differing X-Axis units", "Inputs must have same X-Axis units.");
		SetData(nullptr, 0);
		return;
	}
	//If the timebases are inconsistent, warn
	if(din_a->m_timescale != din_b->m_timescale)
	{
		AddWarningMessage("Inconsistent timebases",
			"The inputs have different sample rates. This filter performs sample-wise operation and will not give the expected result.");
	}

	// Waveforms need the same timebase, but we can correct for triggerPhase
	int64_t skew = llabs(din_a->m_triggerPhase - din_b->m_triggerPhase);

	size_t offsetA = 0;
	size_t offsetB = 0;
	if(din_a->m_triggerPhase > din_b->m_triggerPhase)
		offsetB = skew / din_b->m_timescale;
	else
		offsetA = skew / din_a->m_timescale;

	// Incase waveforms don't overlap we can't calculate anything
	if(offsetA > din_a->size())
		return;
	if(offsetB > din_b->size())
		return;

	size_t len = min(din_a->size() - offsetA, din_b->size() - offsetB);

	SparseAnalogWaveform* scap = nullptr;
	UniformAnalogWaveform* ucap = nullptr;

	if(sdin_a && sdin_b)
	{
		scap = SetupSparseOutputWaveform(sdin_a, 0, 0, 0);
		scap->m_triggerPhase = max(din_a->m_triggerPhase, din_b->m_triggerPhase);
	}
	else if(udin_a && udin_b)
	{
		ucap = SetupEmptyUniformAnalogOutputWaveform(udin_a, 0);
		ucap->m_triggerPhase = max(din_a->m_triggerPhase, din_b->m_triggerPhase);
		ucap->Resize(len);
	}
	else
	{
		AddErrorMessage("Inconsistent types", "Mixing sparse and uniform inputs is not supported");
		SetData(nullptr, 0);
		return;
	}

	if(this->HasAngularImplementation() && GetYAxisUnits(0) == Unit::UNIT_DEGREES)
	{
		din_a->PrepareForCpuAccess();
		din_b->PrepareForCpuAccess();
		if(scap)
			scap->PrepareForCpuAccess();
		else
			ucap->PrepareForCpuAccess();

		AcceleratorBuffer<float>& vecA = sdin_a ? sdin_a->m_samples : udin_a->m_samples;
		AcceleratorBuffer<float>& vecB = sdin_b ? sdin_b->m_samples : udin_b->m_samples;
		AcceleratorBuffer<float>& vecDst = scap ? scap->m_samples : ucap->m_samples;
		this->DoAngularVectorVectorOp(vecA, vecB, vecDst, offsetA, offsetB, len);

		if(scap)
			scap->m_samples.MarkModifiedFromCpu();
		else
			ucap->m_samples.MarkModifiedFromCpu();
	}
	else
	{
		din_a->PrepareForGpuAccess();
		din_b->PrepareForGpuAccess();
		if(scap)
			scap->PrepareForGpuAccess();
		else
			ucap->PrepareForGpuAccess();
		{
			NamedDebugRange debugRange(cmdBuf, "ArithmeticFilter");

			ArithmeticFilterConstants cfg;
			cfg.offsetA = offsetA;
			cfg.offsetB = offsetB;
			cfg.size = len;

			m_computePipelineVectorVector.BindBufferNonblocking(
				0, sdin_a ? sdin_a->m_samples : udin_a->m_samples, cmdBuf);
			m_computePipelineVectorVector.BindBufferNonblocking(
				1, sdin_b ? sdin_b->m_samples : udin_b->m_samples, cmdBuf);
			m_computePipelineVectorVector.BindBufferNonblocking(
				2, scap ? scap->m_samples : ucap->m_samples, cmdBuf, true);
			const uint32_t compute_block_count = GetComputeBlockCount(len, 64);
			m_computePipelineVectorVector.Dispatch(
				cmdBuf, cfg, min(compute_block_count, 32768u), compute_block_count / 32768 + 1);
		}
		if(scap)
			scap->m_samples.MarkModifiedFromGpu();
		else
			ucap->m_samples.MarkModifiedFromGpu();

		this->PostRefreshVectorVector(scap ? scap->m_samples : ucap->m_samples,
			sdin_a ? sdin_a->m_samples : udin_a->m_samples,
			sdin_b ? sdin_b->m_samples : udin_b->m_samples);
	}
}
