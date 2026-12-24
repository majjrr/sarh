#pragma once

#include "types.h"

class QWidget;

void exportPdf(QWidget *parent, const Project &project, const QString &path);
void previewPdf(QWidget *parent, Project project);
