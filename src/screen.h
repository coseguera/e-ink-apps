#pragma once

#include <Adafruit_GFX.h>
#include <EInkDisplay.h>

// Drawing only changes the framebuffer. refresh() puts it on the screen.
extern EInkDisplay display;
// Draws into the display's framebuffer. Color 1 is black, 0 is white.
extern Adafruit_GFX& gfx;

// Orientations for gfx.setRotation(). Portrait (480x800) is the X4 held as a reader, buttons at the bottom.
// Landscape is the panel's own 800x480.
constexpr uint8_t LANDSCAPE = 0;
constexpr uint8_t PORTRAIT = 1;

// Starts the display, in portrait.
void screenBegin();
void refresh(EInkDisplay::RefreshMode mode = EInkDisplay::FAST_REFRESH);
void drawError(const char* title, const char* message);
// A small "OFF" in the top-right corner, which is kept for the runtime.
void drawOffMarker();
