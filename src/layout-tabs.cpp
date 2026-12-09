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
#include "main-canvas.hpp"
#include "connect-docks.hpp"
#include "source-docks.hpp"

#include <obs-module.h>
#include <obs-frontend-api.h>
#include <plugin-support.h>
#include <util/platform.h>

#include <QAction>
#include <QApplication>
#include <QDockWidget>
#include <QAbstractButton>
#include <QEvent>
#include <QFrame>
#include <QHash>
#include <QPainter>
#include <QPixmap>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QTimer>
#include <QToolButton>
#include <QUuid>

#include <algorithm>
#include <utility>

static const char *LIVE_ID = "live";
static const char *BUILD_ID = "build";

// Size of the emoji drawn on each tab, in logical pixels.
static const int kTabEmojiSize = 20;

static inline QString T(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

// Blends two colours; t = 0 gives a, t = 1 gives b.
static QColor Mix(const QColor &a, const QColor &b, double t)
{
	return QColor::fromRgbF(float(a.redF() * (1 - t) + b.redF() * t), float(a.greenF() * (1 - t) + b.greenF() * t),
				float(a.blueF() * (1 - t) + b.blueF() * t));
}

static QString Css(const QColor &c)
{
	return c.name(QColor::HexRgb);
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
	tabBar->setIconSize(QSize(kTabEmojiSize, kTabEmojiSize));
	tabBar->setContextMenuPolicy(Qt::CustomContextMenu);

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
		this->addButton = addButton;
	}

	// Push the studio mode and settings buttons to the far end of the bar.
	auto spacer = new QWidget(toolBar);
	spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	toolBar->addWidget(spacer);

	// Settings buttons for Aitum's Vertical and Multistream plugins. They stay
	// hidden unless that plugin's dock exists (see UpdatePluginButtons).
	verticalButton = new QToolButton(toolBar);
	verticalButton->setObjectName(QStringLiteral("CanvasDocksVerticalButton"));
	verticalButton->setText(QString::fromUtf8("\xF0\x9F\x93\xB1")); // 📱
	verticalButton->setToolTip(T("VerticalSettings"));
	verticalButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
	connect(verticalButton, &QToolButton::clicked, this, [this] { OpenPluginSettings(VERTICAL_DOCK_ID); });
	verticalAction = toolBar->addWidget(verticalButton);

	multistreamButton = new QToolButton(toolBar);
	multistreamButton->setObjectName(QStringLiteral("CanvasDocksMultistreamButton"));
	multistreamButton->setText(QString::fromUtf8("\xF0\x9F\x8C\x90")); // 🌐
	multistreamButton->setToolTip(T("MultistreamSettings"));
	multistreamButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
	connect(multistreamButton, &QToolButton::clicked, this, [this] { OpenPluginSettings(MULTISTREAM_DOCK_ID); });
	multistreamAction = toolBar->addWidget(multistreamButton);

	// Divider line between the plugin buttons and studio mode / settings.
	divider = new QFrame(toolBar);
	divider->setObjectName(QStringLiteral("CanvasDocksDivider"));
	divider->setFixedSize(13, 40);
	dividerAction = toolBar->addWidget(divider);

	verticalAction->setVisible(false);
	multistreamAction->setVisible(false);
	dividerAction->setVisible(false);

	studioButton = new QToolButton(toolBar);
	studioButton->setObjectName(QStringLiteral("CanvasDocksStudioModeButton"));
	studioButton->setText(QString::fromUtf8("\xF0\x9F\x8E\xAC ") + T("StudioMode")); // 🎬
	studioButton->setToolTip(T("StudioModeTooltip"));
	studioButton->setCheckable(true);
	studioButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
	connect(studioButton, &QToolButton::clicked, this,
		[](bool checked) { obs_frontend_set_preview_program_mode(checked); });
	toolBar->addWidget(studioButton);

	settingsButton = new QToolButton(toolBar);
	settingsButton->setObjectName(QStringLiteral("CanvasDocksSettingsButton"));
	settingsButton->setText(QString::fromUtf8("\xE2\x9A\x99\xEF\xB8\x8F ") + T("Settings")); // ⚙️
	settingsButton->setToolTip(T("Settings"));
	settingsButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
	connect(settingsButton, &QToolButton::clicked, this, [this] {
		// Same as File > Settings in OBS.
		QMetaObject::invokeMethod(main, "on_action_Settings_triggered", Qt::QueuedConnection);
	});
	toolBar->addWidget(settingsButton);

	main->addToolBar(Qt::TopToolBarArea, toolBar);

	// Re-colour the pills whenever the OBS theme (and with it the palette) changes.
	tabBar->installEventFilter(this);
	ApplyPillStyle();

	// When the window is resized the empty space left by the main canvas grows;
	// give it back to the docks shortly after resizing stops.
	fillTimer = new QTimer(this);
	fillTimer->setSingleShot(true);
	fillTimer->setInterval(150);
	connect(fillTimer, &QTimer::timeout, this, [this] { FillCentralWidget(main); });
	main->installEventFilter(this);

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

// Renders an emoji as a crisp icon. Tab text can only have one size, so the emoji
// is shown as the tab's icon to make it bigger than the (bold) label.
static QIcon EmojiIcon(const QString &emoji)
{
	static QHash<QString, QIcon> cache;
	auto cached = cache.constFind(emoji);
	if (cached != cache.constEnd())
		return cached.value();

	QIcon icon;
	for (int scale : {1, 2, 3}) {
		const int px = kTabEmojiSize * scale;
		QPixmap pixmap(px, px);
		pixmap.fill(Qt::transparent);
		QPainter painter(&pixmap);
		painter.setRenderHint(QPainter::Antialiasing);
		painter.setRenderHint(QPainter::TextAntialiasing);
		QFont font = painter.font();
		font.setPixelSize(int(px * 0.82));
		painter.setFont(font);
		painter.setPen(QApplication::palette().color(QPalette::WindowText));
		painter.drawText(QRect(0, 0, px, px), Qt::AlignCenter, emoji);
		painter.end();
		pixmap.setDevicePixelRatio(scale);
		icon.addPixmap(pixmap);
	}
	cache.insert(emoji, icon);
	return icon;
}

// Splits a leading emoji (e.g. "📱 Vertical") off a tab name.
static void SplitLeadingEmoji(const QString &name, QString &emoji, QString &label)
{
	emoji.clear();
	label = name;
	if (name.isEmpty())
		return;

	const char32_t first = QStringView(name).toUcs4().value(0);
	const auto category = QChar::category(first);
	if (first < 0x2100 || (category != QChar::Symbol_Other && category != QChar::Symbol_Math))
		return;

	// Take the whole first symbol, including variation selectors / joiners / modifiers.
	int end = QChar::requiresSurrogates(first) ? 2 : 1;
	while (end < name.size()) {
		const char16_t c = name.at(end).unicode();
		if (c == 0xFE0F || c == 0x200D || c == 0x20E3) {
			end++;
			if (c == 0x200D && end < name.size()) // joined emoji: take the next symbol too
				end += QChar::isHighSurrogate(name.at(end).unicode()) ? 2 : 1;
		} else if (QChar::isHighSurrogate(c) && end + 1 < name.size()) {
			const char32_t next = QChar::surrogateToUcs4(c, name.at(end + 1).unicode());
			if (next >= 0x1F3FB && next <= 0x1F3FF) // skin tone
				end += 2;
			else
				break;
		} else {
			break;
		}
	}
	emoji = name.left(end);
	label = name.mid(end).trimmed();
}

void LayoutTabs::UpdateTabLook(int index)
{
	auto it = tabs.find(IdAt(index));
	if (it == tabs.end())
		return;
	const LayoutTab &tab = it.value();

	QString emoji, label;
	if (tab.builtIn) {
		emoji = BuiltInEmoji(tab.id);
		label = BuiltInName(tab.id);
		if (tab.display == TabDisplay::IconOnly)
			label.clear();
		else if (tab.display == TabDisplay::TextOnly)
			emoji.clear();
	} else {
		SplitLeadingEmoji(tab.name, emoji, label);
	}

	tabBar->setTabToolTip(index, tab.builtIn ? BuiltInName(tab.id) : tab.name);
	tabBar->setTabIcon(index, emoji.isEmpty() ? QIcon() : EmojiIcon(emoji));
	tabBar->setTabText(index, label);
}

// Builds the pill style from the current theme's palette: the selected pill
// uses the theme's highlight colour, the rest are blends of its window and text
// colours so they always stand out from the toolbar background.
void LayoutTabs::ApplyPillStyle()
{
	// Use the application palette (set by the OBS theme). The toolbar's own palette
	// can't be used: themes give QToolBar a transparent background, which turns
	// its Window colour into transparent black.
	QPalette pal = QApplication::palette();
	QColor bg = pal.color(QPalette::Window);
	QColor fg = pal.color(QPalette::WindowText);
	QColor hl = pal.color(QPalette::Highlight);
	QColor hlText = pal.color(QPalette::HighlightedText);

	// Look modelled on Aitum Stream Suite's toolbar: filled, rounded rectangles with
	// no border, the selected layout in the theme's highlight colour.
	const QString button = Css(Mix(bg, fg, 0.12));
	const QString buttonHover = Css(Mix(bg, fg, 0.18));
	const QString buttonPressed = Css(Mix(bg, fg, 0.24));
	const QString text = Css(Mix(bg, fg, 0.92));

	QString tabs = QStringLiteral("QTabBar { background: transparent; border: none; }"
				      "QTabBar::tab {"
				      "  background: %1; color: %2; border: none; border-radius: 5px;"
				      "  min-width: 0px; margin: 4px 4px; font-weight: bold;"
				      "}"
				      "QTabBar::tab:top, QTabBar::tab:bottom { height: 32px; padding: 0px 16px; }"
				      "QTabBar::tab:left, QTabBar::tab:right { width: 32px; padding: 16px 0px; }"
				      "QTabBar::tab:hover { background: %3; color: %4; }"
				      "QTabBar::tab:selected { background: %5; color: %6; }"
				      "QTabBar::tab:selected:hover { background: %7; }")
			       .arg(button, text, buttonHover, Css(fg), Css(hl), Css(hlText), Css(hl.lighter(112)));

	if (tabs != lastPillStyle) {
		lastPillStyle = tabs;
		tabBar->setStyleSheet(tabs);
	}

	// Square buttons: "+" and the Vertical / Multistream settings buttons.
	QString square = QStringLiteral("QToolButton {"
					"  background: %1; color: %2; border: none; border-radius: 5px;"
					"  padding: 0px; margin: 4px;"
					"  min-width: 32px; max-width: 32px; min-height: 32px; max-height: 32px;"
					"  font-size: 16px;"
					"}"
					"QToolButton:hover { background: %3; color: %4; }"
					"QToolButton:pressed { background: %5; }")
				 .arg(button, text, buttonHover, Css(fg), buttonPressed);
	for (QWidget *widget : {addButton.data(), static_cast<QWidget *>(verticalButton.data()),
				static_cast<QWidget *>(multistreamButton.data())}) {
		if (widget && square != widget->styleSheet())
			widget->setStyleSheet(square);
	}

	// Labelled buttons: Studio Mode (checkable) and Settings.
	QString labelled = QStringLiteral("QToolButton {"
					  "  background: %1; color: %2; border: none; border-radius: 5px;"
					  "  padding: 0px 14px; margin: 4px;"
					  "  min-height: 32px; max-height: 32px;"
					  "}"
					  "QToolButton:hover { background: %3; color: %4; }"
					  "QToolButton:pressed { background: %5; }"
					  "QToolButton:checked { background: %6; color: %7; }"
					  "QToolButton:checked:hover { background: %8; }")
				   .arg(button, text, buttonHover, Css(fg), buttonPressed, Css(hl), Css(hlText),
					Css(hl.lighter(112)));
	for (QToolButton *widget : {studioButton.data(), settingsButton.data()}) {
		if (widget && labelled != widget->styleSheet())
			widget->setStyleSheet(labelled);
	}

	if (divider) {
		QString line = QStringLiteral("QFrame#CanvasDocksDivider { background: transparent; border: none;"
					      " border-left: 1px solid %1; margin: 8px 6px; }")
				       .arg(Css(Mix(bg, fg, 0.22)));
		if (line != divider->styleSheet())
			divider->setStyleSheet(line);
	}
}

// Shows a plugin's settings button only while that plugin's dock exists.
void LayoutTabs::UpdatePluginButtons()
{
	bool vertical = main->findChild<QDockWidget *>(QStringLiteral(VERTICAL_DOCK_ID)) != nullptr;
	bool multistream = main->findChild<QDockWidget *>(QStringLiteral(MULTISTREAM_DOCK_ID)) != nullptr;
	if (verticalAction)
		verticalAction->setVisible(vertical);
	if (multistreamAction)
		multistreamAction->setVisible(multistream);
	if (dividerAction)
		dividerAction->setVisible(vertical || multistream);
}

// Opens a plugin's settings by pressing the settings (gear) button in its own
// dock, so the plugin opens its real settings window, even when the dock is hidden.
void LayoutTabs::OpenPluginSettings(const char *dockId)
{
	auto dock = main->findChild<QDockWidget *>(QString::fromUtf8(dockId));
	QWidget *content = dock ? dock->widget() : nullptr;
	if (!content) {
		UpdatePluginButtons();
		return;
	}

	// Vertical exposes this as a slot on its canvas dock.
	if (content->metaObject()->indexOfMethod("ConfigButtonClicked()") >= 0 &&
	    QMetaObject::invokeMethod(content, "ConfigButtonClicked", Qt::DirectConnection))
		return;

	for (QAbstractButton *button : content->findChildren<QAbstractButton *>()) {
		if (button->property("class").toString() == QStringLiteral("icon-gear") ||
		    button->property("themeID").toString() == QStringLiteral("configIconSmall")) {
			button->click();
			return;
		}
	}
	obs_log(LOG_WARNING, "could not find the settings button in dock %s", dockId);
}

void LayoutTabs::SetStudioModeChecked(bool on)
{
	if (studioButton && studioButton->isChecked() != on)
		studioButton->setChecked(on);
}

bool LayoutTabs::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == main && event->type() == QEvent::Resize && loaded && !switching)
		fillTimer->start();
	if (watched == main && (event->type() == QEvent::ChildAdded || event->type() == QEvent::ChildRemoved))
		if (!pluginCheckPending) {
			pluginCheckPending = true;
			QTimer::singleShot(0, this, [this] {
				pluginCheckPending = false;
				UpdatePluginButtons();
			});
		}
	if (watched == tabBar &&
	    (event->type() == QEvent::ApplicationPaletteChange || event->type() == QEvent::PaletteChange))
		QTimer::singleShot(0, this, [this] { ApplyPillStyle(); });
	return QObject::eventFilter(watched, event);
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
		mainCanvasPlaced = obs_data_get_bool(data, "main_canvas_placed");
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

	// The first time the canvas dock exists, put it at the top so the preview
	// is where people expect it.
	if (!mainCanvasPlaced && MainCanvasDock(main)) {
		ShowMainCanvasDock(main);
		mainCanvasPlaced = true;
		QTimer::singleShot(100, this, [this] { FillCentralWidget(main); });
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
	obs_data_set_bool(data, "main_canvas_placed", mainCanvasPlaced);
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

	toolBar->UpdateTabShape();
	QTimer::singleShot(50, this, [this] { FillCentralWidget(main); });
}

// Default layouts for the built-in tabs. They only touch the standard OBS docks
// and the main canvas dock
// and leave docks from other plugins and custom browser docks where they are.
//   Build: every standard OBS dock visible plus Properties, Transform and Filters.
//   Live:  scenes, Favourite Scenes, audio mixer and controls; sources and transitions hidden.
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

	// Both built-in layouts show the main canvas at the top.
	ShowMainCanvasDock(main);

	// Properties, Transform and Filters are for building scenes.
	if (live) {
		HideSourceDocks(main);
		ShowFavouriteScenesForLive(main);
		ShowConnectDocksForLive(main);
	} else {
		HideFavouriteScenes(main);
		ShowSourceDocksForBuild(main);
		ShowConnectDocksForBuild(main);
	}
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
