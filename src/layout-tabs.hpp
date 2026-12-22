/*
OBS Canvas Docks
Copyright (C) 2026

Dock layout tabs for OBS Studio. The tab-bar behaviour is adapted from the
"dock modes" of Aitum Stream Suite (https://github.com/Aitum/obs-aitum-stream-suite),
which is licensed under the GNU GPL v2.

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

#include <QAction>
#include <QByteArray>
#include <QFrame>
#include <QHash>
#include <QLabel>
#include <QMainWindow>
#include <QPointer>
#include <QString>
#include <QTabBar>
#include <QTimer>
#include <QToolBar>

#include <obs.h>

#include <atomic>
#include <QToolButton>

// Dock ids used by Aitum's Vertical and Multistream plugins.
#define VERTICAL_DOCK_ID "VerticalCanvasDock"
#define MULTISTREAM_DOCK_ID "AitumMultistreamDock"

// How a built-in tab (Live / Build) is drawn in the tab bar.
enum class TabDisplay : int {
	IconAndText = 0,
	IconOnly = 1,
	TextOnly = 2,
};

struct LayoutTab {
	QString id;   // stable identifier: "live", "build" or a generated id for user tabs
	QString name; // display name for user tabs (built-in tabs use the translated name)
	bool builtIn = false;
	TabDisplay display = TabDisplay::IconAndText;
	QByteArray state; // QMainWindow::saveState() of this layout, empty = not saved yet
};

// Toolbar that keeps the tab shape in sync with where the toolbar is docked.
class LayoutToolBar : public QToolBar {
	Q_OBJECT

public:
	LayoutToolBar(QTabBar *tabs, QWidget *parent = nullptr);
	void UpdateTabShape();

protected:
	void resizeEvent(QResizeEvent *event) override;

private:
	QTabBar *tabs;
};

class LayoutTabs : public QObject {
	Q_OBJECT

public:
	explicit LayoutTabs(QMainWindow *mainWindow);
	~LayoutTabs() override { ReleaseHotkeys(); }

	// Reads the saved layouts and fills the tab bar. Call once OBS has finished loading.
	void Load();
	// Writes the layouts to the plugin config file.
	void Save();
	// Stores the main window's current dock layout into the active tab
	// (only when auto-save is on, unless force is set).
	void CaptureCurrent(bool force);
	bool IsLoaded() const { return loaded; }
	// Keeps the studio mode button in step with OBS.
	void SetStudioModeChecked(bool on);
	// Shows the Vertical / Multistream buttons when those plugins are loaded.
	void UpdatePluginButtons();
	// Re-applies colours after an OBS theme change.
	void ThemeChanged() { ApplyPillStyle(); }
	// OBS is shutting down: stop following plugin buttons (they're being torn down).
	void PrepareExit();
	// Stops backtrack before OBS frees the canvas it encodes from, and turns it back on
	// once the new scene collection has loaded.
	void SceneCollectionChanging();
	void SceneCollectionChanged();
	// Shows the current (program) scene's name in the middle of the toolbar.
	void UpdateSceneName();
	// Unregisters the Go Live / End Stream hotkeys and websocket requests (after Save, at exit).
	void ReleaseHotkeys();
	// obs-websocket vendor "obs-canvas-docks": ToggleGoLive, GoLive, EndStream, GetGoLiveState.
	// Call from obs_module_post_load, once obs-websocket has loaded.
	void RegisterWebsocketRequests();
	int LiveOutputs() const { return liveOutputs.load(); }
	// Starts every stopped output, or stops every running one.
	void SetAllStreams(bool start);

private slots:
	void OnCurrentChanged(int index);
	void OnContextMenu(const QPoint &pos);
	void AddLayout();

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	QMainWindow *main;
	QPointer<QWidget> addButton;
	QPointer<QToolButton> studioButton;
	QPointer<QToolButton> settingsButton;
	QPointer<QToolButton> verticalButton;
	QPointer<QToolButton> multistreamButton;
	QPointer<QToolButton> goLiveButton;
	QPointer<QToolButton> backtrackButton;
	QPointer<QFrame> divider;
	QPointer<QWidget> spacer;    // the free space between the tabs and the buttons
	QPointer<QLabel> sceneLabel; // floats over the spacer, centred on the toolbar
	QString sceneName;
	QPointer<QFrame> streamDivider; // between Go Live / Backtrack and the plugin settings buttons
	QAction *verticalAction = nullptr;
	QAction *multistreamAction = nullptr;
	QAction *goLiveAction = nullptr;
	QAction *backtrackAction = nullptr;
	int backtrackState = -1; // -1 unknown, 0 off, 1 on
	// Vertical starts with backtrack off every time, so its on/off state is kept here
	// and switched back on once Vertical has loaded.
	bool backtrackRemembered = false;
	bool backtrackRestorePending = false;
	bool backtrackRestoring = false;
	bool collectionChanging = false;
	bool exiting = false;
	QTimer *liveTimer = nullptr;
	int liveCount = -1;
	// Outputs live, as last seen on the UI thread; read by the hotkeys' thread.
	std::atomic<int> liveOutputs{0};
	// Go Live waits for the main stream before starting outputs that share its encoder.
	QTimer *startWait = nullptr;
	int startWaitedMs = 0;
	obs_hotkey_pair_id goLiveHotkey = OBS_INVALID_HOTKEY_PAIR_ID;
	static bool HotkeyGoLive(void *data, obs_hotkey_pair_id id, obs_hotkey_t *hotkey, bool pressed);
	static bool HotkeyEndStream(void *data, obs_hotkey_pair_id id, obs_hotkey_t *hotkey, bool pressed);
	obs_hotkey_id toggleGoLiveHotkey = OBS_INVALID_HOTKEY_ID;
	static void HotkeyToggleGoLive(void *data, obs_hotkey_id id, obs_hotkey_t *hotkey, bool pressed);
	void *websocketVendor = nullptr;
	void UnregisterWebsocketRequests();
	int goLiveIconGreen = -1; // which emoji the Go Live button shows: -1 none yet, 0 🔴, 1 🟢
	QAction *dividerAction = nullptr;
	QAction *streamDividerAction = nullptr;
	bool pluginCheckPending = false;
	QString lastPillStyle;
	QTimer *fillTimer = nullptr;
	bool mainCanvasPlaced = false;
	QTabBar *tabBar;
	LayoutToolBar *toolBar;
	QHash<QString, LayoutTab> tabs;
	QString currentId;
	bool autoSave = true;
	bool loaded = false;
	bool switching = false;

	QString ConfigPath() const;
	int AddTabToBar(const LayoutTab &tab, int index = -1);
	void UpdateTabLook(int index);
	int IndexOf(const QString &id) const;
	QString IdAt(int index) const;
	void SelectTab(const QString &id, bool apply);
	void ApplyLayout(const QString &id);
	void ApplyDefault(const QString &id);
	void RenameTab(const QString &id);
	void RemoveTab(const QString &id);
	void DuplicateTab(const QString &id);
	void ResetTab(const QString &id);
	bool AskForName(const QString &title, QString &name, const QString &ignoreId = QString());
	bool NameInUse(const QString &name, const QString &ignoreId) const;
	void ApplyPillStyle();
	void OpenPluginSettings(const char *dockId);
	// Go Live / End Stream for every output in Aitum Multistream.
	QList<QAbstractButton *> MultistreamStreamButtons() const;
	void UpdateGoLiveButton();
	void ToggleAllStreams();
	void PressStreamButtons(const QList<QAbstractButton *> &buttons, bool start);
	void StartRemainingOutputs();
	void CancelStartWait();
	// Aitum Vertical's backtrack (always-on replay buffer) switch.
	QList<QAbstractButton *> BacktrackSwitches() const;
	void UpdateBacktrackButton();
	void ToggleBacktrack();
	void UpdateStreamDivider();
	void PositionSceneLabel();
};
