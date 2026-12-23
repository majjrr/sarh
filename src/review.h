#pragma once
#include "types.h"
class QWidget;
struct ReviewResult {
    int page = -1, line = 0, tab = -1;
    bool proceed = false;
};
ReviewResult reviewDialog(QWidget *parent, const Project &project, bool beforeExport);
