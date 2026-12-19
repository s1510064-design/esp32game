#pragma once

static const uint8_t BLOCK_COLS = 10, BLOCK_ROWS = 20;
static const int16_t BLOCK_X = 47, BLOCK_Y = 45, BLOCK_CELL = 13;
// Initial 4 x 4 shapes, with bit x + 4*y representing one square.
static const uint16_t blockShapes[7] = {
  0x00F0, // I
  0x0066, // O
  0x0072, // T
  0x0036, // S
  0x0063, // Z
  0x0071, // J
  0x0074  // L
};
static const uint16_t blockColors[8] = {
  COLOR_BG, COLOR_CYAN, COLOR_YELLOW, COLOR_PURPLE, COLOR_GREEN,
  COLOR_RED, 0x041F, 0xFC00
};
uint8_t blockBoard[BLOCK_ROWS][BLOCK_COLS], blockDrawn[BLOCK_ROWS][BLOCK_COLS];
uint8_t blockBag[7], blockBagIndex = 7;
uint8_t blockType, blockNext, blockRotation;
int8_t blockX, blockY;
uint32_t blockScore, blockLastFallAt, blockLastHorizontalAt;
uint16_t blockLines;
bool blockPaused, blockOver, blockDirty;

static bool blockSquare(uint8_t type, uint8_t rotation, int x, int y) {
  if (type >= 7 || x < 0 || x >= 4 || y < 0 || y >= 4) return false;
  // O remains in place during rotation.
  if (type != 1) {
    for (uint8_t i = 0; i < rotation % 4; ++i) {
      int oldX = x;
      x = y;
      y = 3 - oldX;
    }
  }
  return (blockShapes[type] & (1U << (x + 4 * y))) != 0;
}

static uint8_t blockRandomPiece() {
  if (blockBagIndex >= 7) {
    for (uint8_t i = 0; i < 7; ++i) blockBag[i] = i;
    for (int i = 6; i > 0; --i) {
      int j = random(i + 1);
      uint8_t temp = blockBag[i]; blockBag[i] = blockBag[j]; blockBag[j] = temp;
    }
    blockBagIndex = 0;
  }
  return blockBag[blockBagIndex++];
}

static bool blockFits(uint8_t type, uint8_t rotation, int x, int y) {
  for (int r = 0; r < 4; ++r) {
    for (int c = 0; c < 4; ++c) {
      if (!blockSquare(type, rotation, c, r)) continue;
      int bx = x + c, by = y + r;
      if (bx < 0 || bx >= BLOCK_COLS || by < 0 || by >= BLOCK_ROWS || blockBoard[by][bx]) return false;
    }
  }
  return true;
}

static void blockSpawn() {
  blockType = blockNext; blockNext = blockRandomPiece();
  blockRotation = 0; blockX = 3; blockY = 0;
  if (!blockFits(blockType, blockRotation, blockX, blockY)) {
    blockOver = true; blockDirty = true;
    tone(PIN_BUZZER, 220, 180);
  }
}

static void blockStartGame(uint32_t now) {
  memset(blockBoard, 0, sizeof(blockBoard));
  blockScore = 0; blockLines = 0; blockBagIndex = 7;
  blockPaused = false; blockOver = false; blockDirty = true;
  blockLastFallAt = now; blockLastHorizontalAt = now - 160;
  blockNext = blockRandomPiece(); blockSpawn();
  tone(PIN_BUZZER, 900, 70);
}

static bool blockMove(int dx, int dy) {
  if (blockPaused || blockOver || !blockFits(blockType, blockRotation, blockX + dx, blockY + dy)) return false;
  blockX += dx; blockY += dy;
  return true;
}

static bool blockRotate() {
  if (blockPaused || blockOver) return false;
  uint8_t nextRotation = (blockRotation + 1) % 4;
  const int offsets[] = {0, -1, 1, -2, 2};
  for (uint8_t i = 0; i < 5; ++i) {
    if (blockFits(blockType, nextRotation, blockX + offsets[i], blockY)) {
      blockX += offsets[i]; blockRotation = nextRotation;
      tone(PIN_BUZZER, 700, 25);
      return true;
    }
  }
  return false;
}

static uint8_t blockClearLines() {
  uint8_t cleared = 0;
  for (int row = BLOCK_ROWS - 1; row >= 0;) {
    bool full = true;
    for (int col = 0; col < BLOCK_COLS; ++col) if (!blockBoard[row][col]) full = false;
    if (!full) { --row; continue; }
    for (int r = row; r > 0; --r) memcpy(blockBoard[r], blockBoard[r - 1], BLOCK_COLS);
    memset(blockBoard[0], 0, BLOCK_COLS);
    ++cleared;
  }
  if (cleared) {
    static const uint16_t points[] = {0, 100, 300, 500, 800};
    blockScore += points[cleared <= 4 ? cleared : 4];
    blockLines += cleared;
    tone(PIN_BUZZER, 1100, 90);
  }
  return cleared;
}

static void blockFall() {
  if (blockPaused || blockOver) return;
  if (blockMove(0, 1)) return;
  for (int r = 0; r < 4; ++r)
    for (int c = 0; c < 4; ++c)
      if (blockSquare(blockType, blockRotation, c, r)) blockBoard[blockY + r][blockX + c] = blockType + 1;
  blockClearLines();
  blockSpawn();
}

static uint8_t blockVisibleCell(int row, int col) {
  int x = col - blockX, y = row - blockY;
  if (!blockOver && blockSquare(blockType, blockRotation, x, y)) return blockType + 1;
  return blockBoard[row][col];
}

static void blockDrawCell(int row, int col, uint8_t value) {
  int x = BLOCK_X + col * BLOCK_CELL, y = BLOCK_Y + row * BLOCK_CELL;
  display->fillRect(x + 1, y + 1, BLOCK_CELL - 1, BLOCK_CELL - 1, blockColors[value]);
  if (value) {
    display->drawFastHLine(x + 2, y + 2, BLOCK_CELL - 4, COLOR_WHITE);
    display->drawFastVLine(x + 2, y + 3, BLOCK_CELL - 5, COLOR_WHITE);
  }
  blockDrawn[row][col] = value;
}

static void blockDrawStats() {
  display->fillRect(208, 48, 244, 115, COLOR_BG);
  display->setTextSize(1); display->setTextColor(COLOR_WHITE, COLOR_BG);
  display->setCursor(211, 55); display->print("SCORE "); display->print(blockScore);
  display->setCursor(211, 77); display->print("LINES "); display->print(blockLines);
  display->setCursor(211, 105); display->print("NEXT");
  for (int y = 0; y < 4; ++y)
    for (int x = 0; x < 4; ++x)
      if (blockSquare(blockNext, 0, x, y))
        display->fillRect(260 + x * 11, 100 + y * 11, 10, 10, blockColors[blockNext + 1]);
}

static void blockDrawBoard(bool full) {
  if (full) {
    display->fillScreen(COLOR_BG);
    display->fillRect(0, 0, screenWidth, 36, COLOR_PANEL);
    display->drawFastHLine(0, 35, screenWidth, COLOR_CYAN);
    display->setTextSize(2); display->setTextColor(COLOR_CYAN, COLOR_PANEL);
    display->setCursor(47, 10); display->print("BLOCK STACK");
    display->drawRect(BLOCK_X - 1, BLOCK_Y - 1, BLOCK_COLS * BLOCK_CELL + 2, BLOCK_ROWS * BLOCK_CELL + 2, COLOR_WHITE);
    display->setTextSize(1); display->setTextColor(COLOR_WHITE, COLOR_BG);
    display->setCursor(211, 178); display->print("STICK LEFT/RIGHT: MOVE");
    display->setCursor(211, 198); display->print("RED A: ROTATE");
    display->setCursor(211, 218); display->print("GREEN B / DOWN: FAST");
    display->setCursor(211, 238); display->print("BLUE C: PAUSE");
    display->setCursor(211, 258); display->print("HOLD C: MENU");
    memset(blockDrawn, 255, sizeof(blockDrawn));
    blockDrawStats();
  }
  for (int row = 0; row < BLOCK_ROWS; ++row)
    for (int col = 0; col < BLOCK_COLS; ++col) {
      uint8_t value = blockVisibleCell(row, col);
      if (blockDrawn[row][col] != value) blockDrawCell(row, col, value);
    }
}

static void blockOverlay(const char *title, const char *help, uint16_t color) {
  display->fillRoundRect(75, 115, 330, 84, 8, COLOR_PANEL);
  display->drawRoundRect(75, 115, 330, 84, 8, color);
  display->setTextSize(2); display->setTextColor(color, COLOR_PANEL);
  display->setCursor(165, 129); display->print(title);
  display->setTextSize(1); display->setTextColor(COLOR_WHITE, COLOR_PANEL);
  display->setCursor(105, 170); display->print(help);
}

static void updateBlocks(uint32_t now, bool firePressed, bool startPressed, bool stickPressed) {
  if (blockOver) {
    if (firePressed || startPressed || stickPressed) blockStartGame(now);
  } else if (startPressed || stickPressed) {
    blockPaused = !blockPaused; blockDirty = true;
    blockLastFallAt = now; blockLastHorizontalAt = now - 160;
  } else if (!blockPaused) {
    float x = axisAmount(analogRead(PIN_JOY_X), joystickCenterX);
    float y = axisAmount(analogRead(PIN_JOY_Y), joystickCenterY);
    if (fabsf(x) > 0.55f && now - blockLastHorizontalAt >= 150) {
      blockMove(x < 0 ? 1 : -1, 0);
      blockLastHorizontalAt = now;
    }
    if (firePressed) blockRotate();
    uint32_t level = blockLines / 10;
    uint32_t fallInterval = level >= 10 ? 100 : 700 - level * 60;
    if (buttonBomb.down() || y < -0.55f) fallInterval = 45;
    if (now - blockLastFallAt >= fallInterval) {
      blockLastFallAt = now;
      uint32_t oldScore = blockScore;
      uint16_t oldLines = blockLines;
      uint8_t oldNext = blockNext;
      blockFall();
      if (!blockDirty && (oldScore != blockScore || oldLines != blockLines || oldNext != blockNext)) blockDrawStats();
    }
    if (!blockDirty) blockDrawBoard(false);
  }
  if (blockDirty) {
    blockDrawBoard(true);
    if (blockPaused) blockOverlay("PAUSED", "C CONTINUE   HOLD C FOR MENU", COLOR_YELLOW);
    else if (blockOver) blockOverlay("GAME OVER", "A RETRY   HOLD C FOR MENU", COLOR_RED);
    blockDirty = false;
  }
}
