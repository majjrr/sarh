#pragma once
#include "types.h"
#include <QRegularExpression>
#include <QSet>

// The editor's checks and the PDF writer must resolve the same page elements.
namespace PageSyntax
{
extern const QRegularExpression picture, directive, reference, marker, link, validId;
extern const QSet<QString> reserved;
QString imagePath(const Page &page, const QString &root, QString path);
bool printableImage(const QString &path);
} // namespace PageSyntax

struct Finding {
    int page; // zero based, -1 for a project setting
    int line; // one based
    QString message;
    int tab = -1;
};
struct Inspection {
    QList<Finding> findings;
    int pages = 0, pictures = 0, links = 0;
    bool truncated = false;
};
Inspection inspectPages(const Project &project);
