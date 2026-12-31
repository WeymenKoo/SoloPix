// RevA LED centres in data-chain order, mm from the board's top-left corner, front view.
// Copied from hardware/RevA/Docs/led_map_RevA.csv; tools/sim/gates.py fails if the two differ.
#pragma once

constexpr int kRevALeds = 16;
constexpr float kRevAXY[kRevALeds][2] = {
    // outer ring
    {13.0f, 7.5f}, {4.25f, 8.5f}, {2.75f, 17.0f}, {2.75f, 26.25f}, {4.25f, 34.75f}, {13.0f, 35.75f},
    {22.0f, 35.75f}, {30.75f, 34.75f}, {32.25f, 26.25f}, {32.25f, 17.0f}, {30.75f, 8.5f}, {22.0f, 7.5f},
    // inner four
    {22.5f, 16.75f}, {12.5f, 16.75f}, {12.5f, 26.5f}, {22.5f, 26.5f},
};
