#pragma once

#include <QIcon>

#include "geometry/Primitives.h"

namespace keff::icons {

enum class Id {
    New, Open, Save, Undo, Redo, Cut, Copy, Paste, Delete, Duplicate, Group, Ungroup, Align, Mirror, Check, Run, Stop,
    Settings, FitView, Isometric, Top, Front, Right, Play, Pause, StepBack, StepForward, Add, Remove, PointSource,
    BeamSource, Motion, Eye, EyeOff, Warning, Error, Info, Ok, Folder, Download, Results, Setup, Build, Import, Export,
    Atom, Search, Close, Help
};

QIcon icon(Id id);
QIcon shapeIcon(PrimitiveKind kind);
QIcon appIcon();
QPixmap shapePixmap(PrimitiveKind kind, int size);

}
