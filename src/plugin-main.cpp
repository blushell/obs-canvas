/*
OBS Canvas Docks
Copyright (C) 2026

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

#include <obs-module.h>
#include <obs-frontend-api.h>
#include <plugin-support.h>

#include <QMainWindow>
#include <QPointer>

#include "connect-docks.hpp"
#include "layout-tabs.hpp"
#include "main-canvas.hpp"
#include "source-docks.hpp"

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE(PLUGIN_NAME, "en-US")

// Owned by the OBS main window; QPointer clears itself when Qt deletes it.
static QPointer<LayoutTabs> layoutTabs;

static void frontend_event(enum obs_frontend_event event, void *)
{
	SourceDocksFrontendEvent(event);
	ConnectDocksFrontendEvent(event);

	if (!layoutTabs)
		return;

	switch (event) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
		layoutTabs->Load();
		layoutTabs->SetStudioModeChecked(obs_frontend_preview_program_mode_active());
		layoutTabs->UpdatePluginButtons();
		layoutTabs->UpdateSceneName();
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING:
		layoutTabs->SceneCollectionChanging();
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		layoutTabs->SceneCollectionChanged();
		layoutTabs->UpdatePluginButtons();
		layoutTabs->UpdateSceneName();
		break;
	case OBS_FRONTEND_EVENT_SCENE_CHANGED:
		layoutTabs->UpdateSceneName();
		break;
	case OBS_FRONTEND_EVENT_THEME_CHANGED:
		layoutTabs->ThemeChanged();
		break;
	case OBS_FRONTEND_EVENT_STUDIO_MODE_ENABLED:
		layoutTabs->SetStudioModeChecked(true);
		break;
	case OBS_FRONTEND_EVENT_STUDIO_MODE_DISABLED:
		layoutTabs->SetStudioModeChecked(false);
		break;
	case OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN:
		// Comes just before EXIT; plugins start stopping their outputs from here on,
		// which mustn't be remembered as "backtrack turned off".
		layoutTabs->PrepareExit();
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		layoutTabs->PrepareExit();
		// The layout itself was captured in the save callback, which runs
		// before OBS removes its browser docks. Here we only write the file.
		layoutTabs->Save();
		layoutTabs->ReleaseHotkeys();
		layoutTabs = nullptr;
		break;
	default:
		break;
	}
}

static void save_callback(obs_data_t *, bool saving, void *)
{
	if (!saving || !layoutTabs || !layoutTabs->IsLoaded())
		return;
	layoutTabs->CaptureCurrent(false);
	layoutTabs->Save();
}

const char *obs_module_name(void)
{
	return obs_module_text("PluginName");
}

const char *obs_module_description(void)
{
	return obs_module_text("PluginDescription");
}

bool obs_module_load(void)
{
	auto mainWindow = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	if (!mainWindow) {
		obs_log(LOG_ERROR, "main window not available, not loading");
		return false;
	}

	// Has to happen now, before OBS restores its saved dock layout, so the
	// canvas dock gets its saved position back on every start.
	SetupMainCanvasDock(mainWindow);
	CreateSourceDocks(mainWindow);
	CreateConnectDocks(mainWindow);

	layoutTabs = new LayoutTabs(mainWindow);

	obs_frontend_add_event_callback(frontend_event, nullptr);
	obs_frontend_add_save_callback(save_callback, nullptr);

	obs_log(LOG_INFO, "plugin loaded successfully (version %s)", PLUGIN_VERSION);
	return true;
}

// obs-websocket registers its API while loading, so vendor requests go in after every module has loaded.
void obs_module_post_load(void)
{
	if (layoutTabs)
		layoutTabs->RegisterWebsocketRequests();
}

void obs_module_unload(void)
{
	obs_frontend_remove_save_callback(save_callback, nullptr);
	obs_frontend_remove_event_callback(frontend_event, nullptr);
	layoutTabs = nullptr;
	obs_log(LOG_INFO, "plugin unloaded");
}
