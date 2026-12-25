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
	@author Daniel Bauer
	@brief Declaration of ArithmeticFilter. A base class for Subtraction, Addition, Multiply and Division Filter
 */

#ifndef ARITHMETIC_FILTER_H
#define ARITHMETIC_FILTER_H

class QueueHandle;

struct ArithmeticFilterConstants
{
	uint32_t offsetA;
	uint32_t offsetB;
	uint32_t size;
};

struct ArithmeticScalarVectorConstants
{
	uint32_t size;
	float scale;
	uint32_t iScalar;
};

class ArithmeticFilter : public Filter
{
public:
	ArithmeticFilter(
		const std::string& color, const std::string& opName, const std::string& lblInA, const std::string& lblInB);
	~ArithmeticFilter();

	virtual void Refresh(vk::raii::CommandBuffer& cmdBuf, std::shared_ptr<QueueHandle> queue) override;
	// Hint the execution scheduler how this filter can be executed
	virtual uint32_t GetExecutionCapabilitiesMask() override;

protected:
	virtual void DoRefreshVectorVector(vk::raii::CommandBuffer& cmdBuf);
	virtual void DoRefreshScalarScalar();
	virtual void DoRefreshScalarVector(vk::raii::CommandBuffer& cmdBuf, size_t iScalar, size_t iVector);

	// Methods implemented by concrete filters
	virtual float DoScalarScalarOp(float a, float b, Unit typeA, Unit typeB) = 0;
	// Incase a filter needs to set units like division
	virtual void PostRefreshVectorVector(
		AcceleratorBuffer<float>& dst, AcceleratorBuffer<float>& a, AcceleratorBuffer<float>& b)
	{
		(void)dst;
		(void)a;
		(void)b;
	}

	// To be set by add/sub for custom angular implementations
	virtual bool HasAngularImplementation() = 0;
	virtual void DoAngularVectorVectorOp(AcceleratorBuffer<float>& a,
		AcceleratorBuffer<float>& b,
		AcceleratorBuffer<float>& dst,
		size_t offsetA,
		size_t offsetB,
		size_t len) = 0;
	virtual void DoAngularScalarVectorOp(
		AcceleratorBuffer<float>& dst, AcceleratorBuffer<float>& vec, float scale, size_t len, size_t iScalar) = 0;

	ComputePipeline m_computePipelineVectorVector;
	ComputePipeline m_computePipelineScalarVector;
};

#endif
