/*
OBS Canvas Docks
Copyright (C) 2026

Properties, Filters and Transform docks, ported from Aitum Stream Suite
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

#define PROPERTIES_DOCK_ID "CanvasDocksProperties"
#define FILTERS_DOCK_ID "CanvasDocksFilters"
#define TRANSFORM_DOCK_ID "CanvasDocksTransform"
#define FAVOURITE_SCENES_DOCK_ID "CanvasDocksFavouriteScenes"

// Creates the Properties, Filters, Transform and Favourite Scenes docks. Call from obs_module_load.
void CreateSourceDocks(QMainWindow *main);

// Forward OBS frontend events the docks need (scene / collection changes, exit).
void SourceDocksFrontendEvent(enum obs_frontend_event event);

// Places the docks for the built-in Build layout: Properties and Transform
// tabbed together on the right, Filters below them.
void ShowSourceDocksForBuild(QMainWindow *main);

// Favourite Scenes: shown next to the Scenes dock in Live, hidden in Build.
void ShowFavouriteScenesForLive(QMainWindow *main);
void HideFavouriteScenes(QMainWindow *main);

// Hides the docks (built-in Live layout).
void HideSourceDocks(QMainWindow *main);
