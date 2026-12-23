#pragma once

#include "types.h"
#include <atomic>
#include <functional>

struct BuildResult {
    bool ok;
    QString message;
};

// Blocking. Run on a worker thread and marshal log callbacks to the UI thread.
// The destination is replaced atomically only after the last successful pass.
BuildResult buildPdf(const Project &project, const QString &outputPath, const QString &fontDir,
                     std::atomic_bool &cancelled, std::function<void(int, const QString &)> log);
