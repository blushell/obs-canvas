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

#include "connect-docks.hpp"
#include "source-docks.hpp"

#include "utils/browser-panel.hpp"

#include <obs-module.h>
#include <plugin-support.h>
#include <util/config-file.h>

#if !defined(_WIN32) && !defined(__APPLE__)
#include <obs-nix-platform.h>
#endif

#include <QAction>
#include <QDesktopServices>
#include <QDockWidget>
#include <QEventLoop>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QThread>
#include <QUrl>
#include <QVBoxLayout>

#include <functional>
#include <random>
#include <vector>

#ifndef CONNECT_DEFAULT_URL
#define CONNECT_DEFAULT_URL "https://obs-connect.micheal-jones89.workers.dev"
#endif

namespace {

QCef *cef = nullptr;
QCefCookieManager *panelCookies = nullptr;
bool browsersStarted = false;
QString serverUrl;

/* ------------------------------------------------------------------------- */
/* Server URL setting (connect.json in the plugin's config folder)           */

QString NormalizeUrl(const QString &text)
{
	QUrl url(text.trimmed(), QUrl::StrictMode);
	if (!url.isValid() || url.host().isEmpty() ||
	    (url.scheme() != QStringLiteral("https") && url.scheme() != QStringLiteral("http")))
		return QString();
	QString s = url.toString(QUrl::RemoveQuery | QUrl::RemoveFragment | QUrl::StripTrailingSlash);
	return s;
}

void LoadServerUrl()
{
	serverUrl = QStringLiteral(CONNECT_DEFAULT_URL);
	char *path = obs_module_config_path("connect.json");
	if (!path)
		return;
	if (obs_data_t *data = obs_data_create_from_json_file(path)) {
		QString saved = NormalizeUrl(QString::fromUtf8(obs_data_get_string(data, "url")));
		if (!saved.isEmpty())
			serverUrl = saved;
		obs_data_release(data);
	}
	bfree(path);
}

void SaveServerUrl(const QString &url)
{
	char *dir = obs_module_config_path("");
	if (dir) {
		os_mkdirs(dir);
		bfree(dir);
	}
	char *path = obs_module_config_path("connect.json");
	if (!path)
		return;
	obs_data_t *data = obs_data_create();
	obs_data_set_string(data, "url", url.toUtf8().constData());
	obs_data_save_json_safe(data, path, "tmp", "bak");
	obs_data_release(data);
	bfree(path);
}

/* ------------------------------------------------------------------------- */
/* obs-browser                                                               */

bool BrowserPanelsSupported()
{
#if !defined(_WIN32) && !defined(__APPLE__)
	if (obs_get_nix_platform() == OBS_NIX_PLATFORM_WAYLAND)
		return false;
#endif
	return true;
}

std::string GenCookieId()
{
	std::random_device rd;
	std::mt19937_64 gen(rd());
	std::uniform_int_distribution<uint64_t> dist;
	char id[20];
	snprintf(id, sizeof(id), "%016llX", static_cast<unsigned long long>(dist(gen)));
	return id;
}

class QuickThread : public QThread {
public:
	explicit QuickThread(std::function<void()> func_) : func(std::move(func_)) {}

private:
	void run() override { func(); }
	std::function<void()> func;
};

bool LoadCef()
{
	if (cef)
		return true;
	if (!BrowserPanelsSupported())
		return false;

	obs_module_t *browserModule = obs_get_module("obs-browser");
	if (!browserModule)
		return false;
	void *lib = obs_get_module_lib(browserModule);
	if (!lib)
		return false;
	auto createQCef = reinterpret_cast<QCef *(*)(void)>(os_dlsym(lib, "obs_browser_create_qcef"));
	if (!createQCef)
		return false;
	cef = createQCef();
	if (!cef)
		return false;

	// Starts CEF if OBS hasn't yet (it only does when it has browser docks of its own).
	if (!cef->init_browser()) {
		QEventLoop loop;
		auto thread = new QuickThread([&loop] {
			cef->wait_for_browser_init();
			QMetaObject::invokeMethod(&loop, &QEventLoop::quit, Qt::QueuedConnection);
		});
		thread->start();
		loop.exec();
		thread->wait();
		thread->deleteLater();
	}

	// Same cookie store as OBS's own browser docks, so logins are kept per profile.
	config_t *profile = obs_frontend_get_profile_config();
	const char *cookieId = config_get_string(profile, "Panels", "CookieId");
	if (!cookieId || !*cookieId) {
		config_set_string(profile, "Panels", "CookieId", GenCookieId().c_str());
		cookieId = config_get_string(profile, "Panels", "CookieId");
	}
	if (cookieId && *cookieId)
		panelCookies = cef->create_cookie_manager(std::string("obs_profile_cookies/") + cookieId);
	return true;
}

/* ------------------------------------------------------------------------- */
/* The dock contents                                                         */

class ConnectDock : public QWidget {
public:
	ConnectDock(const char *page, QWidget *parent) : QWidget(parent), page(QString::fromUtf8(page))
	{
		layout = new QVBoxLayout(this);
		layout->setContentsMargins(0, 0, 0, 0);
		layout->setSpacing(0);
	}

	QString Url() const { return serverUrl + page; }

	void Start()
	{
		if (browser || fallback)
			return;
		if (cef) {
			browser = cef->create_widget(this, Url().toStdString(), panelCookies);
			layout->addWidget(browser);
		} else {
			ShowFallback();
		}
	}

	void Navigate()
	{
		if (browser)
			browser->setURL(Url().toStdString());
	}

	void Reload()
	{
		if (browser)
			browser->reloadPage();
	}

	void Close()
	{
		if (!browser)
			return;
		browser->closeBrowser();
		layout->removeWidget(browser);
		browser->setParent(nullptr);
		browser->deleteLater();
		browser = nullptr;
	}

private:
	void ShowFallback()
	{
		fallback = new QWidget(this);
		auto box = new QVBoxLayout(fallback);
		box->setContentsMargins(16, 16, 16, 16);
		box->addStretch();
		auto label = new QLabel(QString::fromUtf8(obs_module_text("ConnectUnavailable")), fallback);
		label->setWordWrap(true);
		label->setAlignment(Qt::AlignCenter);
		box->addWidget(label);
		auto open = new QPushButton(QString::fromUtf8(obs_module_text("ConnectOpenInBrowser")), fallback);
		QObject::connect(open, &QPushButton::clicked, this, [this] { QDesktopServices::openUrl(QUrl(Url())); });
		box->addWidget(open, 0, Qt::AlignHCenter);
		box->addStretch();
		layout->addWidget(fallback);
	}

	QString page;
	QVBoxLayout *layout = nullptr;
	QPointer<QCefWidget> browser;
	QWidget *fallback = nullptr;
};

struct DockInfo {
	const char *id;
	const char *title;
	const char *page;
	QPointer<ConnectDock> widget;
};

std::vector<DockInfo> docks = {
	{CHAT_DOCK_ID, "ChatDock", "/chat", nullptr},
	{ACTIVITY_DOCK_ID, "ActivityDock", "/activity", nullptr},
	{STREAM_INFO_DOCK_ID, "StreamInfoDock", "/info", nullptr},
};

void ChangeServerUrl(QWidget *parent)
{
	bool ok = false;
	QString text = QInputDialog::getText(parent, QString::fromUtf8(obs_module_text("ConnectSetUrl")),
					     QString::fromUtf8(obs_module_text("ConnectUrlPrompt")), QLineEdit::Normal,
					     serverUrl, &ok);
	if (!ok)
		return;
	QString url = text.trimmed().isEmpty() ? QStringLiteral(CONNECT_DEFAULT_URL) : NormalizeUrl(text);
	if (url.isEmpty()) {
		QMessageBox::warning(parent, QString::fromUtf8(obs_module_text("ConnectSetUrl")),
				     QString::fromUtf8(obs_module_text("ConnectInvalidUrl")));
		return;
	}
	serverUrl = url;
	SaveServerUrl(url);
	for (auto &dock : docks) {
		if (dock.widget)
			dock.widget->Navigate();
	}
}

void AddDockActions(QMainWindow *main, DockInfo &info)
{
	auto dock = main->findChild<QDockWidget *>(QString::fromUtf8(info.id));
	if (!dock)
		return;
	// Right-clicking the dock's title bar shows these (the page has its own menu).
	dock->setContextMenuPolicy(Qt::ActionsContextMenu);

	QPointer<ConnectDock> widget = info.widget;
	auto reload = new QAction(QString::fromUtf8(obs_module_text("ConnectReload")), dock);
	QObject::connect(reload, &QAction::triggered, dock, [widget] {
		if (widget)
			widget->Reload();
	});
	auto open = new QAction(QString::fromUtf8(obs_module_text("ConnectOpenInBrowser")), dock);
	QObject::connect(open, &QAction::triggered, dock, [widget] {
		if (widget)
			QDesktopServices::openUrl(QUrl(widget->Url()));
	});
	auto setUrl = new QAction(QString::fromUtf8(obs_module_text("ConnectSetUrl")), dock);
	QObject::connect(setUrl, &QAction::triggered, dock, [main] { ChangeServerUrl(main); });
	dock->addActions({reload, open, setUrl});
}

QDockWidget *FindDock(QMainWindow *main, const char *id)
{
	return main->findChild<QDockWidget *>(QString::fromUtf8(id));
}

void ShowDock(QMainWindow *main, QDockWidget *dock)
{
	dock->setFloating(false);
	if (main->dockWidgetArea(dock) != Qt::RightDockWidgetArea)
		main->addDockWidget(Qt::RightDockWidgetArea, dock);
	dock->setVisible(true);
}

} // namespace

void CreateConnectDocks(QMainWindow *main)
{
	LoadServerUrl();
	for (auto &info : docks) {
		auto widget = new ConnectDock(info.page, main);
		widget->setMinimumSize(240, 200);
		if (!obs_frontend_add_dock_by_id(info.id, obs_module_text(info.title), widget)) {
			obs_log(LOG_WARNING, "could not add the %s dock", info.id);
			delete widget;
			continue;
		}
		info.widget = widget;
		AddDockActions(main, info);
	}
}

void ConnectDocksFrontendEvent(enum obs_frontend_event event)
{
	switch (event) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
		if (browsersStarted)
			break;
		browsersStarted = true;
		if (!LoadCef())
			obs_log(LOG_WARNING, "browser panels not available; Connect docks show a link instead");
		for (auto &info : docks) {
			if (info.widget)
				info.widget->Start();
		}
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		// Browsers must be closed before obs-browser shuts CEF down.
		for (auto &info : docks) {
			if (info.widget)
				info.widget->Close();
		}
		if (panelCookies) {
			panelCookies->FlushStore();
			delete panelCookies;
			panelCookies = nullptr;
		}
		break;
	default:
		break;
	}
}

void ShowConnectDocksForLive(QMainWindow *main)
{
	if (QDockWidget *info = FindDock(main, STREAM_INFO_DOCK_ID))
		info->setVisible(false);
	QDockWidget *chat = FindDock(main, CHAT_DOCK_ID);
	QDockWidget *activity = FindDock(main, ACTIVITY_DOCK_ID);
	if (chat)
		ShowDock(main, chat);
	if (activity)
		ShowDock(main, activity);
	// Activity on top, chat below it.
	if (chat && activity)
		main->splitDockWidget(activity, chat, Qt::Vertical);
}

void ShowConnectDocksForBuild(QMainWindow *main)
{
	for (const char *id : {CHAT_DOCK_ID, ACTIVITY_DOCK_ID}) {
		if (QDockWidget *dock = FindDock(main, id))
			dock->setVisible(false);
	}
	QDockWidget *info = FindDock(main, STREAM_INFO_DOCK_ID);
	if (!info)
		return;
	ShowDock(main, info);
	// Share the tab group with Properties and Transform, keeping Properties in front.
	if (QDockWidget *props = FindDock(main, PROPERTIES_DOCK_ID)) {
		if (props->isVisible() && !props->isFloating()) {
			main->tabifyDockWidget(props, info);
			props->raise();
		}
	}
}
