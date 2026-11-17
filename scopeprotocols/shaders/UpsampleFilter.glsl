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

#version 430
#pragma shader_stage(compute)

layout(std430, binding=0) restrict readonly buffer buf_din
{
	float din[];
};

layout(std430, binding=1) restrict readonly buffer buf_fkernel
{
	float fkernel[];
};

layout(std430, binding=2) restrict writeonly buffer buf_dout
{
	float dout[];
};

layout(std430, push_constant) uniform constants
{
	uint imax;
	uint upsample_factor;
	uint kernel;
};

layout(local_size_x=64, local_size_y=1, local_size_z=1) in;

#define M_PI 3.1415926535

float sinc(float x, float width)
{
	float xi = x - width/2;

	if(abs(xi) < 1e-7)
		return 1.0f;
	else
	{
		float px = M_PI*xi;
		return sin(px) / px;
	}
}

float blackman(float x, float width, float inverse_width)
{
	if(x > width)
		return 0;
	return 0.42 - 0.5*cos(2 * M_PI * x * inverse_width) + 0.08 * cos(4 * M_PI * x * inverse_width);
}

shared float s_kernel[128];

void main()
{
	float inverse_upsample_factor = 1.0f / upsample_factor;
	float frac_kernel = kernel * inverse_upsample_factor;
	float inverse_width = upsample_factor * 1.0f / kernel;

	//Fetch the filter kernel into shared memory at the start of the shader to save memory bandwidth performance
	for(uint j=gl_LocalInvocationID.x; j < kernel; j += gl_WorkGroupSize.x)
	{
		/*float frac = j * inverse_upsample_factor;
		float coeff = sinc(frac, frac_kernel) * blackman(frac, frac_kernel, inverse_width);
		s_kernel[j] = coeff;
		*/

		s_kernel[j] = fkernel[j];
	}
	barrier();

	//Output bounds check only after shared memory cache is hot
	uint i = (gl_GlobalInvocationID.y * gl_NumWorkGroups.x * gl_WorkGroupSize.x) + gl_GlobalInvocationID.x;
	if(i >= imax)
		return;

	uint offset = i*upsample_factor;

	for(uint j = 0; j < upsample_factor; j++)
	{
		uint start = 0;
		uint sstart = 0;

		if(j > 0)
		{
			sstart = 1;
			start = upsample_factor - j;
		}

		float f = 0;
		for(uint k = start; k<kernel; k += upsample_factor, sstart ++)
			f += s_kernel[k] * din[i + sstart];

		dout[offset + j] = f;
	}
}
