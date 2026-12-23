#pragma once

#include <QStringList>

struct Dependency {
    QString name;
    QString detail;
    bool available = false;
    bool required = true;
    QStringList packages;
};

QString systemName();
// Probes local tools only. Call on a worker thread to avoid a UI wait on kpsewhich.
QList<Dependency> checkDependencies(bool graphs, bool index);

// Return text to copy into the terminal. These functions never execute a command.
// Empty when nothing is missing or the distribution is unsupported.
QString installCommand(const QList<Dependency> &dependencies, bool includeOptional = false);
QString installCommand(const Dependency &dependency);
