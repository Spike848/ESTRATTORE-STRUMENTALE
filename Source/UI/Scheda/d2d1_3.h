#pragma once
// Sta davanti a quello di Windows quando JUCE lo chiede (CMakeLists): stesso contenuto, ma Direct2D disegna su un thread solo.
// JUCE gli chiede di dividere il lavoro tra tanti; per finestre come queste svegliarli a ogni fotogramma costa piu' del disegno.
#include <../um/d2d1_3.h>
#define D2D1_DEVICE_CONTEXT_OPTIONS_ENABLE_MULTITHREADED_OPTIMIZATIONS D2D1_DEVICE_CONTEXT_OPTIONS_NONE
