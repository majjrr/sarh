#pragma once
#include "types.h"
#include <QJsonObject>
#include <QStringList>

QString dataPath(const QString &relative);
QString configPath();
QString pageTitle(const QString &text, const QString &fallback);
QString pageId(const Page &page);
void renamePage(Page &page, const QString &title);
QJsonObject pdfJson(const PdfOptions &pdf);
PdfOptions readPdf(const QJsonObject &obj);
QString saveProject(const Project &project, const QString &path);
QString loadProject(Project &project, const QString &path);
QString importMarkdown(QList<Page> &out, const QStringList &paths);
QStringList findMarkdown(const QString &root);
QString exportMarkdown(const QList<Page> &pages, const QString &folder);
