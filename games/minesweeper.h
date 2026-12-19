#pragma once

static const uint8_t MINES_ROWS = 8, MINES_COLS = 10, MINES_COUNT = 12;
static const int16_t MINES_X = 24, MINES_Y = 52, MINES_CELL = 29;
struct MineCell { bool mine, revealed, flagged; uint8_t adjacent; };
MineCell mineCells[MINES_ROWS][MINES_COLS];
uint8_t mineDrawn[MINES_ROWS][MINES_COLS];
uint8_t mineRow, mineCol, mineRevealed, mineFlags;
bool mineGenerated, minePaused, mineOver, mineWon, mineDirty, mineStickReady;

static void mineStartGame() {
  memset(mineCells, 0, sizeof(mineCells));
  mineRow = 0; mineCol = 0; mineRevealed = 0; mineFlags = 0;
  mineGenerated = false; minePaused = false; mineOver = false; mineWon = false;
  mineDirty = true; mineStickReady = false;
  tone(PIN_BUZZER, 900, 60);
}

static bool mineInside(int row, int col) {
  return row >= 0 && row < MINES_ROWS && col >= 0 && col < MINES_COLS;
}

static void mineGenerate(uint8_t safeRow, uint8_t safeCol) {
  uint8_t placed = 0;
  while (placed < MINES_COUNT) {
    uint8_t row = random(MINES_ROWS), col = random(MINES_COLS);
    if (abs((int)row - safeRow) <= 1 && abs((int)col - safeCol) <= 1) continue;
    if (mineCells[row][col].mine) continue;
    mineCells[row][col].mine = true;
    ++placed;
  }
  for (uint8_t row = 0; row < MINES_ROWS; ++row) {
    for (uint8_t col = 0; col < MINES_COLS; ++col) {
      for (int dr = -1; dr <= 1; ++dr)
        for (int dc = -1; dc <= 1; ++dc)
          if ((dr || dc) && mineInside(row + dr, col + dc) && mineCells[row + dr][col + dc].mine)
            ++mineCells[row][col].adjacent;
    }
  }
  mineGenerated = true;
}

static void mineToggleFlag() {
  MineCell &cell = mineCells[mineRow][mineCol];
  if (cell.revealed || mineOver || minePaused) return;
  cell.flagged = !cell.flagged;
  if (cell.flagged) ++mineFlags; else --mineFlags;
  tone(PIN_BUZZER, 650, 30);
}

static void mineReveal(uint8_t row, uint8_t col) {
  if (mineOver || minePaused || mineCells[row][col].flagged || mineCells[row][col].revealed) return;
  if (!mineGenerated) mineGenerate(row, col);
  if (mineCells[row][col].mine) {
    mineCells[row][col].revealed = true;
    mineOver = true; mineWon = false; mineDirty = true;
    tone(PIN_BUZZER, 220, 200);
    return;
  }
  // Mark when enqueuing so each cell occupies at most one queue slot.
  uint8_t queue[MINES_ROWS * MINES_COLS], head = 0, tail = 0;
  mineCells[row][col].revealed = true; ++mineRevealed;
  queue[tail++] = row * MINES_COLS + col;
  while (head < tail) {
    uint8_t id = queue[head++], r = id / MINES_COLS, c = id % MINES_COLS;
    if (mineCells[r][c].adjacent != 0) continue;
    for (int dr = -1; dr <= 1; ++dr) {
      for (int dc = -1; dc <= 1; ++dc) {
        int nr = r + dr, nc = c + dc;
        if ((!dr && !dc) || !mineInside(nr, nc)) continue;
        MineCell &next = mineCells[nr][nc];
        if (next.revealed || next.flagged || next.mine) continue;
        next.revealed = true; ++mineRevealed;
        queue[tail++] = nr * MINES_COLS + nc;
      }
    }
  }
  if (mineRevealed == MINES_ROWS * MINES_COLS - MINES_COUNT) {
    mineWon = true; mineOver = true; mineDirty = true;
    tone(PIN_BUZZER, 1200, 180);
  } else tone(PIN_BUZZER, 850, 30);
}

static uint8_t mineCellAppearance(uint8_t row, uint8_t col) {
  const MineCell &cell = mineCells[row][col];
  return (cell.revealed ? 1 : 0) | (cell.flagged ? 2 : 0) |
         ((mineOver && !mineWon && cell.mine) ? 4 : 0) |
         ((row == mineRow && col == mineCol) ? 8 : 0) | (cell.adjacent << 4);
}

static void mineDrawCell(uint8_t row, uint8_t col) {
  MineCell &cell = mineCells[row][col];
  int x = MINES_X + col * MINES_CELL, y = MINES_Y + row * MINES_CELL;
  uint16_t bg = cell.revealed ? 0xBDF7 : COLOR_PANEL;
  if (mineOver && !mineWon && cell.mine) bg = cell.revealed ? COLOR_RED : COLOR_PANEL;
  display->fillRect(x, y, MINES_CELL - 2, MINES_CELL - 2, bg);
  if (mineOver && !mineWon && cell.mine) {
    display->fillCircle(x + 13, y + 13, 6, cell.revealed ? COLOR_WHITE : COLOR_RED);
  } else if (cell.flagged && !cell.revealed) {
    display->drawFastVLine(x + 9, y + 5, 17, COLOR_WHITE);
    display->fillTriangle(x + 10, y + 5, x + 21, y + 9, x + 10, y + 14, COLOR_RED);
  } else if (cell.revealed && cell.adjacent) {
    const uint16_t colors[] = {COLOR_BG, 0x001F, 0x0400, COLOR_RED, 0x8010, 0xA000, 0x0410, COLOR_BG, COLOR_DIM};
    display->setTextSize(2); display->setTextColor(colors[cell.adjacent], bg);
    display->setCursor(x + 8, y + 6); display->print(cell.adjacent);
  }
  if (row == mineRow && col == mineCol)
    display->drawRect(x, y, MINES_CELL - 2, MINES_CELL - 2, COLOR_YELLOW);
  mineDrawn[row][col] = mineCellAppearance(row, col);
}

static void mineDrawBoard(bool full) {
  if (full) {
    display->fillScreen(COLOR_BG);
    display->fillRect(0, 0, screenWidth, 36, COLOR_PANEL);
    display->drawFastHLine(0, 35, screenWidth, COLOR_CYAN);
    display->setTextSize(2); display->setTextColor(COLOR_CYAN, COLOR_PANEL);
    display->setCursor(24, 10); display->print("MINESWEEPER");
    display->setTextSize(1); display->setTextColor(COLOR_WHITE, COLOR_BG);
    display->setCursor(330, 105); display->print("STICK: MOVE");
    display->setCursor(330, 125); display->print("RED A: OPEN");
    display->setCursor(330, 145); display->print("GREEN B: FLAG");
    display->setCursor(330, 165); display->print("BLUE C: PAUSE");
    display->setCursor(330, 185); display->print("HOLD C: MENU");
    memset(mineDrawn, 255, sizeof(mineDrawn));
  }
  display->fillRect(330, 61, 145, 25, COLOR_BG);
  display->setTextSize(1); display->setTextColor(COLOR_YELLOW, COLOR_BG);
  display->setCursor(330, 68); display->print("FLAGS "); display->print(mineFlags);
  display->print(" / "); display->print(MINES_COUNT);
  for (uint8_t row = 0; row < MINES_ROWS; ++row)
    for (uint8_t col = 0; col < MINES_COLS; ++col)
      if (mineDrawn[row][col] != mineCellAppearance(row, col)) mineDrawCell(row, col);
}

static void mineOverlay(const char *title, const char *help, uint16_t color) {
  display->fillRoundRect(75, 114, 330, 84, 8, COLOR_PANEL);
  display->drawRoundRect(75, 114, 330, 84, 8, color);
  display->setTextSize(2); display->setTextColor(color, COLOR_PANEL);
  display->setCursor(165, 128); display->print(title);
  display->setTextSize(1); display->setTextColor(COLOR_WHITE, COLOR_PANEL);
  display->setCursor(103, 169); display->print(help);
}

static void updateMines(bool firePressed, bool bombPressed, bool startPressed, bool stickPressed) {
  if (mineOver) {
    if (firePressed || startPressed || stickPressed) mineStartGame();
  } else if (startPressed || stickPressed) {
    minePaused = !minePaused; mineStickReady = false; mineDirty = true;
  } else if (!minePaused) {
    float x = axisAmount(analogRead(PIN_JOY_X), joystickCenterX);
    float y = axisAmount(analogRead(PIN_JOY_Y), joystickCenterY);
    if (fabsf(x) < 0.25f && fabsf(y) < 0.25f) mineStickReady = true;
    else if (mineStickReady && (fabsf(x) > 0.55f || fabsf(y) > 0.55f)) {
      uint8_t oldRow = mineRow, oldCol = mineCol;
      if (fabsf(x) > fabsf(y)) {
        if (x < 0 && mineCol + 1 < MINES_COLS) ++mineCol;
        else if (x > 0 && mineCol > 0) --mineCol;
      } else {
        if (y > 0 && mineRow > 0) --mineRow;
        else if (y < 0 && mineRow + 1 < MINES_ROWS) ++mineRow;
      }
      mineStickReady = false;
      if (!mineDirty) { mineDrawCell(oldRow, oldCol); mineDrawCell(mineRow, mineCol); }
    }
    if (bombPressed) { mineToggleFlag(); if (!mineDirty) mineDrawBoard(false); }
    if (firePressed) { mineReveal(mineRow, mineCol); if (!mineDirty) mineDrawBoard(false); }
  }
  if (mineDirty) {
    mineDrawBoard(true);
    if (minePaused) mineOverlay("PAUSED", "C CONTINUE   HOLD C FOR MENU", COLOR_YELLOW);
    else if (mineOver) mineOverlay(mineWon ? "YOU WIN" : "GAME OVER", "A RETRY   HOLD C FOR MENU", mineWon ? COLOR_GREEN : COLOR_RED);
    mineDirty = false;
  }
}
