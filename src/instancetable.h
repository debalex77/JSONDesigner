#pragma once
#include "reportengine.h"
class QWidget;
class InstanceTable {
  public:
    static bool edit(QWidget *parent,
                       const QStringList &columns,
                       QList<ReportEngine::Instance> &plan,
                       int &selected,
                       int extraRows);
};
