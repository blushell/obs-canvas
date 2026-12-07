/*
 * Adapted from Aitum Stream Suite (https://github.com/Aitum/obs-aitum-stream-suite)
 * Copyright (C) Aitum. Licensed under the GNU General Public License v2.
 * Modified for OBS Canvas Docks.
 */

#pragma once

#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QDialogButtonBox>
#include <string>

class NameDialog : public QDialog {
	Q_OBJECT
public:
	static bool AskForName(QWidget *parent, const QString &title, std::string &name);

private:
	NameDialog(QWidget *parent, const QString &title);
	QLineEdit *userText;
};
