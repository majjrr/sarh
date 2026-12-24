#pragma once
#include "types.h"
#include <QPushButton>

void applyPreset(PdfOptions &options, bool course);
QPushButton *gearButton(const QString &title, const QString &name);
void editTemplates(QWidget *parent, PdfOptions &options, int index);
bool importStyle(QWidget *parent, PdfOptions &options);
void exportStyle(QWidget *parent, const PdfOptions &options);
void cmakeDialog(QWidget *parent);
QString cmakeExample(int mode, bool automatic);
bool writePage(QWidget *parent, const Page &page, const PdfOptions &options, QString &output);
