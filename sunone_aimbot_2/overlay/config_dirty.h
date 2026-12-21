#pragma once

void OverlayConfig_MarkDirty();
void OverlayConfig_TrySave(const char* filename = "config.ini");
bool OverlayConfig_SaveNow(const char* filename = "config.ini");
