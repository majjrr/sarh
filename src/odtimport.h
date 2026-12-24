#pragma once
#include "types.h"

// Read visible paragraphs and embedded illustrations, never execute macros.
QString importOdt(QList<Page> &out, const QString &path);
