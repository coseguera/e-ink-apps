#pragma once

#include <Adafruit_GFX.h>
#include <EInkDisplay.h>

// Drawing only changes the framebuffer. refresh() puts it on the screen.
extern EInkDisplay display;
// Draws into the display's framebuffer. Color 1 is black, 0 is white.
extern Adafruit_GFX& gfx;

void screenBegin();
void refresh(EInkDisplay::RefreshMode mode = EInkDisplay::FAST_REFRESH);
void drawError(const char* title, const char* message);
// A small "OFF" in the top-right corner, which is kept for the runtime.
void drawOffMarker();
