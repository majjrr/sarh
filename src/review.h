#pragma once
#include "types.h"
class QWidget;
struct ReviewResult {
    int page = -1, line = 0, tab = -1;
};
ReviewResult reviewDialog(QWidget *parent, const Project &project);
