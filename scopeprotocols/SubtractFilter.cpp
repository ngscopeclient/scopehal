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
#include "SubtractFilter.h"

using namespace std;

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Construction / destruction

SubtractFilter::SubtractFilter(const string& color)
	: ArithmeticFilter(color, "Subtract", "IN+", "IN-")
{
}

SubtractFilter::~SubtractFilter()
{
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Accessors

string SubtractFilter::GetProtocolName()
{
	return "Subtract";
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Actual decoder logic
float SubtractFilter::DoScalarScalarOp(float a, float b, Unit typeA, Unit typeB)
{
	float x = a - b;
	if(typeA == typeB && typeA == Unit::UNIT_DEGREES)
	{
		if(x < -180)
			x += 360;
		if(x > 180)
			x -= 360;
	}
	return x;
}

void SubtractFilter::DoAngularVectorVectorOp(AcceleratorBuffer<float>& vecA, AcceleratorBuffer<float>& vecB, AcceleratorBuffer<float>& dst, size_t offsetA, size_t offsetB, size_t len)
{
		float* out = dst.GetCpuPointer();
		float* a = vecA.GetCpuPointer();
		float* b = vecB.GetCpuPointer();

		for(size_t i = 0; i < len; i++)
		{
			out[i] = a[i + offsetA] - b[i + offsetB];
			if(out[i] < -180)
				out[i] += 360;
			if(out[i] > 180)
				out[i] -= 360;
		}
}
void SubtractFilter::DoAngularScalarVectorOp(AcceleratorBuffer<float>& dst, AcceleratorBuffer<float>& vec, float scale, size_t len, size_t iScalar)
{
	float* fin = (float*)__builtin_assume_aligned(vec.GetCpuPointer(), 16);
	float* fdst = (float*)__builtin_assume_aligned(dst.GetCpuPointer(), 16);

	if(iScalar == 0)
	{
		for(size_t i = 0; i < len; i++)
			fdst[i] = scale - fin[i];
	}
	else
	{
		for(size_t i = 0; i < len; i++)
			fdst[i] = fin[i] - scale;
	}

	for(size_t i = 0; i < len; i++)
	{
		if(fdst[i] < -180)
			fdst[i] += 360;
		if(fdst[i] > 180)
			fdst[i] -= 360;
	}
}
