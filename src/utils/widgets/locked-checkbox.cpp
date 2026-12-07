/*
 * Adapted from Aitum Stream Suite (https://github.com/Aitum/obs-aitum-stream-suite)
 * Copyright (C) Aitum. Licensed under the GNU General Public License v2.
 * Modified for OBS Canvas Docks.
 */

#include "locked-checkbox.hpp"

LockedCheckBox::LockedCheckBox()
{
	setProperty("lockCheckBox", true);
	setProperty("class", "indicator-lock");
}

LockedCheckBox::LockedCheckBox(QWidget *parent) : QCheckBox(parent) {}
