#pragma once

#include "core/application_identity.h"

// The shell's library identity: ~/.config/noc-x, noc-x.log, NOCTALIA_* environment variables.
inline ApplicationIdentity shellApplicationIdentity() { return {.name = "noc-x", .envPrefix = "NOCTALIA"}; }
