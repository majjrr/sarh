#pragma once
#include <QString>
#include <QList>
#include <QDate>

struct Page {
    QString title, markdown, fileName; // original basename incl .md
    QString baseDir; // absolute for images
    bool enabled = true;
};

struct PdfOptions {
    QString coverStyle = "lab"; // lab | project
    QString title = "Новый проект", version, logo; // absolute path
    QString ministry, institution, department, report = "ОТЧЁТ ПО ЛАБОРАТОРНОЙ РАБОТЕ";
    QString number, author, course, group, specialty, reviewer, city;
    int year = QDate::currentDate().year();
    QString serif = "Source Serif 4", sans = "Source Sans 3", mono = "Source Code Pro Medium";
    int bodySize = 12, codeSize = 9, margin = 20, tocDepth = 3;
    QString codeStyle = "color"; // color | mono | gray
    bool cover = true, toc = true, headers = true, index = true, api = true;
    bool listings = true, extractAll = true, extractPrivate = true, graphs = false;
};

struct Project {
    QString root; // optional absolute source directory
    QList<Page> pages;
    PdfOptions pdf;
};
