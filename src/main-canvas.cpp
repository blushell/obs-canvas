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

#include "main-canvas.hpp"

#include <obs-module.h>
#include <obs-frontend-api.h>
#include <plugin-support.h>

#include <QLabel>
#include <QList>

bool SetupMainCanvasDock(QMainWindow *main)
{
	QWidget *central = main->centralWidget();
	if (!central || central->objectName() != QStringLiteral("centralwidget") ||
	    !central->findChild<QWidget *>(QStringLiteral("canvasEditor"))) {
		obs_log(LOG_WARNING, "main canvas is not the stock OBS widget, leaving it in place");
		return false;
	}

	// Take the canvas out without letting QMainWindow delete it.
	central = main->takeCentralWidget();
	central->setMinimumSize(0, 0);

	if (!obs_frontend_add_dock_by_id(MAIN_CANVAS_DOCK_ID, obs_module_text("MainCanvas"), central)) {
		obs_log(LOG_ERROR, "could not create the main canvas dock, restoring the canvas");
		main->setCentralWidget(central);
		return false;
	}

	// The window still needs a central widget; this one is meant to shrink to nothing.
	auto placeholder = new QLabel(QString::fromUtf8(obs_module_text("CentralPlaceholder")), main);
	placeholder->setObjectName(QStringLiteral("CanvasDocksCentralPlaceholder"));
	placeholder->setAlignment(Qt::AlignCenter);
	placeholder->setWordWrap(true);
	placeholder->setContentsMargins(0, 0, 0, 0);
	placeholder->setMinimumSize(0, 0);
	placeholder->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
	main->setCentralWidget(placeholder);

	obs_log(LOG_INFO, "main canvas moved into a dock");
	return true;
}

QDockWidget *MainCanvasDock(QMainWindow *main)
{
	return main->findChild<QDockWidget *>(QStringLiteral(MAIN_CANVAS_DOCK_ID));
}

void ShowMainCanvasDock(QMainWindow *main)
{
	QDockWidget *dock = MainCanvasDock(main);
	if (!dock)
		return;
	if (dock->isFloating())
		dock->setFloating(false);
	if (main->dockWidgetArea(dock) != Qt::TopDockWidgetArea)
		main->addDockWidget(Qt::TopDockWidgetArea, dock);
	dock->setVisible(true);
}

// Adapted from Aitum Stream Suite's fill_central_widget(): find a visible dock
// next to the empty central area and grow it by the central area's size.
void FillCentralWidget(QMainWindow *main)
{
	QWidget *cw = main->centralWidget();
	if (!cw || cw->objectName() != QStringLiteral("CanvasDocksCentralPlaceholder"))
		return;

	const int cwW = cw->width();
	const int cwH = cw->height();
	if (cwW <= 10 || cwH <= 10)
		return;
	// When the docks already use all the space, Qt parks the central widget off-screen.
	const QPoint pos = cw->pos();
	if (pos.x() <= -cwW || pos.y() <= -cwH || pos.x() > main->width() || pos.y() > main->height())
		return;

	QList<QDockWidget *> top, bottom, left, right, visible;
	for (QDockWidget *dock : main->findChildren<QDockWidget *>()) {
		if (!dock->isVisible() || dock->isFloating() || dock->parentWidget() != main)
			continue;
		visible.append(dock);
		switch (main->dockWidgetArea(dock)) {
		case Qt::TopDockWidgetArea:
			top.append(dock);
			break;
		case Qt::BottomDockWidgetArea:
			bottom.append(dock);
			break;
		case Qt::LeftDockWidgetArea:
			left.append(dock);
			break;
		case Qt::RightDockWidgetArea:
			right.append(dock);
			break;
		default:
			break;
		}
	}
	if (visible.isEmpty())
		return;

	// A dock area can only grow into the centre if it spans the whole edge,
	// i.e. no neighbouring area owns the corners next to it.
	auto spansTop = (left.isEmpty() || main->corner(Qt::TopLeftCorner) != Qt::TopDockWidgetArea) &&
			(right.isEmpty() || main->corner(Qt::TopRightCorner) != Qt::TopDockWidgetArea);
	auto spansBottom = (left.isEmpty() || main->corner(Qt::BottomLeftCorner) != Qt::BottomDockWidgetArea) &&
			   (right.isEmpty() || main->corner(Qt::BottomRightCorner) != Qt::BottomDockWidgetArea);
	auto spansLeft = (top.isEmpty() || main->corner(Qt::TopLeftCorner) != Qt::LeftDockWidgetArea) &&
			 (bottom.isEmpty() || main->corner(Qt::BottomLeftCorner) != Qt::LeftDockWidgetArea);
	auto spansRight = (top.isEmpty() || main->corner(Qt::TopRightCorner) != Qt::RightDockWidgetArea) &&
			  (bottom.isEmpty() || main->corner(Qt::BottomRightCorner) != Qt::RightDockWidgetArea);

	// Prefer the main canvas itself, then any area in this order.
	QDockWidget *grow = nullptr;
	QDockWidget *canvas = MainCanvasDock(main);
	if (canvas && visible.contains(canvas))
		grow = canvas;
	else if (!top.isEmpty() && spansTop)
		grow = top.first();
	else if (!left.isEmpty() && spansLeft)
		grow = left.first();
	else if (!bottom.isEmpty() && spansBottom)
		grow = bottom.first();
	else if (!right.isEmpty() && spansRight)
		grow = right.first();
	else
		grow = visible.first();

	Qt::DockWidgetArea area = main->dockWidgetArea(grow);
	if (area == Qt::TopDockWidgetArea || area == Qt::BottomDockWidgetArea)
		main->resizeDocks({grow}, {grow->height() + cwH}, Qt::Vertical);
	else
		main->resizeDocks({grow}, {grow->width() + cwW}, Qt::Horizontal);
}
