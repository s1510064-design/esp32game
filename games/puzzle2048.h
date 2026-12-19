#pragma once

// 2048 uses the shared ESP32 display, joystick, buttons and buzzer.
static const uint8_t PUZZLE_SIZE = 4;
static const int16_t PUZZLE_X = 28;
static const int16_t PUZZLE_Y = 62;
static const int16_t PUZZLE_CELL = 54;
static const int16_t PUZZLE_GAP = 4;

enum PuzzleDirection : uint8_t { PUZZLE_LEFT, PUZZLE_RIGHT, PUZZLE_UP, PUZZLE_DOWN };

uint16_t puzzleCells[PUZZLE_SIZE][PUZZLE_SIZE];
uint16_t puzzleDrawn[PUZZLE_SIZE][PUZZLE_SIZE];
uint16_t puzzlePrevious[PUZZLE_SIZE][PUZZLE_SIZE];
uint32_t puzzleScore = 0;
uint32_t puzzlePreviousScore = 0;
uint32_t puzzleDrawnScore = UINT32_MAX;
bool puzzleCanUndo = false;
bool puzzleStickReady = false;
bool puzzlePaused = false;
bool puzzleOver = false;
bool puzzleWon = false;
bool puzzleDirty = true;

static uint16_t puzzleColor(uint16_t value) {
  switch (value) {
    case 0: return 0x2128;
    case 2: return 0xC618;
    case 4: return 0xDDAE;
    case 8: return 0xFB69;
    case 16: return 0xFA27;
    case 32: return 0xF986;
    case 64: return 0xF800;
    case 128: return 0xDDA0;
    case 256: return 0xDCE0;
    case 512: return 0xDC00;
    case 1024: return 0xAD60;
    default: return COLOR_CYAN;
  }
}

static uint8_t puzzleDigits(uint16_t value) {
  uint8_t count = 1;
  while (value >= 10) {
    value /= 10;
    ++count;
  }
  return count;
}

static void puzzleDrawCell(uint8_t row, uint8_t col) {
  int16_t x = PUZZLE_X + col * PUZZLE_CELL;
  int16_t y = PUZZLE_Y + row * PUZZLE_CELL;
  uint16_t value = puzzleCells[row][col];
  uint16_t background = puzzleColor(value);
  display->fillRoundRect(x, y, PUZZLE_CELL - PUZZLE_GAP, PUZZLE_CELL - PUZZLE_GAP,
                         5, background);
  if (value != 0) {
    uint8_t textSize = value >= 1024 ? 1 : 2;
    int16_t textWidth = puzzleDigits(value) * 6 * textSize;
    display->setTextSize(textSize);
    display->setTextColor(value <= 4 ? COLOR_BG : COLOR_WHITE, background);
    display->setCursor(x + (PUZZLE_CELL - PUZZLE_GAP - textWidth) / 2,
                       y + (PUZZLE_CELL - PUZZLE_GAP - 8 * textSize) / 2);
    display->print(value);
  }
  puzzleDrawn[row][col] = value;
}

static void puzzleDrawScore() {
  display->fillRoundRect(276, 94, 174, 57, 7, COLOR_PANEL);
  display->drawRoundRect(276, 94, 174, 57, 7, COLOR_CYAN);
  display->setTextSize(1);
  display->setTextColor(COLOR_DIM, COLOR_PANEL);
  display->setCursor(291, 104);
  display->print("SCORE");
  display->setTextSize(2);
  display->setTextColor(COLOR_WHITE, COLOR_PANEL);
  display->setCursor(291, 122);
  display->print(puzzleScore);
  puzzleDrawnScore = puzzleScore;
}

static void puzzleDrawBoard(bool fullRedraw) {
  if (fullRedraw) {
    display->fillScreen(COLOR_BG);
    display->fillRect(0, 0, screenWidth, 36, COLOR_PANEL);
    display->drawFastHLine(0, 35, screenWidth, COLOR_CYAN);
    display->setTextSize(2);
    display->setTextColor(COLOR_CYAN, COLOR_PANEL);
    display->setCursor(28, 10);
    display->print("2048");
    display->setTextSize(1);
    display->setTextColor(COLOR_DIM, COLOR_PANEL);
    display->setCursor(114, 15);
    display->print("JOIN MATCHING TILES");
    display->setTextColor(COLOR_WHITE, COLOR_BG);
    display->setCursor(278, 171);
    display->print("STICK: MOVE");
    display->setCursor(278, 191);
    display->print("GREEN B: UNDO");
    display->setCursor(278, 211);
    display->print("BLUE C: PAUSE");
    display->setCursor(278, 231);
    display->print("HOLD C: MENU");
    for (uint8_t row = 0; row < PUZZLE_SIZE; ++row)
      for (uint8_t col = 0; col < PUZZLE_SIZE; ++col) puzzleDrawn[row][col] = UINT16_MAX;
    puzzleDrawnScore = UINT32_MAX;
  }
  if (puzzleDrawnScore != puzzleScore) puzzleDrawScore();
  for (uint8_t row = 0; row < PUZZLE_SIZE; ++row)
    for (uint8_t col = 0; col < PUZZLE_SIZE; ++col)
      if (puzzleDrawn[row][col] != puzzleCells[row][col]) puzzleDrawCell(row, col);
}

static void puzzleDrawOverlay(const char *title, const char *help, uint16_t color) {
  display->fillRoundRect(77, 117, 326, 86, 8, COLOR_PANEL);
  display->drawRoundRect(77, 117, 326, 86, 8, color);
  display->setTextSize(2);
  display->setTextColor(color, COLOR_PANEL);
  display->setCursor(163, 132);
  display->print(title);
  display->setTextSize(1);
  display->setTextColor(COLOR_WHITE, COLOR_PANEL);
  display->setCursor(98, 176);
  display->print(help);
}

static bool puzzleSpawn() {
  uint8_t emptyCount = 0;
  for (uint8_t row = 0; row < PUZZLE_SIZE; ++row)
    for (uint8_t col = 0; col < PUZZLE_SIZE; ++col)
      if (puzzleCells[row][col] == 0) ++emptyCount;
  if (emptyCount == 0) return false;

  uint8_t chosen = random(0, emptyCount);
  for (uint8_t row = 0; row < PUZZLE_SIZE; ++row) {
    for (uint8_t col = 0; col < PUZZLE_SIZE; ++col) {
      if (puzzleCells[row][col] != 0) continue;
      if (chosen == 0) {
        puzzleCells[row][col] = random(0, 10) == 0 ? 4 : 2;
        return true;
      }
      --chosen;
    }
  }
  return false;
}

static bool puzzleCanMove() {
  for (uint8_t row = 0; row < PUZZLE_SIZE; ++row) {
    for (uint8_t col = 0; col < PUZZLE_SIZE; ++col) {
      uint16_t value = puzzleCells[row][col];
      if (value == 0 || (col + 1 < PUZZLE_SIZE && value == puzzleCells[row][col + 1]) ||
          (row + 1 < PUZZLE_SIZE && value == puzzleCells[row + 1][col])) return true;
    }
  }
  return false;
}

static void puzzleStartGame() {
  memset(puzzleCells, 0, sizeof(puzzleCells));
  puzzleScore = 0;
  puzzleCanUndo = false;
  puzzleStickReady = false;
  puzzlePaused = false;
  puzzleOver = false;
  puzzleWon = false;
  puzzleDirty = true;
  puzzleSpawn();
  puzzleSpawn();
  tone(PIN_BUZZER, 950, 70);
}

// Each row or column is read from the target edge; a merged tile is emitted
// once and cannot merge again during the same move.
static bool puzzleShift(uint8_t direction) {
  bool changed = false;
  for (uint8_t line = 0; line < PUZZLE_SIZE; ++line) {
    uint16_t packed[PUZZLE_SIZE] = {0, 0, 0, 0};
    uint16_t result[PUZZLE_SIZE] = {0, 0, 0, 0};
    uint8_t count = 0;
    for (uint8_t index = 0; index < PUZZLE_SIZE; ++index) {
      uint8_t row = direction == PUZZLE_UP ? index : direction == PUZZLE_DOWN ? 3 - index : line;
      uint8_t col = direction == PUZZLE_LEFT ? index : direction == PUZZLE_RIGHT ? 3 - index : line;
      if (puzzleCells[row][col] != 0) packed[count++] = puzzleCells[row][col];
    }
    uint8_t output = 0;
    for (uint8_t index = 0; index < count; ++index) {
      uint16_t value = packed[index];
      if (index + 1 < count && packed[index + 1] == value) {
        value *= 2;
        puzzleScore += value;
        if (value >= 2048) puzzleWon = true;
        ++index;
      }
      result[output++] = value;
    }
    for (uint8_t index = 0; index < PUZZLE_SIZE; ++index) {
      uint8_t row = direction == PUZZLE_UP ? index : direction == PUZZLE_DOWN ? 3 - index : line;
      uint8_t col = direction == PUZZLE_LEFT ? index : direction == PUZZLE_RIGHT ? 3 - index : line;
      if (puzzleCells[row][col] != result[index]) changed = true;
      puzzleCells[row][col] = result[index];
    }
  }
  return changed;
}

static bool puzzleTryMove(uint8_t direction) {
  uint16_t before[PUZZLE_SIZE][PUZZLE_SIZE];
  memcpy(before, puzzleCells, sizeof(before));
  uint32_t scoreBefore = puzzleScore;
  if (!puzzleShift(direction)) return false;
  memcpy(puzzlePrevious, before, sizeof(before));
  puzzlePreviousScore = scoreBefore;
  puzzleCanUndo = true;
  puzzleSpawn();
  puzzleOver = puzzleWon || !puzzleCanMove();
  if (puzzleOver) puzzleDirty = true;
  tone(PIN_BUZZER, puzzleWon ? 1200 : 700, puzzleWon ? 160 : 30);
  return true;
}

static void puzzleUndo() {
  if (!puzzleCanUndo) return;
  memcpy(puzzleCells, puzzlePrevious, sizeof(puzzleCells));
  puzzleScore = puzzlePreviousScore;
  puzzleCanUndo = false;
  puzzleWon = false;
  puzzleOver = false;
  puzzleDirty = true;
  tone(PIN_BUZZER, 500, 45);
}

static void updatePuzzle(bool firePressed, bool bombPressed, bool startPressed, bool stickPressed) {
  if (puzzleOver) {
    if (bombPressed) puzzleUndo();
    else if (firePressed || startPressed || stickPressed) puzzleStartGame();
  } else if (startPressed || stickPressed) {
    puzzlePaused = !puzzlePaused;
    puzzleStickReady = false;
    puzzleDirty = true;
  } else if (!puzzlePaused && bombPressed) {
    puzzleUndo();
  }

  if (!puzzlePaused && !puzzleOver) {
    float x = axisAmount(analogRead(PIN_JOY_X), joystickCenterX);
    float y = axisAmount(analogRead(PIN_JOY_Y), joystickCenterY);
    const float threshold = 0.55f;
    if (fabsf(x) < 0.25f && fabsf(y) < 0.25f) {
      puzzleStickReady = true;
    } else if (puzzleStickReady && (fabsf(x) > threshold || fabsf(y) > threshold)) {
      uint8_t direction;
      if (fabsf(x) > fabsf(y)) direction = x < 0 ? PUZZLE_RIGHT : PUZZLE_LEFT;
      else direction = y > 0 ? PUZZLE_UP : PUZZLE_DOWN;
      puzzleStickReady = false;
      if (puzzleTryMove(direction) && !puzzleDirty) puzzleDrawBoard(false);
    }
  }

  if (puzzleDirty) {
    puzzleDrawBoard(true);
    if (puzzlePaused) puzzleDrawOverlay("PAUSED", "C CONTINUE   HOLD C FOR MENU", COLOR_YELLOW);
    else if (puzzleOver) puzzleDrawOverlay(puzzleWon ? "YOU WIN" : "GAME OVER",
                                            "A RETRY   B UNDO   HOLD C MENU",
                                            puzzleWon ? COLOR_GREEN : COLOR_RED);
    puzzleDirty = false;
  }
}
