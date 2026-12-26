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
#include "ScalarStairstepFilter.h"

using namespace std;

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Construction / destruction

ScalarStairstepFilter::ScalarStairstepFilter(const string& color)
	: PausableFilter(color, CAT_GENERATION)
	, m_start(m_parameters["Begin"])
	, m_end(m_parameters["End"])
	, m_interval(m_parameters["Step interval"])
	, m_nsteps(m_parameters["Step count"])
	, m_unit(m_parameters["Unit"])
	, m_StopAtEnd(m_parameters["Stop at End"])
	, m_logarithmic(m_parameters["Logarithmic"])
	, m_lastUpdate(GetTime())
{
	AddStream(Unit(Unit::UNIT_VOLTS), "data", Stream::STREAM_TYPE_ANALOG_SCALAR);
	AddStream(Unit(Unit::UNIT_COUNTS), "updated", Stream::STREAM_TYPE_DIGITAL_SCALAR);
	m_streams[1].m_digitalValueWidth = 1;

	m_start = FilterParameter(FilterParameter::TYPE_FLOAT, Unit(Unit::UNIT_VOLTS));
	m_start.SetFloatVal(0);

	m_end = FilterParameter(FilterParameter::TYPE_FLOAT, Unit(Unit::UNIT_VOLTS));
	m_end.SetFloatVal(1);

	m_interval = FilterParameter(FilterParameter::TYPE_INT, Unit(Unit::UNIT_FS));
	m_interval.SetIntVal(FS_PER_SECOND);

	m_nsteps = FilterParameter(FilterParameter::TYPE_INT, Unit(Unit::UNIT_COUNTS));
	m_nsteps.SetIntVal(10);

	m_logarithmic = FilterParameter(FilterParameter::TYPE_BOOL,Unit(Unit::UNIT_COUNTS));
	m_logarithmic.SetBoolVal(false);

	m_StopAtEnd = FilterParameter(FilterParameter::TYPE_BOOL,Unit(Unit::UNIT_COUNTS));
	m_StopAtEnd.SetBoolVal(false);

	m_unit = FilterParameter::UnitSelector();
	m_unit.SetIntVal(Unit::UNIT_VOLTS);
	m_unit.signal_changed().connect(sigc::mem_fun(*this, &ScalarStairstepFilter::OnUnitChanged));

	SetData(nullptr, 0);
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Accessors

string ScalarStairstepFilter::GetProtocolName()
{
	return "Scalar Stairstep";
}

vector<string> ScalarStairstepFilter::EnumActions()
{
	vector<string> ret = PausableFilter::EnumActions();
	ret.push_back("Restart");
	return ret;
}

bool ScalarStairstepFilter::PerformAction(const string& id)
{
	if(id == "Restart")
	{
		//Trigger an update immediately and set our output
		m_lastUpdate = GetTime();
		m_streams[1].m_value = 1;
		m_streams[0].m_value = m_start.GetFloatVal();
		return true;
	}

	else
		return PausableFilter::PerformAction(id);
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Actual decoder logic

void ScalarStairstepFilter::OnUnitChanged()
{
	auto unit = m_unit.GetEnumVal<Unit::UnitType>();

	//Don't touch anything if our unit is already the same
	if(m_start.GetUnit() == unit)
		return;

	auto oldstart = m_start.GetFloatVal();
	auto oldend = m_end.GetFloatVal();

	m_start = FilterParameter(FilterParameter::TYPE_FLOAT, unit);
	m_start.SetFloatVal(oldstart);

	m_end = FilterParameter(FilterParameter::TYPE_FLOAT, unit);
	m_end.SetFloatVal(oldend);
}

void ScalarStairstepFilter::LoadParameters(const YAML::Node& node, IDTable& table)
{
	//Do two passes of loading
	//First of base class to set unit, second to configure everything else
	FlowGraphNode::LoadParameters(node, table);
	Filter::LoadParameters(node, table);
}

void ScalarStairstepFilter::Run()
{
	PausableFilter::Run();
	m_lastUpdate = GetTime();
}

void ScalarStairstepFilter::Single()
{
	PausableFilter::Single();
	m_lastUpdate = GetTime();
}

void ScalarStairstepFilter::Refresh(
	[[maybe_unused]] vk::raii::CommandBuffer& cmdBuf,
	[[maybe_unused]] shared_ptr<QueueHandle> queue)
{
	//don't do anything if not running
	if(!ShouldRefresh())
		return;

	#ifdef HAVE_NVTX
		nvtx3::scoped_range nrange("ScalarStairstepFilter::Refresh");
	#endif
	

	SetYAxisUnits(m_unit.GetEnumVal<Unit::UnitType>(), 0);

	//See how long it's been since our last update and set update flag accordingly
	double now = GetTime();
	double dt = m_interval.GetFloatVal()*SECONDS_PER_FS;
	double timeOfNextUpdate = m_lastUpdate + dt;

	// Return if it's too early to do the next update.
	// Unless we want one-shot (single)
	if(timeOfNextUpdate > now && !m_oneShot)
	{
		m_streams[1].m_digitalValue = 0;
		return;
	}

	ClearMessages();

	m_streams[1].m_digitalValue = 1;

	//Time to update!
	//Backdate our nominal update time to the exact interval
	//so graph execution times don't cause skew of future updates.
	//(but don't allow shifting by more than one delta)
	double tlate = timeOfNextUpdate - now;
	if(tlate > (2*dt))
		m_lastUpdate = now;
	else
		m_lastUpdate = timeOfNextUpdate;

	float start,end,delta,stepsize;

	if(!m_logarithmic.GetBoolVal())
	{
		start = m_start.GetFloatVal();
		end = m_end.GetFloatVal();
		delta = end - start;
		stepsize = delta / m_nsteps.GetIntVal();
	}
	else
	{
		// Logarithmic sweep:
		// Take the log of the start and end values, and sweep them linearly as per usual
		// Then output the exp (e^x) of this to create a logarithmic sweep.
		if(m_start.GetFloatVal() < 1e-12)
		{
			AddErrorMessage("Start value must be positive and non-zero","Logarithmic sweep requires a starting value that is positive and non-zero");
			SetData(nullptr, 0);
			return;

		}

		if(m_end.GetFloatVal() <= m_start.GetFloatVal())
		{
			AddErrorMessage("End value must be greater than start value.","End value must be greater than start value.");
			SetData(nullptr, 0);
			return;
		}
					
 		start = log(m_start.GetFloatVal());
		end = log(m_end.GetFloatVal());
		delta = end-start;
		stepsize = delta / m_nsteps.GetIntVal();
	}


	//Clip out of range values
	if((end >= start) && ( (m_linearSweepValue > end) || (m_linearSweepValue < start) ) ){
		m_linearSweepValue = start;
		m_streams[0].m_value = !m_logarithmic.GetBoolVal()? m_linearSweepValue : exp(m_linearSweepValue);
	}

	else if((end <= start) && ( (m_linearSweepValue < end) || (m_linearSweepValue > start) ) )
	{
		m_linearSweepValue = start;
		m_streams[0].m_value = !m_logarithmic.GetBoolVal()? m_linearSweepValue : exp(m_linearSweepValue);
	}
		

	//Are we at the last step? If so, wrap back to the start, or stop
	else if( fabs(m_linearSweepValue - end) < (0.5*stepsize) )
	{
		if(!m_StopAtEnd.GetBoolVal())
		{
			m_linearSweepValue = start;
			m_streams[0].m_value = !m_logarithmic.GetBoolVal()? m_linearSweepValue : exp(m_linearSweepValue);
		}

		else
			PausableFilter::Stop();
	}
		
	//Otherwise, bump
	else
	{
		m_linearSweepValue += stepsize;
		m_streams[0].m_value = !m_logarithmic.GetBoolVal()? m_linearSweepValue : exp(m_linearSweepValue);
		if(m_linearSweepValue > end && m_StopAtEnd.GetBoolVal())
			PausableFilter::Stop();
	}
}
