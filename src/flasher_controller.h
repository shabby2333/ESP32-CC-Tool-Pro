#pragma once
#include <Arduino.h>

// Initialization (Mutex, etc.)
void initFlasherController();

// Status Check for API
String getStatusJSON();
bool isSystemBusy();

enum class FlasherOperation { Dump, Flash, Verify };
bool startFlasherTask(FlasherOperation operation, uint32_t cc2510Size);

// Direct Actions (Blocking or fast)
bool actionLockChip();
const char *actionEraseChip();
