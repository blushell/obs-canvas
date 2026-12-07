/*
OBS Canvas Docks
Copyright (C) 2026

Turns the OBS main canvas (preview / studio-mode program view) into a dock.
The approach follows Aitum Stream Suite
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

#include <QDockWidget>
#include <QMainWindow>

// Object name (and OBS dock id) of the main canvas dock.
#define MAIN_CANVAS_DOCK_ID "CanvasDocksMainCanvas"

// Moves OBS's central widget into a dock and leaves an empty placeholder in
// its place. Must run during obs_module_load, before OBS restores its saved
// dock layout. Returns false if the central widget isn't the stock OBS one
// (for example because another plugin already moved it).
bool SetupMainCanvasDock(QMainWindow *main);

// The main canvas dock, or nullptr if it wasn't created.
QDockWidget *MainCanvasDock(QMainWindow *main);

// Shows the canvas dock docked at the top of the window.
void ShowMainCanvasDock(QMainWindow *main);

// Grows a neighbouring dock so the empty placeholder takes up no space.
void FillCentralWidget(QMainWindow *main);
