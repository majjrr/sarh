#pragma once

#include "builder.h"

// Create an editable sibling .odt and the requested PDF, without opening Writer's UI.
// Call on a worker thread. Neither the template nor any student project file is run.
BuildResult buildOffice(const Project &project, const QString &outputPath, std::atomic_bool &cancelled,
                        std::function<void(int, const QString &)> log);
