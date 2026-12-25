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
	: ArithmeticFilter(color, "Divide", "a", "b")
	, m_format(m_parameters["Output Format"])
{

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

void DivideFilter::PostRefreshVectorVector(AcceleratorBuffer<float>& dst, AcceleratorBuffer<float>& a, AcceleratorBuffer<float>& b)
{
	bool aIsLog = (GetInput(0).GetYAxisUnits() == Unit::UNIT_DBM);
	bool bIsLog = (GetInput(1).GetYAxisUnits() == Unit::UNIT_DBM);


	switch(m_format.GetEnumVal<OutputFormat>())
	{
		case FORMAT_RATIO:
			SetYAxisUnits(GetInput(0).GetYAxisUnits() / GetInput(1).GetYAxisUnits(), 0);
			break;
		case FORMAT_PERCENT:
			SetYAxisUnits(Unit(Unit::UNIT_PERCENT), 0);
			break;
		case FORMAT_DB:
			SetYAxisUnits(Unit(Unit::UNIT_DB), 0);
			// incase we need to deal with logarithm we scrap the gpu's division result and subtract instead
			a.PrepareForCpuAccess();
			b.PrepareForCpuAccess();
			float* fa = (float*)__builtin_assume_aligned(a.GetCpuPointer(), 16);
			float* fb = (float*)__builtin_assume_aligned(b.GetCpuPointer(), 16);
			float* fdst = (float*)__builtin_assume_aligned(dst.GetCpuPointer(), 16);

			auto len = min(a.size(), b.size());
			// TODO: Account for trigger phase

			if(aIsLog && bIsLog)
			{
				for(size_t i = 0; i < len; i++)
				{
					fdst[i] = fa[i] - fb[i];
				}
			}
			else if(aIsLog && !bIsLog)
			{
				// Incase one of the two is log and not the other we convert to linear space first
				for(size_t i = 0; i < len; i++)
				{
					float x = pow(10, fa[i] / 20);
					fdst[i] = 20 * log10(x / fb[i]);
				}
			}
			else if(!aIsLog && bIsLog)
			{
				for(size_t i = 0; i < len; i++) {
					float x = pow(10, fb[i] / 20);
					fdst[i] = 20 * log10(fa[i] / x);
				}
			}
			else
			{
				for(size_t i = 0; i < len; i++) {
					fdst[i] = 20 * log10(fa[i] / fb[i]);
				}
			}
			dst.MarkModifiedFromCpu();
			break;
	}
}

float DivideFilter::DoScalarScalarOp(float a, float b, Unit unitA, Unit unitB)
{
	//If either unit is logarithmic, convert back to linear space
	if(unitA == Unit::UNIT_DBM)
		a = pow(10, a / 20);
	if(unitB == Unit::UNIT_DBM)
		b = pow(10, b / 20);

	//Different output formats possible besides just a direct division
	switch(m_format.GetEnumVal<OutputFormat>())
	{
		case FORMAT_RATIO:
			SetYAxisUnits(unitA / unitB, 0);
			return a / b;
		case FORMAT_PERCENT:
			SetYAxisUnits(Unit(Unit::UNIT_PERCENT), 0);
			return a / b;
		case FORMAT_DB:
			SetYAxisUnits(Unit(Unit::UNIT_DB), 0);
			return 20 * log10(a / b);
	}
	return 0;
}
