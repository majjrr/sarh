#pragma once
#include "types.h"
#include "style.h"
bool preferencesDialog(QWidget *parent, Project &project, Preferences &prefs, int initialTab);
void manual(QWidget *parent, const QString &file = "docs/USER.md");
PdfOptions defaultPdf();
