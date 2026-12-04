#include <algorithm>
#include <cassert>
#include <cstdio>
#include <Wire.h>
#include <BoardConfig.h>
#include <InputManager.h>

// Volume keys sit on expander input port 1 (bits 0/1, low = pressed); the bezel PREV/NEXT
// keys are touch reports at raw y ~1600. Both arrive as BTN_UP/BTN_DOWN.
static void step(InputManager& input) {
  fakeNow += 30;
  input.update();
}

static void volumeUp(bool down) {
  if (down) Wire.expander[1] &= ~1u;
  else Wire.expander[1] |= 1u;
}

static void bezelPrev(bool down) { Wire.touch = {uint8_t(down), 0, 200, 0x06, 0x40}; }

// Steps until the debounced state changes (or gives up), returning whether BTN_UP was pressed.
static bool settleUpPress(InputManager& input, bool& volumeEdge) {
  volumeEdge = false;
  for (int i = 0; i < 10; i++) {
    step(input);
    volumeEdge |= input.wasVolumeKeyPressed(true);
    if (input.wasPressed(InputManager::BTN_UP)) return true;
  }
  return false;
}

int main() {
  std::fill(std::begin(gpioLevels), std::end(gpioLevels), HIGH);
  InputManager input;
  input.begin();
  step(input);

  // VolumeUpKeyReportsVolumeEdge
  volumeUp(true);
  bool edge = false;
  assert(settleUpPress(input, edge));
  assert(edge);
  volumeUp(false);
  for (int i = 0; i < 10; i++) step(input);
  assert(!input.wasVolumeKeyPressed(true));

  // BezelPrevDoesNotReportVolume, and UpDownButtonsUnchanged: still BTN_UP
  bezelPrev(true);
  assert(settleUpPress(input, edge));
  assert(!edge);
  bezelPrev(false);
  for (int i = 0; i < 10; i++) step(input);

  std::puts("Metalio Plus volume keys are told apart from the bezel PREV/NEXT keys");
}
