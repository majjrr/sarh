#pragma once

#include "types.h"
#include <QDir>

namespace BuildLayout {
// Editable sources. Field values are supplied once, when a document is built.
QString defaultCover(const PdfOptions &pdf);
QString defaultPreamble(const PdfOptions &pdf);

// Reads Doxygen's generated refman.tex and replaces its front matter. Returns
// a user-visible error, or an empty string on success.
QString prepare(const QDir &latex, const PdfOptions &pdf, const QDir &fonts,
                const QStringList &pageIds, bool includeApi);
}
