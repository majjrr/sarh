#pragma once
#include "types.h"
#include "style.h"
bool projectDialog(QWidget *parent, Project &project, int initialTab = 0);
bool preferencesDialog(QWidget *parent, const Project &project, Preferences &prefs, int initialTab = 0, bool *wasReset = nullptr);
void manual(QWidget *parent, const QString &file = "docs/USER.md");
PdfOptions defaultPdf();
