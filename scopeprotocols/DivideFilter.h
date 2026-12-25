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
	@brief Declaration of DivideFilter
 */
#ifndef DivideFilter_h
#define DivideFilter_h

#include "ArithmeticFilter.h"

class DivideFilter : public ArithmeticFilter
{
public:
	DivideFilter(const std::string& color);

	static std::string GetProtocolName();

	PROTOCOL_DECODER_INITPROC(DivideFilter)

	enum OutputFormat
	{
		FORMAT_RATIO,
		FORMAT_DB,
		FORMAT_PERCENT
	};

protected:
	FilterParameter& m_format;

	virtual float DoScalarScalarOp(float a, float b, Unit typeA, Unit typeB) override;
	virtual void PostRefreshVectorVector(AcceleratorBuffer<float>& dst, AcceleratorBuffer<float>& a, AcceleratorBuffer<float>& b) override;

	virtual bool HasAngularImplementation() override { return false; }
	virtual void DoAngularVectorVectorOp(AcceleratorBuffer<float>& a, AcceleratorBuffer<float>& b, AcceleratorBuffer<float>& dst, size_t offsetA, size_t offsetB, size_t len) override {(void) a; (void) b; (void) dst; (void) offsetA; (void) offsetB; (void) len;}
	virtual void DoAngularScalarVectorOp(AcceleratorBuffer<float>& dst, AcceleratorBuffer<float>& vec, float scale, size_t len, size_t iScalar) override {(void) dst; (void) vec; (void) scale; (void) len; (void) iScalar; }
};

#endif
