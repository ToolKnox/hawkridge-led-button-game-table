// LED button game table - pin map (docs/firmware-spec.md "Pin map" == cad/wiring.py == build guide step 8).
// Copyright (c) 2026 Hawkridge. MIT licence, see firmware/LICENSE.
#pragma once

#define PIN_VSENSE 1
#define PIN_LED_DATA 2
#define PIN_TM_CLK 39
#define PIN_TM_DIO 40
#define PIN_BUZZER 41
#define PIN_MENU 42
#define PIN_BTN_00 4
#define PIN_BTN_01 5
#define PIN_BTN_02 6
#define PIN_BTN_03 7
#define PIN_BTN_10 15
#define PIN_BTN_11 16
#define PIN_BTN_12 17
#define PIN_BTN_13 18
#define PIN_BTN_20 8
#define PIN_BTN_21 9
#define PIN_BTN_22 10
#define PIN_BTN_23 11
#define PIN_BTN_30 12
#define PIN_BTN_31 13
#define PIN_BTN_32 14
#define PIN_BTN_33 21

// Index = cell = 4 r + c (r = 0 nearest player 1, c = 0 player 1's left).
static const int BTN_PINS[16] = {PIN_BTN_00, PIN_BTN_01, PIN_BTN_02, PIN_BTN_03, PIN_BTN_10, PIN_BTN_11,
                                 PIN_BTN_12, PIN_BTN_13, PIN_BTN_20, PIN_BTN_21, PIN_BTN_22, PIN_BTN_23,
                                 PIN_BTN_30, PIN_BTN_31, PIN_BTN_32, PIN_BTN_33};
