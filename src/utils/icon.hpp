/*
 * Adapted from Aitum Stream Suite (https://github.com/Aitum/obs-aitum-stream-suite)
 * Copyright (C) Aitum. Licensed under the GNU General Public License v2.
 * Modified for OBS Canvas Docks.
 */

#pragma once
#include <QIcon>
#include <obs.h>

QIcon GetSceneIcon();
QIcon GetGroupIcon();
QIcon GetIconFromType(enum obs_icon_type icon_type, const char *id = nullptr);
QIcon create2StateIcon(QString fileOn, QString fileOff);
QIcon generateEmojiQIcon(QString ch, QColor color);
