/*
 * Adapted from Aitum Stream Suite (https://github.com/Aitum/obs-aitum-stream-suite)
 * Copyright (C) Aitum. Licensed under the GNU General Public License v2.
 * Modified for OBS Canvas Docks.
 */

#pragma once

#include <QSpinBox>
#include <QDoubleSpinBox>

class FocusScrollSpinBox : public QSpinBox {
	Q_OBJECT
protected:
	virtual void wheelEvent(QWheelEvent *event);

public:
	FocusScrollSpinBox(QWidget *parent = nullptr);
};

class FocusScrollDoubleSpinBox : public QDoubleSpinBox {
	Q_OBJECT
protected:
	virtual void wheelEvent(QWheelEvent *event);

public:
	FocusScrollDoubleSpinBox(QWidget *parent = nullptr);
};
