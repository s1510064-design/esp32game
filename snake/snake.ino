#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <esp_system.h>

// Same confirmed NodeMCU-32S wiring as the space shooter.
static const uint8_t PIN_TFT_CS = 14;
static const uint8_t PIN_TFT_RST = 22;
static const uint8_t PIN_TFT_DC = 21;
static const uint8_t PIN_TFT_MOSI = 23;
static const uint8_t PIN_TFT_SCK = 18;
static const uint8_t PIN_TFT_MISO = 19;

static const uint8_t PIN_JOY_X = 34;
static const uint8_t PIN_JOY_Y = 35;
static const uint8_t PIN_JOY_SW = 25;
static const uint8_t PIN_BUTTON_A = 26;
static const uint8_t PIN_BUTTON_B = 27;
static const uint8_t PIN_BUTTON_C = 33;
static const uint8_t PIN_BUZZER = 13;

// Reserved for a future OLED. This game does not use I2C.
static const uint8_t PIN_OLED_SDA_RESERVED = 32;
static const uint8_t PIN_OLED_SCL_RESERVED = 17;

Arduino_DataBus *displayBus = new Arduino_ESP32SPI(
    PIN_TFT_DC, PIN_TFT_CS, PIN_TFT_SCK, PIN_TFT_MOSI, PIN_TFT_MISO);
Arduino_GFX *display = new Arduino_ST7796(displayBus, PIN_TFT_RST, 1, true);

static const uint16_t COLOR_BG = 0x0008;
static const uint16_t COLOR_PANEL = 0x1084;
static const uint16_t COLOR_WHITE = 0xFFFF;
static const uint16_t COLOR_CYAN = 0x07FF;
static const uint16_t COLOR_GREEN = 0x07E0;
static const uint16_t COLOR_HEAD = 0xBFEF;
static const uint16_t COLOR_FOOD = 0xF986;
static const uint16_t COLOR_RED = 0xF800;
static const uint16_t COLOR_YELLOW = 0xFFE0;
static const uint16_t COLOR_GRID = 0x18E3;
static const uint16_t COLOR_DIM = 0x7BEF;

static const uint8_t CELL_SIZE = 16;
static const uint8_t GRID_COLS = 30;
static const uint8_t GRID_ROWS = 18;
static const uint16_t MAX_CELLS = GRID_COLS * GRID_ROWS;
static const int16_t GRID_TOP = 32;

enum Direction : uint8_t { DIR_UP, DIR_RIGHT, DIR_DOWN, DIR_LEFT };
enum GameState : uint8_t { STATE_TITLE, STATE_PLAYING, STATE_PAUSED, STATE_OVER };

class DebouncedButton {
 public:
  explicit DebouncedButton(uint8_t pin) : pin_(pin) {}

  void begin() {
    pinMode(pin_, INPUT_PULLUP);
    stable_ = digitalRead(pin_);
    lastSample_ = stable_;
    changedAt_ = millis();
  }

  bool update(uint32_t now) {
    bool sample = digitalRead(pin_);
    if (sample != lastSample_) {
      lastSample_ = sample;
      changedAt_ = now;
    }
    if ((now - changedAt_) >= 24 && sample != stable_) {
      stable_ = sample;
      return stable_ == LOW;
    }
    return false;
  }

  bool down() const { return stable_ == LOW; }

 private:
  uint8_t pin_;
  bool stable_ = HIGH;
  bool lastSample_ = HIGH;
  uint32_t changedAt_ = 0;
};

DebouncedButton buttonFast(PIN_BUTTON_A);
DebouncedButton buttonSlow(PIN_BUTTON_B);
DebouncedButton buttonStart(PIN_BUTTON_C);
DebouncedButton joystickPress(PIN_JOY_SW);

int16_t screenWidth = 480;
int16_t screenHeight = 320;
int16_t joystickCenterX = 2048;
int16_t joystickCenterY = 2048;
int16_t snakeX[MAX_CELLS];
int16_t snakeY[MAX_CELLS];
uint16_t snakeLength = 4;
int16_t foodX = 0;
int16_t foodY = 0;
uint32_t score = 0;
uint32_t bestScore = 0;
uint32_t lastMoveAt = 0;
uint32_t lastInputReportAt = 0;
Direction direction = DIR_RIGHT;
Direction requestedDirection = DIR_RIGHT;
GameState gameState = STATE_TITLE;
bool screenDirty = true;
bool won = false;

static int16_t pixelX(int16_t cellX) { return cellX * CELL_SIZE; }
static int16_t pixelY(int16_t cellY) { return GRID_TOP + cellY * CELL_SIZE; }

static void drawCell(int16_t x, int16_t y, uint16_t color) {
  display->fillRoundRect(pixelX(x) + 2, pixelY(y) + 2,
                         CELL_SIZE - 4, CELL_SIZE - 4, 4, color);
}

static void clearCell(int16_t x, int16_t y) {
  display->fillRect(pixelX(x) + 1, pixelY(y) + 1,
                    CELL_SIZE - 2, CELL_SIZE - 2, COLOR_BG);
}

static void drawGrid() {
  display->fillRect(0, GRID_TOP, screenWidth, screenHeight - GRID_TOP, COLOR_BG);
  for (uint8_t x = 0; x <= GRID_COLS; ++x) {
    display->drawFastVLine(x * CELL_SIZE, GRID_TOP,
                           GRID_ROWS * CELL_SIZE, COLOR_GRID);
  }
  for (uint8_t y = 0; y <= GRID_ROWS; ++y) {
    display->drawFastHLine(0, GRID_TOP + y * CELL_SIZE,
                           GRID_COLS * CELL_SIZE, COLOR_GRID);
  }
}

static void drawHud() {
  display->fillRect(0, 0, screenWidth, GRID_TOP, COLOR_PANEL);
  display->drawFastHLine(0, GRID_TOP - 1, screenWidth, COLOR_CYAN);
  display->setTextSize(1);
  display->setTextColor(COLOR_WHITE, COLOR_PANEL);
  display->setCursor(8, 11);
  display->print("SCORE ");
  display->print(score);
  display->setCursor(178, 11);
  display->print("LENGTH ");
  display->print(snakeLength);
  display->setCursor(screenWidth - 126, 11);
  display->print("BEST ");
  display->print(bestScore);
}

static void drawFood() {
  int16_t cx = pixelX(foodX) + CELL_SIZE / 2;
  int16_t cy = pixelY(foodY) + CELL_SIZE / 2;
  display->fillCircle(cx, cy, 6, COLOR_FOOD);
  display->drawPixel(cx - 2, cy - 2, COLOR_WHITE);
}

static void drawCurrentSnake() {
  for (int16_t i = snakeLength - 1; i >= 0; --i) {
    drawCell(snakeX[i], snakeY[i], i == 0 ? COLOR_HEAD : COLOR_GREEN);
  }
}

static void drawPanelMessage(const char *title, const char *line1,
                             const char *line2, uint16_t color) {
  display->fillRoundRect(78, 104, screenWidth - 156, 116, 10, COLOR_PANEL);
  display->drawRoundRect(78, 104, screenWidth - 156, 116, 10, color);
  display->setTextSize(2);
  display->setTextColor(color, COLOR_PANEL);
  display->setCursor(166, 122);
  display->print(title);
  display->setTextSize(1);
  display->setTextColor(COLOR_WHITE, COLOR_PANEL);
  display->setCursor(132, 163);
  display->print(line1);
  display->setCursor(132, 184);
  display->print(line2);
}

static void drawTitle() {
  display->fillScreen(COLOR_BG);
  for (uint8_t i = 0; i < 54; ++i) {
    display->drawPixel(random(0, screenWidth), random(0, screenHeight), COLOR_GRID);
  }
  display->setTextColor(COLOR_GREEN, COLOR_BG);
  display->setTextSize(3);
  display->setCursor(183, 55);
  display->print("SNAKE");
  display->setTextSize(1);
  display->setTextColor(COLOR_CYAN, COLOR_BG);
  display->setCursor(151, 91);
  display->print("CLASSIC ARCADE GAME");

  for (uint8_t i = 0; i < 5; ++i) {
    drawCell(11 + i, 8, i == 4 ? COLOR_HEAD : COLOR_GREEN);
  }
  display->fillCircle(285, 8 * CELL_SIZE + GRID_TOP + 8, 6, COLOR_FOOD);
  display->setTextColor(COLOR_YELLOW, COLOR_BG);
  display->setCursor(126, 231);
  display->print("PRESS A / C / STICK TO START");
  display->setTextColor(COLOR_DIM, COLOR_BG);
  display->setCursor(117, 254);
  display->print("JOYSTICK: TURN    A: FAST    B: SLOW");
  display->setCursor(153, 274);
  display->print("C OR STICK: PAUSE");
}

static void drawGameBoard() {
  display->fillScreen(COLOR_BG);
  drawGrid();
  drawHud();
  drawFood();
  drawCurrentSnake();
}

static void drawPaused() {
  drawGameBoard();
  drawPanelMessage("PAUSED", "PRESS C OR STICK TO CONTINUE", "A FAST   B SLOW", COLOR_YELLOW);
}

static void drawGameOver() {
  drawGameBoard();
  drawPanelMessage(won ? "YOU WIN" : "GAME OVER",
                   "PRESS C OR STICK TO PLAY AGAIN",
                   "A FAST   B SLOW", won ? COLOR_GREEN : COLOR_RED);
}

static void calibrateJoystick() {
  long sumX = 0;
  long sumY = 0;
  for (uint8_t i = 0; i < 24; ++i) {
    sumX += analogRead(PIN_JOY_X);
    sumY += analogRead(PIN_JOY_Y);
    delay(5);
  }
  joystickCenterX = sumX / 24;
  joystickCenterY = sumY / 24;
  Serial.printf("Joystick center x=%d y=%d. Keep stick centered at startup.\n",
                joystickCenterX, joystickCenterY);
}

static bool isOpposite(Direction a, Direction b) {
  return (a == DIR_UP && b == DIR_DOWN) ||
         (a == DIR_DOWN && b == DIR_UP) ||
         (a == DIR_LEFT && b == DIR_RIGHT) ||
         (a == DIR_RIGHT && b == DIR_LEFT);
}

static void sampleJoystickDirection() {
  int16_t dx = analogRead(PIN_JOY_X) - joystickCenterX;
  int16_t dy = analogRead(PIN_JOY_Y) - joystickCenterY;
  const int16_t deadZone = 620;
  Direction candidate = direction;
  if (abs(dx) > deadZone || abs(dy) > deadZone) {
    if (abs(dx) >= abs(dy)) {
      // This X polarity matches the confirmed physical left/right direction.
      candidate = dx < 0 ? DIR_RIGHT : DIR_LEFT;
    } else {
      candidate = dy > 0 ? DIR_UP : DIR_DOWN;
    }
  }
  if (!isOpposite(candidate, direction)) {
    requestedDirection = candidate;
  }
}

static bool isSnakeCell(int16_t x, int16_t y) {
  for (uint16_t i = 0; i < snakeLength; ++i) {
    if (snakeX[i] == x && snakeY[i] == y) return true;
  }
  return false;
}

static void placeFood() {
  for (uint16_t attempt = 0; attempt < MAX_CELLS; ++attempt) {
    int16_t x = random(0, GRID_COLS);
    int16_t y = random(0, GRID_ROWS);
    if (!isSnakeCell(x, y)) {
      foodX = x;
      foodY = y;
      return;
    }
  }
  won = true;
  gameState = STATE_OVER;
  screenDirty = true;
}

static void startGame() {
  snakeLength = 4;
  int16_t startX = GRID_COLS / 2;
  int16_t startY = GRID_ROWS / 2;
  for (uint16_t i = 0; i < snakeLength; ++i) {
    snakeX[i] = startX - i;
    snakeY[i] = startY;
  }
  direction = DIR_RIGHT;
  requestedDirection = DIR_RIGHT;
  score = 0;
  won = false;
  placeFood();
  gameState = STATE_PLAYING;
  lastMoveAt = millis();
  screenDirty = true;
  tone(PIN_BUZZER, 1050, 90);
}

static void endGame(bool victory) {
  won = victory;
  if (score > bestScore) bestScore = score;
  gameState = STATE_OVER;
  screenDirty = true;
  tone(PIN_BUZZER, victory ? 1180 : 260, victory ? 180 : 320);
}

static void moveSnake() {
  direction = requestedDirection;
  int16_t nextX = snakeX[0];
  int16_t nextY = snakeY[0];
  switch (direction) {
    case DIR_UP: --nextY; break;
    case DIR_RIGHT: ++nextX; break;
    case DIR_DOWN: ++nextY; break;
    case DIR_LEFT: --nextX; break;
  }

  if (nextX < 0 || nextX >= GRID_COLS || nextY < 0 || nextY >= GRID_ROWS) {
    endGame(false);
    return;
  }

  bool eating = nextX == foodX && nextY == foodY;
  uint16_t collisionLimit = eating ? snakeLength : snakeLength - 1;
  for (uint16_t i = 0; i < collisionLimit; ++i) {
    if (snakeX[i] == nextX && snakeY[i] == nextY) {
      endGame(false);
      return;
    }
  }

  int16_t oldTailX = snakeX[snakeLength - 1];
  int16_t oldTailY = snakeY[snakeLength - 1];
  if (eating && snakeLength >= MAX_CELLS) {
    endGame(true);
    return;
  }
  if (!eating) {
    clearCell(oldTailX, oldTailY);
  } else {
    for (int32_t i = snakeLength; i > 0; --i) {
      snakeX[i] = snakeX[i - 1];
      snakeY[i] = snakeY[i - 1];
    }
    ++snakeLength;
  }
  if (!eating) {
    for (int32_t i = snakeLength - 1; i > 0; --i) {
      snakeX[i] = snakeX[i - 1];
      snakeY[i] = snakeY[i - 1];
    }
  }
  snakeX[0] = nextX;
  snakeY[0] = nextY;

  if (snakeLength > 1) {
    drawCell(snakeX[1], snakeY[1], COLOR_GREEN);
  }
  drawCell(snakeX[0], snakeY[0], COLOR_HEAD);

  if (eating) {
    score += 10;
    tone(PIN_BUZZER, 880 + min((uint32_t)score * 2, (uint32_t)700), 70);
    placeFood();
    if (gameState == STATE_PLAYING) drawFood();
    drawHud();
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_JOY_X, INPUT);
  pinMode(PIN_JOY_Y, INPUT);
  analogReadResolution(12);
  buttonFast.begin();
  buttonSlow.begin();
  buttonStart.begin();
  joystickPress.begin();
  randomSeed(esp_random());

  if (!display->begin(26000000)) {
    Serial.println("ST7796S display initialization failed");
    while (true) delay(1000);
  }
  display->setRotation(1);
  display->setTextWrap(false);
  screenWidth = display->width();
  screenHeight = display->height();
  calibrateJoystick();
  drawTitle();
  screenDirty = false;
  Serial.println("Snake ready. Press C or joystick switch to start.");
}

void loop() {
  uint32_t now = millis();
  buttonFast.update(now);
  buttonSlow.update(now);
  bool startPressed = buttonStart.update(now);
  bool stickPressed = joystickPress.update(now);

  if (now - lastInputReportAt >= 1000) {
    lastInputReportAt = now;
    Serial.printf("SNAKE x=%d y=%d A=%d B=%d C=%d SW=%d head=%d,%d len=%u score=%lu\n",
                  analogRead(PIN_JOY_X), analogRead(PIN_JOY_Y),
                  buttonFast.down(), buttonSlow.down(), buttonStart.down(), joystickPress.down(),
                  snakeX[0], snakeY[0], snakeLength, (unsigned long)score);
  }

  if (gameState == STATE_TITLE) {
    if (startPressed || stickPressed || buttonFast.down()) {
      startGame();
    }
  } else if (gameState == STATE_PLAYING) {
    if (startPressed || stickPressed) {
      gameState = STATE_PAUSED;
      screenDirty = true;
    } else {
      sampleJoystickDirection();
      uint32_t interval = buttonFast.down() ? 118 : (buttonSlow.down() ? 310 : 220);
      if (now - lastMoveAt >= interval) {
        lastMoveAt = now;
        moveSnake();
      }
    }
  } else if (gameState == STATE_PAUSED) {
    if (startPressed || stickPressed) {
      gameState = STATE_PLAYING;
      lastMoveAt = now;
      screenDirty = true;
    }
  } else if (gameState == STATE_OVER) {
    if (startPressed || stickPressed) {
      startGame();
    }
  }

  if (screenDirty) {
    if (gameState == STATE_PLAYING) {
      drawGameBoard();
    } else if (gameState == STATE_PAUSED) {
      drawPaused();
    } else if (gameState == STATE_OVER) {
      drawGameOver();
    }
    screenDirty = false;
  }
}
