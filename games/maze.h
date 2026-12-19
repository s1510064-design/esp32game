#pragma once

// Randomly carved 13 x 11 maze. Each cell stores its four walls.
static const uint8_t MAZE_COLS = 13, MAZE_ROWS = 11;
static const uint16_t MAZE_TOTAL = MAZE_COLS * MAZE_ROWS;
static const int16_t MAZE_X = 20, MAZE_Y = 53, MAZE_CELL = 20;
static const int8_t mazeDx[4] = {0, 1, 0, -1};
static const int8_t mazeDy[4] = {-1, 0, 1, 0};
static const uint8_t mazeWall[4] = {1, 2, 4, 8};
uint8_t mazeWalls[MAZE_TOTAL];
uint8_t mazePos, mazeHintPos, mazeHints;
uint16_t mazeMoves;
bool mazePaused, mazeWon, mazeDirty, mazeStickReady;
static const uint8_t MAZE_NO_HINT = 255;

static int mazeNeighbor(uint8_t cell, uint8_t direction) {
  int x = cell % MAZE_COLS + mazeDx[direction];
  int y = cell / MAZE_COLS + mazeDy[direction];
  if (x < 0 || x >= MAZE_COLS || y < 0 || y >= MAZE_ROWS) return -1;
  return y * MAZE_COLS + x;
}

static void mazeGenerate() {
  uint8_t stack[MAZE_TOTAL], visited[MAZE_TOTAL] = {0};
  uint16_t depth = 1;
  memset(mazeWalls, 15, sizeof(mazeWalls));
  stack[0] = 0; visited[0] = 1;
  while (depth) {
    uint8_t current = stack[depth - 1], options[4], count = 0;
    for (uint8_t d = 0; d < 4; ++d) {
      int next = mazeNeighbor(current, d);
      if (next >= 0 && !visited[next]) options[count++] = d;
    }
    if (!count) { --depth; continue; }
    uint8_t d = options[random(count)];
    uint8_t next = (uint8_t)mazeNeighbor(current, d);
    mazeWalls[current] &= ~mazeWall[d];
    mazeWalls[next] &= ~mazeWall[(d + 2) % 4];
    visited[next] = 1;
    stack[depth++] = next;
  }
}

static void mazeStartGame() {
  mazeGenerate();
  mazePos = 0; mazeHintPos = MAZE_NO_HINT; mazeHints = 3; mazeMoves = 0;
  mazePaused = false; mazeWon = false; mazeDirty = true; mazeStickReady = false;
  tone(PIN_BUZZER, 900, 70);
}

// Breadth-first search returns the next cell on a path from the player to the exit.
static int mazeNextHint() {
  uint8_t queue[MAZE_TOTAL];
  int16_t previous[MAZE_TOTAL];
  for (uint16_t i = 0; i < MAZE_TOTAL; ++i) previous[i] = -1;
  uint16_t head = 0, tail = 0;
  queue[tail++] = mazePos; previous[mazePos] = mazePos;
  while (head < tail && previous[MAZE_TOTAL - 1] < 0) {
    uint8_t current = queue[head++];
    for (uint8_t d = 0; d < 4; ++d) {
      int next = mazeNeighbor(current, d);
      if (next < 0 || (mazeWalls[current] & mazeWall[d]) || previous[next] >= 0) continue;
      previous[next] = current;
      queue[tail++] = (uint8_t)next;
    }
  }
  int cell = MAZE_TOTAL - 1;
  if (previous[cell] < 0 || cell == mazePos) return -1;
  while (previous[cell] != mazePos) cell = previous[cell];
  return cell;
}

static bool mazeShowHint() {
  if (mazePaused || mazeWon || mazeHints == 0 || mazeHintPos != MAZE_NO_HINT) return false;
  int next = mazeNextHint();
  if (next < 0) return false;
  mazeHintPos = (uint8_t)next; --mazeHints;
  tone(PIN_BUZZER, 700, 50);
  return true;
}

static bool mazeStep(uint8_t direction) {
  if (mazePaused || mazeWon || direction >= 4 || (mazeWalls[mazePos] & mazeWall[direction])) return false;
  int next = mazeNeighbor(mazePos, direction);
  if (next < 0) return false;
  mazePos = (uint8_t)next;
  mazeHintPos = MAZE_NO_HINT;
  ++mazeMoves;
  if (mazePos == MAZE_TOTAL - 1) {
    mazeWon = true; mazeDirty = true;
    tone(PIN_BUZZER, 1250, 180);
  } else tone(PIN_BUZZER, 750, 20);
  return true;
}

static void mazeDrawCell(uint8_t cell) {
  int x = MAZE_X + (cell % MAZE_COLS) * MAZE_CELL;
  int y = MAZE_Y + (cell / MAZE_COLS) * MAZE_CELL;
  display->fillRect(x + 1, y + 1, MAZE_CELL - 1, MAZE_CELL - 1, COLOR_BG);
  if (cell == MAZE_TOTAL - 1) display->fillRect(x + 5, y + 5, 11, 11, COLOR_GREEN);
  if (cell == mazeHintPos) display->fillCircle(x + 10, y + 10, 4, COLOR_YELLOW);
  if (cell == mazePos) display->fillCircle(x + 10, y + 10, 7, COLOR_CYAN);
}

static void mazeDrawStats() {
  display->fillRect(305, 57, 170, 55, COLOR_BG);
  display->setTextSize(1); display->setTextColor(COLOR_WHITE, COLOR_BG);
  display->setCursor(308, 65); display->print("MOVES "); display->print(mazeMoves);
  display->setCursor(308, 88); display->print("HINTS "); display->print(mazeHints);
}

static void mazeDrawBoard() {
  display->fillScreen(COLOR_BG);
  display->fillRect(0, 0, screenWidth, 36, COLOR_PANEL);
  display->drawFastHLine(0, 35, screenWidth, COLOR_CYAN);
  display->setTextSize(2); display->setTextColor(COLOR_CYAN, COLOR_PANEL);
  display->setCursor(20, 10); display->print("MAZE RUNNER");
  display->setTextSize(1); display->setTextColor(COLOR_WHITE, COLOR_BG);
  display->setCursor(308, 140); display->print("STICK: MOVE");
  display->setCursor(308, 160); display->print("GREEN B: HINT");
  display->setCursor(308, 180); display->print("BLUE C: PAUSE");
  display->setCursor(308, 200); display->print("HOLD C: MENU");
  display->setTextColor(COLOR_GREEN, COLOR_BG);
  display->setCursor(308, 232); display->print("GREEN = EXIT");
  mazeDrawStats();
  for (uint16_t cell = 0; cell < MAZE_TOTAL; ++cell) {
    int x = MAZE_X + (cell % MAZE_COLS) * MAZE_CELL;
    int y = MAZE_Y + (cell / MAZE_COLS) * MAZE_CELL;
    mazeDrawCell((uint8_t)cell);
    if (mazeWalls[cell] & 1) display->drawFastHLine(x, y, MAZE_CELL + 1, COLOR_WHITE);
    if (mazeWalls[cell] & 2) display->drawFastVLine(x + MAZE_CELL, y, MAZE_CELL + 1, COLOR_WHITE);
    if (mazeWalls[cell] & 4) display->drawFastHLine(x, y + MAZE_CELL, MAZE_CELL + 1, COLOR_WHITE);
    if (mazeWalls[cell] & 8) display->drawFastVLine(x, y, MAZE_CELL + 1, COLOR_WHITE);
  }
}

static void mazeOverlay(const char *title, const char *help, uint16_t color) {
  display->fillRoundRect(75, 115, 330, 84, 8, COLOR_PANEL);
  display->drawRoundRect(75, 115, 330, 84, 8, color);
  display->setTextSize(2); display->setTextColor(color, COLOR_PANEL);
  display->setCursor(165, 129); display->print(title);
  display->setTextSize(1); display->setTextColor(COLOR_WHITE, COLOR_PANEL);
  display->setCursor(105, 170); display->print(help);
}

static void updateMaze(bool firePressed, bool bombPressed, bool startPressed, bool stickPressed) {
  if (mazeWon) {
    if (firePressed || startPressed || stickPressed) mazeStartGame();
  } else if (startPressed || stickPressed) {
    mazePaused = !mazePaused; mazeStickReady = false; mazeDirty = true;
  } else if (!mazePaused) {
    if (bombPressed && mazeShowHint() && !mazeDirty) {
      mazeDrawCell(mazeHintPos); mazeDrawStats();
    }
    float x = axisAmount(analogRead(PIN_JOY_X), joystickCenterX);
    float y = axisAmount(analogRead(PIN_JOY_Y), joystickCenterY);
    if (fabsf(x) < 0.25f && fabsf(y) < 0.25f) mazeStickReady = true;
    else if (mazeStickReady && (fabsf(x) > 0.55f || fabsf(y) > 0.55f)) {
      uint8_t direction = fabsf(x) > fabsf(y) ? (x < 0 ? 1 : 3) : (y > 0 ? 0 : 2);
      uint8_t oldPos = mazePos, oldHint = mazeHintPos;
      mazeStickReady = false;
      if (mazeStep(direction) && !mazeDirty) {
        mazeDrawCell(oldPos);
        if (oldHint != MAZE_NO_HINT && oldHint != mazePos) mazeDrawCell(oldHint);
        mazeDrawCell(mazePos); mazeDrawStats();
      }
    }
  }
  if (mazeDirty) {
    mazeDrawBoard();
    if (mazePaused) mazeOverlay("PAUSED", "C CONTINUE   HOLD C FOR MENU", COLOR_YELLOW);
    else if (mazeWon) mazeOverlay("YOU WIN", "A NEW MAZE   HOLD C FOR MENU", COLOR_GREEN);
    mazeDirty = false;
  }
}
