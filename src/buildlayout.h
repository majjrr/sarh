#pragma once

#include "types.h"
#include <QDir>

namespace BuildLayout {
// Reads Doxygen's generated refman.tex and replaces its front matter. Returns
// a user-visible error, or an empty string on success.
QString prepare(const QDir &latex, const PdfOptions &pdf, const QDir &fonts,
                const QStringList &pageIds, bool includeApi);
}
