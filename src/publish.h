#pragma once
#include "builder.h"
#include "diagnostics.h"

QString officePath(const QString &pdf);
QString apiPath(const QString &pdf);
QList<Dependency> projectDependencies(const Project &project);
bool separateApi(const Project &project);
bool customTeX(const Project &project);
BuildResult buildDocuments(const Project &project, const QString &path, const QString &fonts,
                           std::atomic_bool &cancelled, std::function<void(int, const QString &)> log);
