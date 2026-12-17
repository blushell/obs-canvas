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

#include "source-docks.hpp"

#include "docks/filters-dock.hpp"
#include "docks/live-scenes-dock.hpp"
#include "docks/properties-dock.hpp"
#include "docks/transform-dock.hpp"

#include <obs-module.h>
#include <plugin-support.h>

#include <QDockWidget>
#include <QMetaObject>

// The ported docks find each other through these globals, as in Aitum.
PropertiesDock *properties_dock = nullptr;
FiltersDock *filters_dock = nullptr;
TransformDock *transform_dock = nullptr;
LiveScenesDock *live_scenes_dock = nullptr;

void CreateSourceDocks(QMainWindow *main)
{
	properties_dock = new PropertiesDock(main);
	if (!obs_frontend_add_dock_by_id(PROPERTIES_DOCK_ID, obs_module_text("PropertiesDock"), properties_dock)) {
		delete properties_dock;
		properties_dock = nullptr;
	}

	filters_dock = new FiltersDock(main);
	if (!obs_frontend_add_dock_by_id(FILTERS_DOCK_ID, obs_module_text("FiltersDock"), filters_dock)) {
		delete filters_dock;
		filters_dock = nullptr;
	}

	live_scenes_dock = new LiveScenesDock(main);
	if (!obs_frontend_add_dock_by_id(FAVOURITE_SCENES_DOCK_ID, obs_module_text("FavouriteScenesDock"),
					 live_scenes_dock)) {
		delete live_scenes_dock;
		live_scenes_dock = nullptr;
	}

	transform_dock = new TransformDock(main);
	if (!obs_frontend_add_dock_by_id(TRANSFORM_DOCK_ID, obs_module_text("TransformDock"), transform_dock)) {
		delete transform_dock;
		transform_dock = nullptr;
	}
}

// Point the docks at the current scene; they then follow its selected item.
static void SendCurrentScene()
{
	if (!properties_dock)
		return;
	obs_source_t *scene = obs_frontend_get_current_scene();
	if (!scene)
		return;
	QMetaObject::invokeMethod(properties_dock, "SceneChanged", Qt::QueuedConnection,
				  Q_ARG(OBSSource, OBSSource(scene)));
	obs_source_release(scene);
}

// Puts an emoji in front of OBS's own dock titles, like Aitum Stream Suite does
// for its docks. OBS's (translated) title is kept; OBS only sets these titles at
// startup, so this sticks.
static void AddEmojiToObsDockTitles()
{
	auto main = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	if (!main)
		return;

	static const struct {
		const char *dock;
		const char *emoji;
	} titles[] = {
		{"scenesDock", "\xF0\x9F\x8E\xAC"},                  // 🎬
		{"sourcesDock", "\xF0\x9F\x93\x9A"},                 // 📚
		{"transitionsDock", "\xF0\x9F\x8E\x9E\xEF\xB8\x8F"}, // 🎞️
		{"mixerDock", "\xF0\x9F\x94\x8A"},                   // 🔊
		{"controlsDock", "\xF0\x9F\x8E\x9B\xEF\xB8\x8F"},    // 🎛️
		{"statsDock", "\xF0\x9F\x93\x8A"},                   // 📊
	};

	for (const auto &entry : titles) {
		auto dock = main->findChild<QDockWidget *>(QString::fromUtf8(entry.dock));
		if (!dock)
			continue;
		const QString emoji = QString::fromUtf8(entry.emoji);
		const QString title = dock->windowTitle();
		if (title.isEmpty() || title.startsWith(emoji))
			continue;
		dock->setWindowTitle(emoji + QStringLiteral(" ") + title);
	}
}

// Highlights the current scene in the Favourite Scenes list.
static void UpdateFavouriteScenes()
{
	if (live_scenes_dock)
		QMetaObject::invokeMethod(live_scenes_dock, "MainSceneChanged", Qt::QueuedConnection);
}

void SourceDocksFrontendEvent(enum obs_frontend_event event)
{
	switch (event) {
	case OBS_FRONTEND_EVENT_SCENE_CHANGED:
		UpdateFavouriteScenes();
		break;
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
		AddEmojiToObsDockTitles();
		SendCurrentScene();
		UpdateFavouriteScenes();
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		SendCurrentScene();
		UpdateFavouriteScenes();
		break;
	case OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN:
	case OBS_FRONTEND_EVENT_EXIT:
		// Let go of every source before OBS clears the scene collection, and again
		// after (events queued during the clear may have picked one up).
		if (properties_dock)
			properties_dock->Exiting();
		if (transform_dock)
			QMetaObject::invokeMethod(transform_dock, "setItem", Qt::DirectConnection,
						  Q_ARG(OBSSceneItem, OBSSceneItem()));
		if (filters_dock)
			QMetaObject::invokeMethod(filters_dock, "SourceChanged", Qt::DirectConnection,
						  Q_ARG(OBSSource, OBSSource()));
		break;
	default:
		break;
	}
}

static QDockWidget *FindDock(QMainWindow *main, const char *id)
{
	return main->findChild<QDockWidget *>(QString::fromUtf8(id));
}

void ShowSourceDocksForBuild(QMainWindow *main)
{
	QDockWidget *props = FindDock(main, PROPERTIES_DOCK_ID);
	QDockWidget *transform = FindDock(main, TRANSFORM_DOCK_ID);
	QDockWidget *filters = FindDock(main, FILTERS_DOCK_ID);

	for (QDockWidget *dock : {props, transform, filters}) {
		if (!dock)
			continue;
		dock->setFloating(false);
		if (main->dockWidgetArea(dock) != Qt::RightDockWidgetArea)
			main->addDockWidget(Qt::RightDockWidgetArea, dock);
		dock->setVisible(true);
	}

	if (props && filters)
		main->splitDockWidget(props, filters, Qt::Vertical);
	if (props && transform)
		main->tabifyDockWidget(props, transform);
	if (props)
		props->raise();
}

void ShowFavouriteScenesForLive(QMainWindow *main)
{
	QDockWidget *fav = FindDock(main, FAVOURITE_SCENES_DOCK_ID);
	if (!fav)
		return;
	fav->setFloating(false);
	// Put it right next to the Scenes dock when that's visible.
	QDockWidget *scenes = main->findChild<QDockWidget *>(QStringLiteral("scenesDock"));
	if (scenes && scenes->isVisible() && !scenes->isFloating())
		main->splitDockWidget(scenes, fav, Qt::Horizontal);
	else if (main->dockWidgetArea(fav) != Qt::BottomDockWidgetArea)
		main->addDockWidget(Qt::BottomDockWidgetArea, fav);
	fav->setVisible(true);
}

void HideFavouriteScenes(QMainWindow *main)
{
	if (QDockWidget *fav = FindDock(main, FAVOURITE_SCENES_DOCK_ID))
		fav->setVisible(false);
}

void HideSourceDocks(QMainWindow *main)
{
	for (const char *id : {PROPERTIES_DOCK_ID, FILTERS_DOCK_ID, TRANSFORM_DOCK_ID}) {
		if (QDockWidget *dock = FindDock(main, id))
			dock->setVisible(false);
	}
}
