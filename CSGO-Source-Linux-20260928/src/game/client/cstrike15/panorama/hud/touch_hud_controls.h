#pragma once

// Normalized screen rectangles. Keep the labels/order in touch_controls.js aligned.
struct TouchHudControl { const char *id; float x, y, w, h; };
static TouchHudControl kTouchHudControls[] = {
    { "Move", .04f, .57f, .28f, .36f },
    { "Aim", .81f, .24f, .10f, .20f },
    { "Jump", .57f, .78f, .10f, .18f },
    { "Use", .40f, .08f, .09f, .17f },
    { "Reload", .62f, .08f, .09f, .17f },
    { "Buy", .84f, .08f, .09f, .17f },
    { "Esc", .01f, .02f, .07f, .10f },
    { "Ctrl", .69f, .78f, .09f, .18f },
    { "C", .51f, .08f, .09f, .12f },
    { "Q", .33f, .78f, .09f, .16f },
    { "U", .10f, .02f, .07f, .10f },
    { "Tab", .19f, .02f, .08f, .10f },
    { "T", .29f, .02f, .07f, .10f },
    { "L", .38f, .02f, .07f, .10f },
    { "M", .47f, .02f, .07f, .10f },
    { "Edit", .91f, .01f, .08f, .06f },
    { "Save", .71f, .01f, .09f, .06f },
    { "Reset", .81f, .01f, .09f, .06f },
    { "Num1", .33f, .30f, .055f, .09f },
    { "Num2", .40f, .30f, .055f, .09f },
    { "Num3", .47f, .30f, .055f, .09f },
    { "Num4", .54f, .30f, .055f, .09f },
    { "Num5", .61f, .30f, .055f, .09f },
    { "Num6", .33f, .41f, .055f, .09f },
    { "Num7", .40f, .41f, .055f, .09f },
    { "Num8", .47f, .41f, .055f, .09f },
    { "Mouse1", .70f, .48f, .09f, .16f },
    { "Mouse2", .70f, .27f, .09f, .16f }
};
