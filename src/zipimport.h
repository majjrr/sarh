#pragma once

#include <QStringList>

// On success keep local copies, including images referenced by the Markdown.
// On failure remove the entire new directory and return an empty list.
QStringList importZip(const QString &path, QString *error);
