#pragma once

#include "types.h"

namespace codam {

const BugDefinition     &bugDef(int index);
int                      bugCount();

const ProjectDefinition &projectDef(int index);
int                      projectCount();          // everything authored
int                      milestone1ProjectCount(); // what actually ships

const EquipmentDefinition &equipmentDef(int index); // 0 to EQ_COUNT - 1

// Authentic negative output for a tool that found nothing.  Never "wrong!".
const char *toolCleanOutput(int tool, int variant);
int         toolCleanVariants(int tool);

// The project talking.  Its voice is its character. (spec 6)
const char *voiceOnMiss(Voice v, int variant);
const char *voiceOnHit(Voice v);
const char *voiceOnFix(Voice v);
int         voiceMissVariants(Voice v);

} // namespace codam
