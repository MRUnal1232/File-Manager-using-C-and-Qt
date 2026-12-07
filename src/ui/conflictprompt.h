#pragma once

#include "services/fileoperation.h"

#include <QStringList>

class QWidget;

// Before a copy/move, checks whether any item would land on an existing name
// in destDir and, if so, asks Replace / Skip / Keep both. Returns false if
// the user cancelled. Copies into the same folder never prompt (they always
// get a "name (1)" copy).
bool askConflictPolicy(QWidget *parent, const QStringList &sources, const QString &destDir, bool isMove,
                       fm::ConflictPolicy *policy);
