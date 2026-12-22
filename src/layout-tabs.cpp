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
#include <obs.hpp>
#include <obs-frontend-api.h>
#include <plugin-support.h>
#include <util/config-file.h>
#include <util/platform.h>
#include <callback/calldata.h>
#include <callback/proc.h>

#include <QAction>
#include <QApplication>
#include <QDockWidget>
#include <QAbstractButton>
#include <QEvent>
#include <QFrame>
#include <QHash>
#include <QHBoxLayout>
#include <QPainter>
#include <QPen>
#include <QPushButton>
#include <QPixmap>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QTimer>
#include <QToolButton>
#include <QUuid>

#include <algorithm>
#include <cstring>
#include <iterator>
#include <utility>
#include <vector>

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
	spacer = new QWidget(toolBar);
	spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	toolBar->addWidget(spacer);

	// Current scene name, centred on the toolbar (placed by PositionSceneLabel).
	sceneLabel = new QLabel(toolBar);
	sceneLabel->setObjectName(QStringLiteral("CanvasDocksSceneName"));
	sceneLabel->setAlignment(Qt::AlignCenter);
	sceneLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
	sceneLabel->hide();
	toolBar->installEventFilter(this);
	spacer->installEventFilter(this);

	// Go Live / End Stream: starts or stops every output in Aitum Multistream
	// (main stream included). Hidden unless that plugin is loaded.
	goLiveButton = new QToolButton(toolBar);
	goLiveButton->setObjectName(QStringLiteral("CanvasDocksGoLiveButton"));
	goLiveButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	connect(goLiveButton, &QToolButton::clicked, this, [this] { ToggleAllStreams(); });
	goLiveAction = toolBar->addWidget(goLiveButton);
	goLiveAction->setVisible(false);

	// Settings > Hotkeys: Go Live / End Stream (the same key on both toggles).
	goLiveHotkey = obs_hotkey_pair_register_frontend("CanvasDocks.GoLive", obs_module_text("GoLiveHotkey"),
							 "CanvasDocks.EndStream", obs_module_text("EndStreamHotkey"),
							 HotkeyGoLive, HotkeyEndStream, this, this);
	toggleGoLiveHotkey = obs_hotkey_register_frontend(
		"CanvasDocks.ToggleGoLive", obs_module_text("ToggleGoLiveHotkey"), HotkeyToggleGoLive, this);

	// Backtrack on/off for Aitum Vertical: a checkbox with Aitum's backtrack icon.
	// It sits in a holder widget because Qt gives a toolbar's own child buttons the
	// toolbar's icon size, which would shrink the wide checkbox + icon image.
	auto backtrackHolder = new QWidget(toolBar);
	auto holderLayout = new QHBoxLayout(backtrackHolder);
	holderLayout->setContentsMargins(0, 0, 0, 0);
	backtrackButton = new QToolButton(backtrackHolder);
	backtrackButton->setObjectName(QStringLiteral("CanvasDocksBacktrackButton"));
	backtrackButton->setCheckable(true);
	backtrackButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
	backtrackButton->setIconSize(QSize(44, 22));
	holderLayout->addWidget(backtrackButton);
	connect(backtrackButton, &QToolButton::clicked, this, [this] { ToggleBacktrack(); });
	backtrackAction = toolBar->addWidget(backtrackHolder);
	backtrackAction->setVisible(false);

	// Divider between Go Live / Backtrack and the Vertical / Multistream settings buttons.
	streamDivider = new QFrame(toolBar);
	streamDivider->setObjectName(QStringLiteral("CanvasDocksDivider"));
	streamDivider->setFixedSize(13, 40);
	streamDividerAction = toolBar->addWidget(streamDivider);
	streamDividerAction->setVisible(false);

	// Follows outputs started or stopped from the Multistream dock itself.
	liveTimer = new QTimer(this);
	liveTimer->setInterval(1000);
	connect(liveTimer, &QTimer::timeout, this, [this] {
		UpdateSceneName(); // also catches renamed scenes
		UpdateGoLiveButton();
		UpdateBacktrackButton();
		UpdateStreamDivider();
	});
	liveTimer->start();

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

	// Backtrack: like the square buttons, Aitum's blue while on.
	if (backtrackButton) {
		QString bt = QStringLiteral("QToolButton {"
					    "  background: %1; border: none; border-radius: 5px;"
					    "  padding: 0px 9px; margin: 4px; min-height: 32px; max-height: 32px;"
					    "}"
					    "QToolButton:hover { background: %2; }"
					    "QToolButton:pressed { background: %3; }"
					    "QToolButton:checked { background: #1a57ff; }"
					    "QToolButton:checked:hover { background: #3369ff; }")
				     .arg(button, buttonHover, buttonPressed);
		if (bt != backtrackButton->styleSheet()) {
			backtrackButton->setStyleSheet(bt);
			backtrackState = -1; // repaint the checkbox in the new theme colours
			UpdateBacktrackButton();
		}
	}

	// Go Live: bold; red while any output is live.
	if (goLiveButton) {
		QString goLive =
			liveCount > 0
				? QStringLiteral(
					  "QToolButton {"
					  "  background: #d6343a; color: #ffffff; border: none; border-radius: 5px;"
					  "  padding: 0px 14px; margin: 4px; font-weight: bold;"
					  "  min-height: 32px; max-height: 32px;"
					  "}"
					  "QToolButton:hover { background: #e2474d; }"
					  "QToolButton:pressed { background: #b92a30; }")
				: QStringLiteral("QToolButton {"
						 "  background: %1; color: %2; border: none; border-radius: 5px;"
						 "  padding: 0px 14px; margin: 4px; font-weight: bold;"
						 "  min-height: 32px; max-height: 32px;"
						 "}"
						 "QToolButton:hover { background: %3; color: %4; }"
						 "QToolButton:pressed { background: %5; }")
					  .arg(button, text, buttonHover, Css(fg), buttonPressed);
		if (goLive != goLiveButton->styleSheet())
			goLiveButton->setStyleSheet(goLive);
	}

	QString line = QStringLiteral("QFrame#CanvasDocksDivider { background: transparent; border: none;"
				      " border-left: 1px solid %1; margin: 8px 6px; }")
			       .arg(Css(Mix(bg, fg, 0.22)));
	for (QFrame *frame : {divider.data(), streamDivider.data()}) {
		if (frame && line != frame->styleSheet())
			frame->setStyleSheet(line);
	}

	if (sceneLabel) {
		QString scene =
			QStringLiteral("QLabel#CanvasDocksSceneName { color: %1; font-weight: bold; font-size: 14px;"
				       " background: transparent; padding: 0px 8px; }")
				.arg(Css(Mix(bg, fg, 0.92)));
		if (scene != sceneLabel->styleSheet()) {
			sceneLabel->setStyleSheet(scene);
			PositionSceneLabel();
		}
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
	UpdateGoLiveButton();
	UpdateBacktrackButton();
	UpdateStreamDivider();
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
	if ((watched == toolBar || watched == spacer) &&
	    (event->type() == QEvent::Resize || event->type() == QEvent::Move || event->type() == QEvent::Show))
		QTimer::singleShot(0, this, [this] { PositionSceneLabel(); });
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
		backtrackRemembered = obs_data_get_bool(data, "backtrack_on");
		obs_data_array_t *goLiveKeys = obs_data_get_array(data, "go_live_hotkey");
		obs_data_array_t *endStreamKeys = obs_data_get_array(data, "end_stream_hotkey");
		if (goLiveHotkey != OBS_INVALID_HOTKEY_PAIR_ID)
			obs_hotkey_pair_load(goLiveHotkey, goLiveKeys, endStreamKeys);
		obs_data_array_release(goLiveKeys);
		obs_data_array_release(endStreamKeys);
		obs_data_array_t *toggleKeys = obs_data_get_array(data, "toggle_go_live_hotkey");
		if (toggleGoLiveHotkey != OBS_INVALID_HOTKEY_ID)
			obs_hotkey_load(toggleGoLiveHotkey, toggleKeys);
		obs_data_array_release(toggleKeys);
		backtrackRestorePending = backtrackRemembered;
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
	obs_data_set_bool(data, "backtrack_on", backtrackRemembered);
	if (goLiveHotkey != OBS_INVALID_HOTKEY_PAIR_ID) {
		obs_data_array_t *goLiveKeys = nullptr;
		obs_data_array_t *endStreamKeys = nullptr;
		obs_hotkey_pair_save(goLiveHotkey, &goLiveKeys, &endStreamKeys);
		obs_data_set_array(data, "go_live_hotkey", goLiveKeys);
		obs_data_set_array(data, "end_stream_hotkey", endStreamKeys);
		obs_data_array_release(goLiveKeys);
		obs_data_array_release(endStreamKeys);
	}
	if (toggleGoLiveHotkey != OBS_INVALID_HOTKEY_ID) {
		obs_data_array_t *toggleKeys = obs_hotkey_save(toggleGoLiveHotkey);
		obs_data_set_array(data, "toggle_go_live_hotkey", toggleKeys);
		obs_data_array_release(toggleKeys);
	}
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

/* ------------------------------------------------------------------------- */
/* Go Live / End Stream                                                      */

// Every output in the Multistream dock (main stream, extra outputs and vertical
// outputs) has a checkable stream button named "canvasStream". Pressing those is
// also how Aitum's own remote-control requests start and stop outputs.
QList<QAbstractButton *> LayoutTabs::MultistreamStreamButtons() const
{
	auto dock = main->findChild<QDockWidget *>(QStringLiteral(MULTISTREAM_DOCK_ID));
	QWidget *content = dock ? dock->widget() : nullptr;
	if (!content)
		return {};
	QList<QAbstractButton *> buttons;
	for (QPushButton *button : content->findChildren<QPushButton *>(QStringLiteral("canvasStream"))) {
		if (button->isCheckable())
			buttons.append(button);
	}
	return buttons;
}

static QString OutputName(QAbstractButton *button)
{
	// Extra outputs sit in a group named after the output; the first row is OBS's main stream.
	for (QWidget *w = button->parentWidget(); w; w = w->parentWidget()) {
		if (qobject_cast<QDockWidget *>(w->parentWidget()))
			break; // reached the dock's own content widget
		if (!w->objectName().isEmpty() && !w->objectName().startsWith(QStringLiteral("qt_")))
			return w->objectName();
	}
	return T("MainStream");
}

void LayoutTabs::UpdateGoLiveButton()
{
	if (!goLiveButton || !goLiveAction)
		return;
	const QList<QAbstractButton *> buttons = MultistreamStreamButtons();
	goLiveAction->setVisible(!buttons.isEmpty());
	if (buttons.isEmpty()) {
		liveOutputs = 0;
		return;
	}

	QStringList live, all;
	for (QAbstractButton *button : buttons) {
		all.append(OutputName(button));
		if (button->isChecked())
			live.append(OutputName(button));
	}
	const int count = static_cast<int>(live.size());
	liveOutputs = count;
	const bool starting = startWait && startWait->isActive();
	QString label = starting    ? T("Starting")
			: count > 0 ? T("EndStream") + QStringLiteral("  \u00B7  ") + T("LiveCount").arg(count)
				    : T("GoLive");
	// 🔴 while off / starting, 🟢 while live. Drawn as an icon at regular weight: inside the
	// bold button text, Windows' synthetic bold smeared 🔴 into a blob that didn't look round.
	const bool green = count > 0 && !starting;
	if (goLiveIconGreen != int(green)) {
		goLiveIconGreen = int(green);
		goLiveButton->setIcon(EmojiIcon(QString::fromUtf8(green ? "\xF0\x9F\x9F\xA2" : "\xF0\x9F\x94\xB4")));
	}
	QString tip = count > 0 ? T("EndStreamTooltip") + QStringLiteral("\n") + live.join(QStringLiteral(" \u00B7 "))
				: T("GoLiveTooltip").arg(all.size()) + QStringLiteral("\n") +
					  all.join(QStringLiteral(" \u00B7 "));
	if (goLiveButton->text() != label)
		goLiveButton->setText(label);
	if (goLiveButton->toolTip() != tip)
		goLiveButton->setToolTip(tip);
	if (count != liveCount) {
		liveCount = count;
		ApplyPillStyle();
	}
}

void LayoutTabs::ToggleAllStreams()
{
	const QList<QAbstractButton *> buttons = MultistreamStreamButtons();
	const bool anyLive =
		std::any_of(buttons.begin(), buttons.end(), [](QAbstractButton *b) { return b->isChecked(); });
	SetAllStreams(!anyLive);
}

static bool IsMainStreamButton(QAbstractButton *button)
{
	return OutputName(button) == T("MainStream");
}

// Presses stream buttons with OBS's "confirm before starting/stopping" switched off,
// so Multistream doesn't ask once per output; the setting is put back afterwards.
void LayoutTabs::PressStreamButtons(const QList<QAbstractButton *> &buttons, bool start)
{
	config_t *config = obs_frontend_get_user_config();
	const bool warnStart = config && config_get_bool(config, "BasicWindow", "WarnBeforeStartingStream");
	const bool warnStop = config && config_get_bool(config, "BasicWindow", "WarnBeforeStoppingStream");
	if (config) {
		config_set_bool(config, "BasicWindow", "WarnBeforeStartingStream", false);
		config_set_bool(config, "BasicWindow", "WarnBeforeStoppingStream", false);
	}
	for (QAbstractButton *button : buttons) {
		if (button && button->isChecked() != start) {
			obs_log(LOG_INFO, "%s '%s' from the toolbar", start ? "starting" : "stopping",
				OutputName(button).toUtf8().constData());
			button->click();
		}
	}
	if (config) {
		config_set_bool(config, "BasicWindow", "WarnBeforeStartingStream", warnStart);
		config_set_bool(config, "BasicWindow", "WarnBeforeStoppingStream", warnStop);
	}
}

void LayoutTabs::SetAllStreams(bool start)
{
	const QList<QAbstractButton *> buttons = MultistreamStreamButtons();
	if (buttons.isEmpty() || exiting)
		return;

	QAbstractButton *mainButton = nullptr;
	QList<QAbstractButton *> others;
	for (QAbstractButton *button : buttons) {
		if (!mainButton && IsMainStreamButton(button))
			mainButton = button;
		else
			others.append(button);
	}

	if (!start) {
		// Outputs that share the main stream's encoder go first, then the main stream.
		CancelStartWait();
		PressStreamButtons(others, false);
		if (mainButton)
			PressStreamButtons({mainButton}, false);
		UpdateGoLiveButton();
		return;
	}

	// Outputs set to use the main stream's encoder can only start once the main
	// stream is live, which takes a few seconds: start it, then wait for it.
	if (mainButton && !obs_frontend_streaming_active()) {
		PressStreamButtons({mainButton}, true);
		if (!startWait) {
			startWait = new QTimer(this);
			startWait->setInterval(250);
			connect(startWait, &QTimer::timeout, this, [this] {
				startWaitedMs += startWait->interval();
				if (exiting) {
					CancelStartWait();
					return;
				}
				if (obs_frontend_streaming_active()) {
					CancelStartWait();
					StartRemainingOutputs();
				} else if (startWaitedMs >= 30000) {
					obs_log(LOG_WARNING,
						"main stream didn't start within 30 s; not starting the other outputs");
					CancelStartWait();
				}
			});
		}
		startWaitedMs = 0;
		startWait->start();
		UpdateGoLiveButton();
		return;
	}
	StartRemainingOutputs();
}

void LayoutTabs::StartRemainingOutputs()
{
	QList<QAbstractButton *> others;
	for (QAbstractButton *button : MultistreamStreamButtons()) {
		if (!IsMainStreamButton(button))
			others.append(button);
	}
	PressStreamButtons(others, true);
	UpdateGoLiveButton();
}

void LayoutTabs::CancelStartWait()
{
	if (startWait)
		startWait->stop();
	startWaitedMs = 0;
	UpdateGoLiveButton();
}

// Hotkeys run on OBS's hotkey thread: decide from the last known state, then do
// the work on the UI thread. Returning true lets one key bound to both act as a toggle.
bool LayoutTabs::HotkeyGoLive(void *data, obs_hotkey_pair_id, obs_hotkey_t *, bool pressed)
{
	auto self = static_cast<LayoutTabs *>(data);
	if (!pressed || self->liveOutputs.load() > 0)
		return false;
	self->liveOutputs = 1; // until the buttons catch up, so a quick second press ends
	QMetaObject::invokeMethod(self, [self] { self->SetAllStreams(true); }, Qt::QueuedConnection);
	return true;
}

bool LayoutTabs::HotkeyEndStream(void *data, obs_hotkey_pair_id, obs_hotkey_t *, bool pressed)
{
	auto self = static_cast<LayoutTabs *>(data);
	if (!pressed || self->liveOutputs.load() == 0)
		return false;
	self->liveOutputs = 0;
	QMetaObject::invokeMethod(self, [self] { self->SetAllStreams(false); }, Qt::QueuedConnection);
	return true;
}

// One key that starts everything when nothing is live, otherwise stops everything.
void LayoutTabs::HotkeyToggleGoLive(void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed)
{
	if (!pressed)
		return;
	auto self = static_cast<LayoutTabs *>(data);
	QMetaObject::invokeMethod(self, [self] { self->ToggleAllStreams(); }, Qt::QueuedConnection);
}

void LayoutTabs::ReleaseHotkeys()
{
	if (goLiveHotkey != OBS_INVALID_HOTKEY_PAIR_ID) {
		obs_hotkey_pair_unregister(goLiveHotkey);
		goLiveHotkey = OBS_INVALID_HOTKEY_PAIR_ID;
	}
	if (toggleGoLiveHotkey != OBS_INVALID_HOTKEY_ID) {
		obs_hotkey_unregister(toggleGoLiveHotkey);
		toggleGoLiveHotkey = OBS_INVALID_HOTKEY_ID;
	}
	UnregisterWebsocketRequests();
}

/* ------------------------------------------------------------------------- */
/* obs-websocket vendor requests                                             */
/* Same calls as obs-websocket-api.h, which OBS doesn't ship with libobs.    */

static proc_handler_t *WebsocketProcHandler()
{
	static proc_handler_t *ph = nullptr;
	if (ph)
		return ph;
	calldata_t cd = {};
	if (proc_handler_call(obs_get_proc_handler(), "obs_websocket_api_get_ph", &cd))
		ph = static_cast<proc_handler_t *>(calldata_ptr(&cd, "ph"));
	calldata_free(&cd);
	return ph;
}

struct WebsocketRequestCallback {
	void (*callback)(obs_data_t *request, obs_data_t *response, void *priv);
	void *priv;
};

static const char *const websocketRequests[] = {"ToggleGoLive", "GoLive", "EndStream", "GetGoLiveState"};

// Runs on obs-websocket's thread: answer from the last known state, act on the UI thread.
static void WebsocketRequest(const char *type, obs_data_t *response, LayoutTabs *self)
{
	const bool live = self->LiveOutputs() > 0;
	bool start = !live;
	if (strcmp(type, "GoLive") == 0)
		start = true;
	else if (strcmp(type, "EndStream") == 0)
		start = false;
	if (strcmp(type, "GetGoLiveState") != 0) {
		QMetaObject::invokeMethod(self, [self, start] { self->SetAllStreams(start); }, Qt::QueuedConnection);
		obs_data_set_string(response, "action", start ? "start" : "stop");
	}
	obs_data_set_bool(response, "live", live);
	obs_data_set_int(response, "liveOutputs", self->LiveOutputs());
}

template<int I> static void WebsocketCallback(obs_data_t *, obs_data_t *response, void *priv)
{
	WebsocketRequest(websocketRequests[I], response, static_cast<LayoutTabs *>(priv));
}

void LayoutTabs::RegisterWebsocketRequests()
{
	proc_handler_t *ph = WebsocketProcHandler();
	if (!ph) {
		obs_log(LOG_INFO, "obs-websocket not found; vendor requests not registered");
		return;
	}
	calldata_t cd = {};
	calldata_set_string(&cd, "name", "obs-canvas-docks");
	proc_handler_call(ph, "vendor_register", &cd);
	websocketVendor = calldata_ptr(&cd, "vendor");
	calldata_free(&cd);
	if (!websocketVendor) {
		obs_log(LOG_WARNING, "couldn't register the obs-websocket vendor");
		return;
	}

	// obs-websocket copies the callback struct, so these can be locals.
	static_assert(std::size(websocketRequests) == 4);
	WebsocketRequestCallback callbacks[] = {{WebsocketCallback<0>, this},
						{WebsocketCallback<1>, this},
						{WebsocketCallback<2>, this},
						{WebsocketCallback<3>, this}};
	for (size_t i = 0; i < std::size(websocketRequests); i++) {
		calldata_t req = {};
		calldata_set_ptr(&req, "vendor", websocketVendor);
		calldata_set_string(&req, "type", websocketRequests[i]);
		calldata_set_ptr(&req, "callback", &callbacks[i]);
		proc_handler_call(ph, "vendor_request_register", &req);
		if (!calldata_bool(&req, "success"))
			obs_log(LOG_WARNING, "couldn't register obs-websocket request '%s'", websocketRequests[i]);
		calldata_free(&req);
	}
}

void LayoutTabs::UnregisterWebsocketRequests()
{
	proc_handler_t *ph = WebsocketProcHandler();
	if (!ph || !websocketVendor)
		return;
	for (const char *type : websocketRequests) {
		calldata_t req = {};
		calldata_set_ptr(&req, "vendor", websocketVendor);
		calldata_set_string(&req, "type", type);
		proc_handler_call(ph, "vendor_request_unregister", &req);
		calldata_free(&req);
	}
	websocketVendor = nullptr;
}

/* ------------------------------------------------------------------------- */
/* Backtrack (Aitum Vertical)                                                */

// Vertical's backtrack on/off switch is a checkable button named
// "canvasBacktrackEnable" in its canvas dock; pressing it is the same as the
// plugin's Start/Stop Backtrack hotkeys.
QList<QAbstractButton *> LayoutTabs::BacktrackSwitches() const
{
	auto dock = main->findChild<QDockWidget *>(QStringLiteral(VERTICAL_DOCK_ID));
	QWidget *content = dock ? dock->widget() : nullptr;
	if (!content)
		return {};
	QList<QAbstractButton *> switches;
	for (QPushButton *button : content->findChildren<QPushButton *>(QStringLiteral("canvasBacktrackEnable"))) {
		if (button->isCheckable())
			switches.append(button);
	}
	return switches;
}

// Checkbox followed by Aitum's backtrack icon, drawn as one icon.
static QIcon BacktrackIcon(bool on, const QColor &box)
{
	const QSize size(44, 22);
	// Vertical's own icons (from its Qt resources): white arrows on blue when on.
	const QIcon aitum(on ? QStringLiteral(":/aitum/media/backtrack_on.svg")
			     : QStringLiteral(":/aitum/media/backtrack_off.svg"));
	QIcon icon;
	for (qreal dpr : {1.0, 2.0, 3.0}) {
		QPixmap pm(size * dpr);
		pm.setDevicePixelRatio(dpr);
		pm.fill(Qt::transparent);
		QPainter p(&pm);
		p.setRenderHint(QPainter::Antialiasing);

		const QRectF check(1.5, 4.5, 13, 13);
		if (on) {
			p.setPen(Qt::NoPen);
			p.setBrush(Qt::white);
			p.drawRoundedRect(check, 3, 3);
			p.setPen(QPen(QColor(0x1a, 0x57, 0xff), 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
			p.setBrush(Qt::NoBrush);
			const QPointF mark[] = {QPointF(4.6, 11.2), QPointF(7.2, 13.8), QPointF(11.8, 8.4)};
			p.drawPolyline(mark, 3);
		} else {
			p.setPen(QPen(box, 1.5));
			p.setBrush(Qt::NoBrush);
			p.drawRoundedRect(check, 3, 3);
		}
		if (!aitum.isNull())
			aitum.paint(&p, QRect(21, 0, 22, 22));
		p.end();
		icon.addPixmap(pm);
	}
	return icon;
}

void LayoutTabs::UpdateBacktrackButton()
{
	if (!backtrackButton || !backtrackAction)
		return;
	const QList<QAbstractButton *> switches = BacktrackSwitches();
	backtrackAction->setVisible(!switches.isEmpty());
	if (switches.isEmpty())
		return;
	const bool on =
		std::any_of(switches.begin(), switches.end(), [](QAbstractButton *b) { return b->isChecked(); });

	if (loaded && !exiting && !collectionChanging) {
		if (backtrackRestorePending) {
			// Vertical's switch is there again: turn backtrack back on if
			// it was on when OBS closed, or before a scene collection switch. Wait a moment so
			// Vertical has finished loading.
			backtrackRestorePending = false;
			if (backtrackRemembered && !on) {
				backtrackRestoring = true;
				QTimer::singleShot(2000, this, [this] {
					backtrackRestoring = false;
					if (exiting || collectionChanging)
						return;
					const QList<QAbstractButton *> now = BacktrackSwitches();
					if (!now.isEmpty() &&
					    std::none_of(now.begin(), now.end(),
							 [](QAbstractButton *b) { return b->isChecked(); })) {
						obs_log(LOG_INFO, "turning backtrack back on, as it was before");
						// Skip switches already on: if Vertical keeps them in step, a second click
						// would turn backtrack straight back off.
						for (QAbstractButton *sw : now) {
							if (!sw->isChecked())
								sw->click();
						}
					}
					backtrackState = -1;
					UpdateBacktrackButton();
				});
			}
		} else if (!backtrackRestoring && on != backtrackRemembered) {
			// Changed here, in the Vertical dock or by hotkey: remember it.
			backtrackRemembered = on;
			Save();
		}
	}

	if (backtrackState == (on ? 1 : 0))
		return;
	backtrackState = on ? 1 : 0;

	QPalette pal = QApplication::palette();
	const QColor box = Mix(pal.color(QPalette::Window), pal.color(QPalette::WindowText), 0.6);
	backtrackButton->setChecked(on);
	backtrackButton->setIcon(BacktrackIcon(on, box));
	backtrackButton->setToolTip(on ? T("BacktrackOnTooltip") : T("BacktrackOffTooltip"));
}

void LayoutTabs::ToggleBacktrack()
{
	const QList<QAbstractButton *> switches = BacktrackSwitches();
	if (switches.isEmpty()) {
		UpdatePluginButtons();
		return;
	}
	// Turn on if it's off everywhere, otherwise turn it off.
	const bool turnOn =
		std::none_of(switches.begin(), switches.end(), [](QAbstractButton *b) { return b->isChecked(); });
	for (QAbstractButton *sw : switches) {
		if (sw->isChecked() != turnOn)
			sw->click();
	}
	obs_log(LOG_INFO, "backtrack turned %s from the toolbar", turnOn ? "on" : "off");
	backtrackState = -1;
	UpdateBacktrackButton();
}

// Replay buffers (backtrack) running on an extra canvas. OBS's own replay buffer uses
// the main video and is left alone, as are other plugins' that don't use a canvas.
static std::vector<OBSOutputAutoRelease> ActiveCanvasBacktracks()
{
	std::vector<video_t *> videos;
	obs_frontend_canvas_list canvases = {};
	obs_frontend_get_canvases(&canvases);
	for (size_t i = 0; i < canvases.canvases.num; i++) {
		video_t *video = obs_canvas_get_video(canvases.canvases.array[i]);
		if (video && video != obs_get_video())
			videos.push_back(video);
	}
	obs_frontend_canvas_list_free(&canvases);

	std::vector<OBSOutputAutoRelease> outputs;
	auto collect = [&](obs_output_t *output) {
		if (strcmp(obs_output_get_id(output), "replay_buffer") != 0 || !obs_output_active(output))
			return;
		obs_encoder_t *encoder = obs_output_get_video_encoder(output);
		if (encoder && std::find(videos.begin(), videos.end(), obs_encoder_video(encoder)) != videos.end())
			outputs.emplace_back(obs_output_get_ref(output));
	};
	obs_enum_outputs(
		[](void *param, obs_output_t *output) {
			(*static_cast<decltype(collect) *>(param))(output);
			return true;
		},
		&collect);
	return outputs;
}

static bool WaitUntilStopped(obs_output_t *output, int timeoutMs)
{
	for (int waited = 0; obs_output_active(output); waited += 10) {
		if (waited >= timeoutMs)
			return false;
		os_sleep_ms(10);
	}
	return true;
}

// OBS frees every extra canvas during a switch without stopping its encoders, and an
// encoder still running then crashes OBS (obs_encoder_video_tex_active).
void LayoutTabs::SceneCollectionChanging()
{
	if (exiting)
		return;
	const QList<QAbstractButton *> switches = BacktrackSwitches();
	// The last change may be newer than the once-a-second check.
	if (loaded && !switches.isEmpty() && !collectionChanging && !backtrackRestorePending && !backtrackRestoring) {
		backtrackRemembered = std::any_of(switches.begin(), switches.end(),
						  [](QAbstractButton *b) { return b->isChecked(); });
	}
	collectionChanging = true;

	// Found before the switches are pressed: Vertical may drop the canvas video then.
	const std::vector<OBSOutputAutoRelease> outputs = ActiveCanvasBacktracks();
	// Off first, or Vertical restarts it as soon as it stops.
	for (QAbstractButton *sw : switches) {
		if (sw->isChecked())
			sw->click();
	}
	// Vertical leaves it running while OBS is live or recording, so stop it here too.
	// Stopping happens on other threads; the switch can't go on until it's done.
	for (const OBSOutputAutoRelease &output : outputs) {
		obs_output_stop(output);
		bool stopped = WaitUntilStopped(output, 3000);
		if (!stopped) {
			obs_output_force_stop(output);
			stopped = WaitUntilStopped(output, 2000);
		}
		obs_log(stopped ? LOG_INFO : LOG_WARNING, "'%s' %s before the scene collection switch",
			obs_output_get_name(output), stopped ? "stopped" : "did not stop");
	}
}

void LayoutTabs::SceneCollectionChanged()
{
	collectionChanging = false;
	backtrackRestorePending = backtrackRemembered;
}

// Only shown when there's something on both sides of it.
void LayoutTabs::UpdateStreamDivider()
{
	if (!streamDividerAction)
		return;
	const bool left = (goLiveAction && goLiveAction->isVisible()) ||
			  (backtrackAction && backtrackAction->isVisible());
	const bool right = (verticalAction && verticalAction->isVisible()) ||
			   (multistreamAction && multistreamAction->isVisible());
	if (streamDividerAction->isVisible() != (left && right))
		streamDividerAction->setVisible(left && right);
}

void LayoutTabs::PrepareExit()
{
	exiting = true;
	if (liveTimer)
		liveTimer->stop();
}

/* ------------------------------------------------------------------------- */
/* Current scene name                                                        */

void LayoutTabs::UpdateSceneName()
{
	if (exiting || !sceneLabel)
		return;
	// Program scene: what viewers see, also in studio mode.
	QString name;
	if (obs_source_t *scene = obs_frontend_get_current_scene()) {
		name = QString::fromUtf8(obs_source_get_name(scene));
		obs_source_release(scene);
	}
	if (name == sceneName)
		return;
	sceneName = name;
	sceneLabel->setToolTip(name.isEmpty() ? QString() : T("CurrentScene").arg(name));
	PositionSceneLabel();
}

// Centres the name on the whole toolbar when there's room in the free space;
// otherwise centres it in the free space, shortened with "…", or hides it.
void LayoutTabs::PositionSceneLabel()
{
	if (!sceneLabel || !spacer)
		return;
	const QRect free = spacer->geometry().adjusted(8, 0, -8, 0);
	if (sceneName.isEmpty() || !spacer->isVisible() || free.width() < 60) {
		sceneLabel->hide();
		return;
	}
	const QFontMetrics fm(sceneLabel->font());
	const int padding = 16;
	const int full = fm.horizontalAdvance(sceneName) + padding;
	const int width = std::min(full, free.width());
	const QString text = width < full ? fm.elidedText(sceneName, Qt::ElideRight, width - padding) : sceneName;
	if (sceneLabel->text() != text)
		sceneLabel->setText(text);

	int x = (toolBar->width() - width) / 2; // true centre of the toolbar
	if (x < free.left() || x + width > free.right())
		x = free.left() + (free.width() - width) / 2; // centre of the free space
	sceneLabel->setGeometry(x, free.top(), width, free.height());
	sceneLabel->show();
	sceneLabel->raise();
}
