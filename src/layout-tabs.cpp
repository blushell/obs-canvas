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

#include "layout-tabs.hpp"

#include <obs-module.h>
#include <obs-frontend-api.h>
#include <plugin-support.h>
#include <util/platform.h>

#include <QAction>
#include <QDockWidget>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QScreen>
#include <QTimer>
#include <QUuid>

#include <algorithm>
#include <utility>

static const char *LIVE_ID = "live";
static const char *BUILD_ID = "build";

// Pill look for the layout buttons. palette() colours come from the active OBS
// theme, so the selected pill uses the theme's highlight colour.
#define PILL_STYLE                                                                                 \
	"QTabBar { background: transparent; }"                                                     \
	"QTabBar::tab {"                                                                           \
	"  background: palette(button); color: palette(button-text);"                              \
	"  border: 1px solid palette(mid); border-radius: 13px;"                                   \
	"  min-height: 24px; padding: 1px 14px; margin: 3px;"                                      \
	"}"                                                                                        \
	"QTabBar::tab:hover { border-color: palette(highlight); }"                                 \
	"QTabBar::tab:selected {"                                                                  \
	"  background: palette(highlight); color: palette(highlighted-text);"                      \
	"  border-color: palette(highlight);"                                                      \
	"}"                                                                                        \
	"QTabBar::tab:west, QTabBar::tab:east { min-height: 0; min-width: 24px; padding: 14px 1px; }" \
	"QTabBar::tear { width: 0; border: none; }"

#define ADD_BUTTON_STYLE                                                             \
	"QToolButton {"                                                              \
	"  background: transparent; color: palette(button-text);"                    \
	"  border: 1px dashed palette(mid); border-radius: 13px;"                    \
	"  min-width: 26px; max-width: 26px; min-height: 26px; max-height: 26px;"    \
	"  padding: 0; margin: 3px;"                                                 \
	"}"                                                                          \
	"QToolButton:hover { border-style: solid; border-color: palette(highlight); }"

static inline QString T(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

// Draws an emoji into an icon so it can be used as a tab icon.
static QIcon EmojiIcon(const QString &emoji, const QColor &color)
{
	QPixmap pixmap(32, 32);
	pixmap.fill(Qt::transparent);
	QPainter painter(&pixmap);
	QFont font = painter.font();
	font.setPixelSize(26);
	painter.setFont(font);
	painter.setPen(color);
	painter.drawText(pixmap.rect(), Qt::AlignCenter, emoji);
	return QIcon(pixmap);
}

static QString BuiltInEmoji(const QString &id)
{
	if (id == LIVE_ID)
		return QString::fromUtf8("\xF0\x9F\x93\xA1"); // 📡
	if (id == BUILD_ID)
		return QString::fromUtf8("\xF0\x9F\x94\xA8"); // 🔨
	return QString();
}

static QString BuiltInName(const QString &id)
{
	if (id == LIVE_ID)
		return T("Live");
	if (id == BUILD_ID)
		return T("Build");
	return id;
}

/* ------------------------------------------------------------------------- */

LayoutToolBar::LayoutToolBar(QTabBar *tabs_, QWidget *parent) : QToolBar(parent), tabs(tabs_)
{
	connect(this, &QToolBar::orientationChanged, this, [this] { UpdateTabShape(); });
	connect(this, &QToolBar::topLevelChanged, this, [this] { UpdateTabShape(); });
}

void LayoutToolBar::UpdateTabShape()
{
	auto mainWindow = qobject_cast<QMainWindow *>(parentWidget());
	Qt::ToolBarArea area = mainWindow ? mainWindow->toolBarArea(this) : Qt::TopToolBarArea;

	QTabBar::Shape shape;
	if (orientation() == Qt::Vertical)
		shape = area == Qt::RightToolBarArea ? QTabBar::RoundedEast : QTabBar::RoundedWest;
	else
		shape = area == Qt::BottomToolBarArea ? QTabBar::RoundedSouth : QTabBar::RoundedNorth;

	if (tabs->shape() != shape)
		tabs->setShape(shape);
}

void LayoutToolBar::resizeEvent(QResizeEvent *event)
{
	UpdateTabShape();
	QToolBar::resizeEvent(event);
}

/* ------------------------------------------------------------------------- */

LayoutTabs::LayoutTabs(QMainWindow *mainWindow) : QObject(mainWindow), main(mainWindow)
{
	tabBar = new QTabBar();
	tabBar->setObjectName(QStringLiteral("CanvasDocksLayoutTabs"));
	tabBar->setMovable(true);
	tabBar->setExpanding(false);
	tabBar->setDrawBase(false);
	tabBar->setElideMode(Qt::ElideNone);
	tabBar->setUsesScrollButtons(false);
	tabBar->setContextMenuPolicy(Qt::CustomContextMenu);
	tabBar->setStyleSheet(QStringLiteral(PILL_STYLE));

	toolBar = new LayoutToolBar(tabBar, main);
	// The object name lets QMainWindow save and restore the toolbar position.
	toolBar->setObjectName(QStringLiteral("CanvasDocksToolbar"));
	toolBar->setWindowTitle(T("ToolbarTitle"));
	toolBar->setFloatable(false);
	toolBar->addWidget(tabBar);

	QAction *addAction = toolBar->addAction(QStringLiteral("+"), this, &LayoutTabs::AddLayout);
	addAction->setToolTip(T("AddLayout"));
	if (QWidget *addButton = toolBar->widgetForAction(addAction)) {
		addButton->setObjectName(QStringLiteral("CanvasDocksAddButton"));
		addButton->setStyleSheet(QStringLiteral(ADD_BUTTON_STYLE));
	}

	main->addToolBar(Qt::TopToolBarArea, toolBar);

	connect(tabBar, &QTabBar::currentChanged, this, &LayoutTabs::OnCurrentChanged);
	connect(tabBar, &QTabBar::customContextMenuRequested, this, &LayoutTabs::OnContextMenu);
	connect(tabBar, &QTabBar::tabMoved, this, [this] { Save(); });
}

QString LayoutTabs::ConfigPath() const
{
	char *dir = obs_module_config_path("");
	if (dir) {
		os_mkdirs(dir);
		bfree(dir);
	}
	char *path = obs_module_config_path("layouts.json");
	QString result = QString::fromUtf8(path ? path : "");
	bfree(path);
	return result;
}

int LayoutTabs::IndexOf(const QString &id) const
{
	for (int i = 0; i < tabBar->count(); i++) {
		if (tabBar->tabData(i).toString() == id)
			return i;
	}
	return -1;
}

QString LayoutTabs::IdAt(int index) const
{
	if (index < 0 || index >= tabBar->count())
		return QString();
	return tabBar->tabData(index).toString();
}

int LayoutTabs::AddTabToBar(const LayoutTab &tab, int index)
{
	tabs.insert(tab.id, tab);
	QSignalBlocker block(tabBar);
	int i = index < 0 ? tabBar->addTab(QString()) : tabBar->insertTab(index, QString());
	tabBar->setTabData(i, tab.id);
	UpdateTabLook(i);
	return i;
}

void LayoutTabs::UpdateTabLook(int index)
{
	auto it = tabs.find(IdAt(index));
	if (it == tabs.end())
		return;
	const LayoutTab &tab = it.value();

	if (!tab.builtIn) {
		tabBar->setTabText(index, tab.name);
		tabBar->setTabIcon(index, QIcon());
		tabBar->setTabToolTip(index, tab.name);
		return;
	}

	QString name = BuiltInName(tab.id);
	QString emoji = BuiltInEmoji(tab.id);
	tabBar->setTabToolTip(index, name);
	switch (tab.display) {
	case TabDisplay::IconOnly:
		tabBar->setTabIcon(index, QIcon());
		tabBar->setTabText(index, emoji);
		break;
	case TabDisplay::TextOnly:
		tabBar->setTabIcon(index, QIcon());
		tabBar->setTabText(index, name);
		break;
	default:
		tabBar->setTabIcon(index, EmojiIcon(emoji, tabBar->palette().color(QPalette::Text)));
		tabBar->setTabText(index, name);
		break;
	}
}

/* ------------------------------------------------------------------------- */
/* Loading and saving                                                        */

void LayoutTabs::Load()
{
	if (loaded)
		return;

	QString path = ConfigPath();
	obs_data_t *data = obs_data_create_from_json_file_safe(path.toUtf8().constData(), "bak");

	{
		QSignalBlocker block(tabBar);
		while (tabBar->count())
			tabBar->removeTab(0);
	}
	tabs.clear();

	QString selectId;

	if (data) {
		obs_data_set_default_bool(data, "auto_save", true);
		autoSave = obs_data_get_bool(data, "auto_save");
		selectId = QString::fromUtf8(obs_data_get_string(data, "current"));

		obs_data_array_t *arr = obs_data_get_array(data, "tabs");
		size_t count = obs_data_array_count(arr);
		for (size_t i = 0; i < count; i++) {
			obs_data_t *item = obs_data_array_item(arr, i);
			LayoutTab tab;
			tab.id = QString::fromUtf8(obs_data_get_string(item, "id"));
			tab.name = QString::fromUtf8(obs_data_get_string(item, "name"));
			tab.builtIn = tab.id == LIVE_ID || tab.id == BUILD_ID;
			tab.display = static_cast<TabDisplay>(obs_data_get_int(item, "display"));
			tab.state = QByteArray::fromBase64(QByteArray(obs_data_get_string(item, "state")));
			obs_data_release(item);

			if (tab.id.isEmpty() || tabs.contains(tab.id))
				continue;
			if (!tab.builtIn && tab.name.isEmpty())
				tab.name = T("User");
			AddTabToBar(tab);
		}
		obs_data_array_release(arr);
		obs_data_release(data);
		obs_log(LOG_INFO, "loaded %d layout tabs", tabBar->count());
	}

	// The two built-in tabs always exist, at the front unless the user moved them.
	if (!tabs.contains(BUILD_ID)) {
		LayoutTab build;
		build.id = BUILD_ID;
		build.builtIn = true;
		AddTabToBar(build, 0);
	}
	if (!tabs.contains(LIVE_ID)) {
		LayoutTab live;
		live.id = LIVE_ID;
		live.builtIn = true;
		AddTabToBar(live, 0);
	}

	bool firstRun = !data;
	if (firstRun) {
		// First run: the current OBS layout becomes the starting Build layout,
		// so nothing on screen moves when the plugin is installed.
		tabs[BUILD_ID].state = main->saveState();
		selectId = BUILD_ID;
	}

	if (IndexOf(selectId) < 0)
		selectId = IdAt(0);

	loaded = true;

	// OBS has already restored the dock layout it saved on exit, which is the
	// active tab's layout when auto-save is on, so it only needs re-applying
	// when auto-save is off (the tab then holds the last manually saved layout).
	SelectTab(selectId, !autoSave);

	if (firstRun)
		Save();
}

void LayoutTabs::Save()
{
	if (!loaded)
		return;

	obs_data_t *data = obs_data_create();
	obs_data_set_bool(data, "auto_save", autoSave);
	obs_data_set_string(data, "current", currentId.toUtf8().constData());

	obs_data_array_t *arr = obs_data_array_create();
	for (int i = 0; i < tabBar->count(); i++) {
		auto it = tabs.find(IdAt(i));
		if (it == tabs.end())
			continue;
		const LayoutTab &tab = it.value();
		obs_data_t *item = obs_data_create();
		obs_data_set_string(item, "id", tab.id.toUtf8().constData());
		obs_data_set_string(item, "name", tab.name.toUtf8().constData());
		obs_data_set_int(item, "display", static_cast<int>(tab.display));
		obs_data_set_string(item, "state", tab.state.toBase64().constData());
		obs_data_array_push_back(arr, item);
		obs_data_release(item);
	}
	obs_data_set_array(data, "tabs", arr);
	obs_data_array_release(arr);

	QString path = ConfigPath();
	if (!obs_data_save_json_pretty_safe(data, path.toUtf8().constData(), "tmp", "bak"))
		obs_log(LOG_WARNING, "failed to save %s", path.toUtf8().constData());
	obs_data_release(data);
}

void LayoutTabs::CaptureCurrent(bool force)
{
	if (!loaded || switching || (!autoSave && !force))
		return;
	auto it = tabs.find(currentId);
	if (it == tabs.end())
		return;
	it->state = main->saveState();
}

/* ------------------------------------------------------------------------- */
/* Switching                                                                 */

void LayoutTabs::SelectTab(const QString &id, bool apply)
{
	int index = IndexOf(id);
	if (index < 0)
		return;
	{
		QSignalBlocker block(tabBar);
		tabBar->setCurrentIndex(index);
	}
	currentId = id;
	if (apply)
		ApplyLayout(id);
}

void LayoutTabs::OnCurrentChanged(int index)
{
	if (!loaded || switching)
		return;

	QString newId = IdAt(index);
	if (newId.isEmpty() || newId == currentId)
		return;

	// Remember how the tab we're leaving looked.
	CaptureCurrent(false);
	currentId = newId;
	ApplyLayout(newId);
	Save();
}

void LayoutTabs::ApplyLayout(const QString &id)
{
	auto it = tabs.find(id);
	if (it == tabs.end())
		return;

	switching = true;
	if (!it->state.isEmpty()) {
		main->restoreState(it->state);
	} else if (it->builtIn) {
		ApplyDefault(id);
		it->state = main->saveState();
	} else {
		// A new tab without a saved layout starts from what is on screen now.
		it->state = main->saveState();
	}
	switching = false;

	FixMaximizedGeometry();
	toolBar->UpdateTabShape();
}

// Default layouts for the built-in tabs. They only touch the standard OBS docks
// and leave docks from other plugins and custom browser docks where they are.
//   Build: every standard OBS dock visible, for setting up scenes and sources.
//   Live:  scenes, audio mixer and controls; sources and transitions hidden.
void LayoutTabs::ApplyDefault(const QString &id)
{
	struct DockRule {
		const char *name;
		bool live;
		bool build;
	};
	static const DockRule rules[] = {
		{"scenesDock", true, true},       {"sourcesDock", false, true}, {"mixerDock", true, true},
		{"transitionsDock", false, true}, {"controlsDock", true, true},
	};

	bool live = id == LIVE_ID;
	for (const DockRule &rule : rules) {
		auto dock = main->findChild<QDockWidget *>(QString::fromUtf8(rule.name));
		if (!dock)
			continue;
		bool show = live ? rule.live : rule.build;
		if (show) {
			if (dock->isFloating())
				dock->setFloating(false);
			dock->setVisible(true);
		} else {
			dock->setVisible(false);
		}
	}

	if (auto stats = main->findChild<QDockWidget *>(QStringLiteral("statsDock")))
		stats->setVisible(false);
}

void LayoutTabs::FixMaximizedGeometry()
{
#ifdef _WIN32
	// restoreState() can leave a maximized window slightly off-screen on Windows.
	if (main->isMaximized() && main->screen()) {
		QRect available = main->screen()->availableGeometry();
		if (main->geometry() != available) {
			main->setGeometry(available);
			main->showMaximized();
		}
	}
#endif
}

/* ------------------------------------------------------------------------- */
/* Adding, renaming, removing                                                */

bool LayoutTabs::NameInUse(const QString &name, const QString &ignoreId) const
{
	for (auto it = tabs.cbegin(); it != tabs.cend(); ++it) {
		if (it.key() == ignoreId)
			continue;
		QString other = it->builtIn ? BuiltInName(it->id) : it->name;
		if (other.compare(name, Qt::CaseInsensitive) == 0)
			return true;
	}
	return false;
}

bool LayoutTabs::AskForName(const QString &title, QString &name, const QString &ignoreId)
{
	for (;;) {
		bool ok = false;
		QString text = QInputDialog::getText(main, title, T("LayoutName"), QLineEdit::Normal, name, &ok);
		if (!ok)
			return false;
		text = text.trimmed();
		if (text.isEmpty())
			continue;
		if (NameInUse(text, ignoreId)) {
			QMessageBox::warning(main, title, T("NameInUse"));
			name = text;
			continue;
		}
		name = text;
		return true;
	}
}

void LayoutTabs::AddLayout()
{
	if (!loaded)
		return;

	QString name = T("NewLayout");
	if (!AskForName(T("AddLayout"), name))
		return;

	// Save the layout we're leaving before the new tab copies the screen.
	CaptureCurrent(false);

	LayoutTab tab;
	tab.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
	tab.name = name;
	tab.state = main->saveState();
	AddTabToBar(tab);
	SelectTab(tab.id, false);
	Save();
}

void LayoutTabs::DuplicateTab(const QString &id)
{
	auto it = tabs.find(id);
	if (it == tabs.end())
		return;

	// Duplicating the active tab copies what is on screen right now.
	if (id == currentId)
		CaptureCurrent(true);

	QString baseName = it->builtIn ? BuiltInName(it->id) : it->name;
	QString name = QString(T("CopyOf")).arg(baseName);
	if (!AskForName(T("Duplicate"), name))
		return;

	LayoutTab copy;
	copy.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
	copy.name = name;
	copy.state = tabs.value(id).state;
	AddTabToBar(copy, IndexOf(id) + 1);
	SelectTab(copy.id, true);
	Save();
}

void LayoutTabs::RenameTab(const QString &id)
{
	auto it = tabs.find(id);
	if (it == tabs.end() || it->builtIn)
		return;

	QString name = it->name;
	if (!AskForName(T("Rename"), name, id))
		return;

	it->name = name;
	UpdateTabLook(IndexOf(id));
	Save();
}

void LayoutTabs::RemoveTab(const QString &id)
{
	auto it = tabs.find(id);
	if (it == tabs.end() || it->builtIn)
		return;

	auto answer = QMessageBox::question(main, T("Remove"), QString(T("RemoveConfirm")).arg(it->name));
	if (answer != QMessageBox::Yes)
		return;

	int index = IndexOf(id);
	bool wasCurrent = id == currentId;
	tabs.erase(it);

	{
		QSignalBlocker block(tabBar);
		tabBar->removeTab(index);
	}

	if (wasCurrent) {
		// Switch to the neighbouring tab without saving over it.
		currentId.clear();
		SelectTab(IdAt(std::min(index, tabBar->count() - 1)), true);
	}
	Save();
}

void LayoutTabs::ResetTab(const QString &id)
{
	auto it = tabs.find(id);
	if (it == tabs.end() || !it->builtIn)
		return;

	auto answer = QMessageBox::question(main, T("Reset"), QString(T("ResetConfirm")).arg(BuiltInName(id)));
	if (answer != QMessageBox::Yes)
		return;

	it->state.clear();
	if (id == currentId) {
		ApplyLayout(id);
	}
	Save();
}

/* ------------------------------------------------------------------------- */
/* Context menu                                                              */

void LayoutTabs::OnContextMenu(const QPoint &pos)
{
	if (!loaded)
		return;

	int index = tabBar->tabAt(pos);
	QString id = index >= 0 ? IdAt(index) : currentId;
	auto it = tabs.find(id);
	if (it == tabs.end())
		return;
	const bool builtIn = it->builtIn;
	const bool isCurrent = id == currentId;

	QMenu menu;

	if (isCurrent) {
		menu.addAction(T("SaveLayoutNow"), this, [this] {
			CaptureCurrent(true);
			Save();
		});
	}

	if (builtIn) {
		QMenu *showAs = menu.addMenu(T("ShowAs"));
		const std::pair<TabDisplay, const char *> displays[] = {
			{TabDisplay::IconAndText, "IconAndText"},
			{TabDisplay::IconOnly, "IconOnly"},
			{TabDisplay::TextOnly, "TextOnly"},
		};
		for (const auto &d : displays) {
			QAction *a = showAs->addAction(T(d.second));
			a->setCheckable(true);
			a->setChecked(it->display == d.first);
			TabDisplay display = d.first;
			connect(a, &QAction::triggered, this, [this, id, display] {
				auto t = tabs.find(id);
				if (t == tabs.end())
					return;
				t->display = display;
				UpdateTabLook(IndexOf(id));
				Save();
			});
		}
		menu.addAction(T("ResetToDefault"), this, [this, id] { ResetTab(id); });
	} else {
		menu.addAction(T("Rename"), this, [this, id] { RenameTab(id); });
	}

	menu.addAction(T("Duplicate"), this, [this, id] { DuplicateTab(id); });

	if (!builtIn) {
		menu.addAction(T("Remove"), this, [this, id] { RemoveTab(id); });
	}

	menu.addSeparator();
	menu.addAction(T("AddLayout"), this, &LayoutTabs::AddLayout);

	QAction *autoSaveAction = menu.addAction(T("AutoSave"));
	autoSaveAction->setCheckable(true);
	autoSaveAction->setChecked(autoSave);
	connect(autoSaveAction, &QAction::toggled, this, [this](bool checked) {
		autoSave = checked;
		Save();
	});

	menu.exec(tabBar->mapToGlobal(pos));
}
