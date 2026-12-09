/*
OBS Canvas Docks
Copyright (C) 2026

Chat, Activity and Stream Info docks: obs-browser panels showing the OBS Connect
web app. The browser panel handling follows Aitum Stream Suite
(https://github.com/Aitum/obs-aitum-stream-suite), licensed under the GNU GPL v2.

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>
*/

#pragma once

#include <obs-frontend-api.h>

#include <QMainWindow>

#define CHAT_DOCK_ID "CanvasDocksChat"
#define ACTIVITY_DOCK_ID "CanvasDocksActivity"
#define STREAM_INFO_DOCK_ID "CanvasDocksStreamInfo"

// Adds the (still empty) docks. Call from obs_module_load so OBS restores
// their saved positions; the browsers are created once OBS has finished loading.
void CreateConnectDocks(QMainWindow *main);

// Creates the browsers at FINISHED_LOADING and closes them at EXIT.
void ConnectDocksFrontendEvent(enum obs_frontend_event event);

// Built-in layouts: Live shows Chat and Activity, Build shows Stream Info.
void ShowConnectDocksForLive(QMainWindow *main);
void ShowConnectDocksForBuild(QMainWindow *main);
