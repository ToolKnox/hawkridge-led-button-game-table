// LED button game table - constants from docs/firmware-spec.md (one place; game_logic.h and the tests use them).
// Copyright (c) 2026 Hawkridge. MIT licence, see firmware/LICENSE.
#pragma once
#include <stdint.h>

#define FW_VERSION "1.0.0"

namespace lbg {

static const int N_CELLS = 16;  // 4 x 4 grid, cell index = 4 r + c
static const uint32_t TICK_MS = 1;  // main loop step

// Buttons (spec "Drivers")
static const uint8_t DEBOUNCE_N = 10;      // consecutive equal 1 ms samples
static const uint32_t HELD_MS = 1000;      // `held` event
static const uint32_t MENU_HOLD_MS = 3000; // menu button hold = settings; settings cell 7 hold = reset scores

// 5 V rail sense (spec "Safe defaults" 2): 10k / 10k divider, median of 5 samples every 50 ms
static const uint32_t RAIL_SAMPLE_MS = 50;
static const uint16_t RAIL_OK_MV = 4400;
static const uint16_t RAIL_LOST_MV = 4200;

// LEDs (spec "Safe defaults" 3 and 4)
static const uint32_t LED_MAX_MA = 1500;
static const uint32_t LED_MA_PER_CH = 20;  // mA per colour channel at 255 (S38)
static const uint8_t BRIGHT_DEF = 50;
static const uint32_t LED_MIN_GAP_MS = 10;   // at most 100 Hz
static const uint32_t DISP_MIN_GAP_MS = 50;  // at most 20 Hz

// WS2812B on the RMT at 20 MHz (50 ns ticks): T0H 0.40 us, T0L 0.85 us, T1H 0.80 us, T1L 0.45 us, reset 80 us low
static const uint32_t WS_RMT_HZ = 20000000;
static const uint16_t WS_T0H = 8, WS_T0L = 17, WS_T1H = 16, WS_T1L = 9;
static const uint16_t WS_RESET_TICKS = 1600;

// TM1637 bit-bang through the 74AHCT125 (write-only)
static const uint32_t TM_HALF_US = 20;

// Idle behaviour in the menu
static const uint32_t ATTRACT_MS = 60000;
static const uint32_t SLEEP_MS = 600000;

// Countdown and result screen
static const uint32_t COUNT_STEP_MS = 1000;
static const uint32_t RESULT_LOCK_MS = 1000;
static const uint32_t RESULT_MS = 15000;

// Game 1 whack-a-mole
static const uint32_t WHACK_GAME_MS = 30000;
static const uint16_t WHACK_WIN_START = 1200;
static const uint16_t WHACK_WIN_MIN = 350;
static const uint16_t WHACK_SHRINK_PCT = 96;  // window x 0.96 per hit

// Game 2 memory
static const int MEM_MAX = 64;
static const uint16_t MEM_ON_START = 500;
static const uint16_t MEM_ON_MIN = 250;
static const uint16_t MEM_FASTER_PCT = 95;
static const uint16_t MEM_GAP_MS = 150;
static const uint32_t MEM_PRESS_TIMEOUT_MS = 5000;
static const uint32_t MEM_PAUSE_MS = 600;  // before each new sequence is shown
static const uint32_t MEM_FEEDBACK_MS = 200;

// Game 3 reaction duel
static const uint32_t DUEL_WAIT_MIN = 1500, DUEL_WAIT_MAX = 5000;
static const uint8_t DUEL_TARGET = 5;
static const uint32_t DUEL_ROUND_END_MS = 1000;

// Game 4 lights out
static const uint32_t LIGHTS_SOLVED_MS = 1000;

// Game 5 tug of war
static const uint32_t TUG_GAME_MS = 60000;
static const int TUG_WIN_LEAD = 8;
static const int TUG_PULSE_LEAD = 4;

// Buzzer
static const uint16_t TONE_MIN_HZ = 200, TONE_MAX_HZ = 4000;

// Console / Wi-Fi
static const int LINE_LEN = 96;
static const int PW_MIN = 8, PW_MAX = 63;

}  // namespace lbg
