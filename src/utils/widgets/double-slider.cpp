/*
 * Adapted from Aitum Stream Suite (https://github.com/Aitum/obs-aitum-stream-suite)
 * Copyright (C) Aitum. Licensed under the GNU General Public License v2.
 * Modified for OBS Canvas Docks.
 */

#include "double-slider.hpp"
#include <cmath>

DoubleSlider::DoubleSlider(QWidget *parent) : SliderIgnoreScroll(parent)
{
	connect(this, &DoubleSlider::valueChanged,
		[this](int val) { emit doubleValChanged((minVal / minStep + val) * minStep); });
}

void DoubleSlider::setDoubleConstraints(double newMin, double newMax, double newStep, double val)
{
	minVal = newMin;
	maxVal = newMax;
	minStep = newStep;

	double total = maxVal - minVal;
	int intMax = int(total / minStep);

	setMinimum(0);
	setMaximum(intMax);
	setSingleStep(1);
	setDoubleVal(val);
}

void DoubleSlider::setDoubleVal(double val)
{
	setValue(static_cast<int>(lround((val - minVal) / minStep)));
}
