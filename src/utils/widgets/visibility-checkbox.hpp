/*
 * Adapted from Aitum Stream Suite (https://github.com/Aitum/obs-aitum-stream-suite)
 * Copyright (C) Aitum. Licensed under the GNU General Public License v2.
 * Modified for OBS Canvas Docks.
 */

#pragma once

#include <QCheckBox>

class VisibilityCheckBox : public QCheckBox {
	Q_OBJECT

public:
	VisibilityCheckBox();
	explicit VisibilityCheckBox(QWidget *parent);
};
