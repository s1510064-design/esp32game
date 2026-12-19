#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <esp_system.h>
#include <math.h>

// Confirmed wiring from the user's diagram.
static const int PIN_TFT_CS = 14;
static const int PIN_TFT_RST = 22;
static const int PIN_TFT_DC = 21;
static const int PIN_TFT_MOSI = 23;
static const int PIN_TFT_SCK = 18;
static const int PIN_TFT_MISO = 19;

static const int PIN_JOY_X = 34;
static const int PIN_JOY_Y = 35;
static const int PIN_JOY_SW = 25;
static const int PIN_BUTTON_A = 26;
static const int PIN_BUTTON_B = 27;
static const int PIN_BUTTON_C = 33;
static const int PIN_BUZZER = 13;

// OLED I2C pins are reserved and intentionally unused by this sketch.
static const int PIN_OLED_SDA_RESERVED = 32;
static const int PIN_OLED_SCL_RESERVED = 17;

Arduino_DataBus *displayBus = new Arduino_ESP32SPI(
    PIN_TFT_DC, PIN_TFT_CS, PIN_TFT_SCK, PIN_TFT_MOSI, PIN_TFT_MISO);
Arduino_GFX *display = new Arduino_ST7796(displayBus, PIN_TFT_RST, 1, true);

static const uint16_t COLOR_BG = 0x0008;
static const uint16_t COLOR_PANEL = 0x1084;
static const uint16_t COLOR_WHITE = 0xFFFF;
static const uint16_t COLOR_CYAN = 0x07FF;
static const uint16_t COLOR_YELLOW = 0xFFE0;
static const uint16_t COLOR_RED = 0xF800;
static const uint16_t COLOR_GREEN = 0x07E0;
static const uint16_t COLOR_PURPLE = 0xA81F;
static const uint16_t COLOR_STAR = 0x9D9F;
static const uint16_t COLOR_GRID = 0x18E3;
static const uint16_t COLOR_DIM = 0x7BEF;

static const uint8_t STAR_COUNT = 42;
static const uint8_t SHOT_COUNT = 8;
static const uint8_t ENEMY_COUNT = 6;
static const uint8_t ENEMY_SHOT_COUNT = 8;
static const uint32_t FRAME_INTERVAL_MS = 32;
static const uint8_t DIRTY_RECT_COUNT = 1 + SHOT_COUNT + ENEMY_COUNT + ENEMY_SHOT_COUNT;

struct Star {
  int16_t x;
  int16_t y;
  uint8_t speed;
  uint8_t size;
};

struct PlayerShot {
  float x;
  float y;
  bool active;
};

struct Enemy {
  float x;
  float y;
  float vx;
  float vy;
  uint32_t nextShotAt;
  bool active;
};

struct EnemyShot {
  float x;
  float y;
  float vx;
  float vy;
  bool active;
};

struct DirtyRect {
  int16_t x;
  int16_t y;
  int16_t w;
  int16_t h;
};

class DebouncedButton {
 public:
  explicit DebouncedButton(uint8_t pin) : pin_(pin) {}

  void begin() {
    pinMode(pin_, INPUT_PULLUP);
    stable_ = digitalRead(pin_);
    lastSample_ = stable_;
    changedAt_ = millis();
    pressedAt_ = changedAt_;
  }

  bool update(uint32_t now) {
    return updateSample(digitalRead(pin_), now);
  }

  bool updateSample(bool sample, uint32_t now) {
    if (sample != lastSample_) {
      lastSample_ = sample;
      changedAt_ = now;
    }
    if ((now - changedAt_) >= 24 && sample != stable_) {
      stable_ = sample;
      if (stable_ == LOW) {
        pressedAt_ = now;
        longSent_ = false;
      } else {
        longSent_ = false;
      }
      return stable_ == LOW;
    }
    return false;
  }

  bool down() const { return stable_ == LOW; }

  bool longPressEvent(uint32_t now, uint32_t durationMs = 900) {
    if (stable_ == LOW && !longSent_ && now - pressedAt_ >= durationMs) {
      longSent_ = true;
      return true;
    }
    return false;
  }

 private:
  uint8_t pin_;
  bool stable_ = HIGH;
  bool lastSample_ = HIGH;
  uint32_t changedAt_ = 0;
  uint32_t pressedAt_ = 0;
  bool longSent_ = false;
};

enum GameState : uint8_t { STATE_TITLE, STATE_PLAYING, STATE_PAUSED, STATE_GAME_OVER };
enum AppMode : uint8_t { APP_MENU, APP_SPACE, APP_SNAKE, APP_PONG, APP_BREAKOUT, APP_2048, APP_MINES, APP_MAZE, APP_BLOCKS };

DebouncedButton buttonFire(PIN_BUTTON_A);
DebouncedButton buttonBomb(PIN_BUTTON_B);
DebouncedButton buttonStart(PIN_BUTTON_C);
DebouncedButton joystickPress(PIN_JOY_SW);

Star stars[STAR_COUNT];
PlayerShot playerShots[SHOT_COUNT];
Enemy enemies[ENEMY_COUNT];
EnemyShot enemyShots[ENEMY_SHOT_COUNT];
DirtyRect previousRects[DIRTY_RECT_COUNT];
DirtyRect currentRects[DIRTY_RECT_COUNT];
uint8_t previousRectCount = 0;
uint8_t currentRectCount = 0;

GameState gameState = STATE_TITLE;
int16_t screenWidth = 480;
int16_t screenHeight = 320;
float playerX = 240.0f;
float playerY = 280.0f;
int joystickCenterX = 2048;
int joystickCenterY = 2048;
int score = 0;
int lives = 3;
int bombs = 3;
uint32_t lastFrameAt = 0;
uint32_t lastUpdateAt = 0;
uint32_t lastShotAt = 0;
uint32_t lastEnemySpawnAt = 0;
uint32_t invulnerableUntil = 0;
uint32_t lastHudSoundAt = 0;
uint32_t lastInputReportAt = 0;
bool screenDirty = true;
int drawnScore = -1;
int drawnLives = -1;
int drawnBombs = -1;
AppMode appMode = APP_MENU;
uint8_t selectedGame = 0;
bool menuDirty = true;
uint32_t lastMenuMoveAt = 0;

static void initStars() {
  for (uint8_t i = 0; i < STAR_COUNT; ++i) {
    stars[i].x = random(0, screenWidth);
    stars[i].y = random(24, screenHeight);
    stars[i].speed = random(1, 4);
    stars[i].size = random(1, 3);
  }
}

static void drawStarfield() {
  display->fillScreen(COLOR_BG);
  for (uint8_t i = 0; i < STAR_COUNT; ++i) {
    display->fillRect(stars[i].x, stars[i].y, stars[i].size, stars[i].size, COLOR_STAR);
  }
}

static void drawGameMenu() {
  drawStarfield();
  display->setTextColor(COLOR_CYAN, COLOR_BG);
  display->setTextSize(2);
  display->setCursor(126, 30);
  display->print("ESP32 ARCADE");
  display->setTextSize(1);
  display->setTextColor(COLOR_DIM, COLOR_BG);
  display->setCursor(147, 61);
  display->print("MOVE STICK TO SELECT");

  const char *names[8] = {"SPACE SHOOTER", "SNAKE", "PONG", "BREAKOUT", "2048", "MINESWEEPER", "MAZE RUNNER", "BLOCK STACK"};
  for (uint8_t i = 0; i < 8; ++i) {
    int16_t x = i < 4 ? 10 : 245;
    int16_t y = 93 + (i % 4) * 37;
    uint16_t color = i == selectedGame ? COLOR_CYAN : COLOR_DIM;
    if (i == selectedGame) {
      display->fillRoundRect(x, y - 6, 225, 30, 5, COLOR_PANEL);
      display->drawRoundRect(x, y - 6, 225, 30, 5, COLOR_CYAN);
      display->fillTriangle(x + 17, y + 3, x + 9, y + 8, x + 17, y + 13, COLOR_YELLOW);
    }
    display->setTextColor(color, i == selectedGame ? COLOR_PANEL : COLOR_BG);
    display->setTextSize(2);
    display->setCursor(x + 27, y + 2);
    display->print(names[i]);
  }
  display->setTextSize(1);
  display->setTextColor(COLOR_YELLOW, COLOR_BG);
  display->setCursor(135, 263);
  display->print("RED A: ENTER   HOLD BLUE C: MENU");
  display->setTextColor(COLOR_DIM, COLOR_BG);
  display->setCursor(155, 282);
  display->print("OLED PINS RESERVED: GPIO32 / 17");
}

static void rememberCurrentRect(int16_t x, int16_t y, int16_t w, int16_t h) {
  int16_t left = x < 0 ? 0 : x;
  int16_t top = y < 25 ? 25 : y;
  int16_t right = x + w > screenWidth ? screenWidth : x + w;
  int16_t bottom = y + h > screenHeight ? screenHeight : y + h;
  if (right <= left || bottom <= top || currentRectCount >= DIRTY_RECT_COUNT) {
    return;
  }
  currentRects[currentRectCount++] = {left, top, (int16_t)(right - left), (int16_t)(bottom - top)};
}

static void restoreBackgroundRect(const DirtyRect &rect) {
  display->fillRect(rect.x, rect.y, rect.w, rect.h, COLOR_BG);
  int16_t right = rect.x + rect.w;
  int16_t bottom = rect.y + rect.h;
  for (uint8_t i = 0; i < STAR_COUNT; ++i) {
    int16_t starRight = stars[i].x + stars[i].size;
    int16_t starBottom = stars[i].y + stars[i].size;
    if (starRight <= rect.x || stars[i].x >= right || starBottom <= rect.y || stars[i].y >= bottom) {
      continue;
    }
    int16_t left = stars[i].x > rect.x ? stars[i].x : rect.x;
    int16_t top = stars[i].y > rect.y ? stars[i].y : rect.y;
    int16_t clippedRight = starRight < right ? starRight : right;
    int16_t clippedBottom = starBottom < bottom ? starBottom : bottom;
    display->fillRect(left, top, clippedRight - left, clippedBottom - top, COLOR_STAR);
  }
}

static void drawPlayer() {
  if (millis() < invulnerableUntil && ((millis() / 90) & 1)) {
    return;
  }
  int16_t x = (int16_t)playerX;
  int16_t y = (int16_t)playerY;
  display->fillTriangle(x, y - 12, x - 10, y + 9, x + 10, y + 9, COLOR_CYAN);
  display->fillRect(x - 3, y + 5, 6, 9, COLOR_YELLOW);
  display->drawLine(x - 8, y + 4, x - 13, y + 9, COLOR_WHITE);
  display->drawLine(x + 8, y + 4, x + 13, y + 9, COLOR_WHITE);
}

static void drawEnemy(const Enemy &enemy) {
  int16_t x = (int16_t)enemy.x;
  int16_t y = (int16_t)enemy.y;
  display->fillRect(x - 10, y - 6, 20, 12, COLOR_PURPLE);
  display->fillTriangle(x - 10, y - 6, x - 16, y, x - 10, y + 6, COLOR_RED);
  display->fillTriangle(x + 10, y - 6, x + 16, y, x + 10, y + 6, COLOR_RED);
  display->fillRect(x - 5, y - 2, 4, 4, COLOR_YELLOW);
  display->fillRect(x + 2, y - 2, 4, 4, COLOR_YELLOW);
}

static void drawHud() {
  display->fillRect(0, 0, screenWidth, 24, COLOR_PANEL);
  display->drawFastHLine(0, 24, screenWidth, COLOR_CYAN);
  display->setTextSize(1);
  display->setTextColor(COLOR_WHITE, COLOR_PANEL);
  display->setCursor(8, 8);
  display->print("SCORE ");
  display->print(score);
  display->setCursor(screenWidth - 142, 8);
  display->print("LIFE ");
  display->print(lives);
  display->print("   BOMB ");
  display->print(bombs);
}

static void drawTitle() {
  drawStarfield();
  display->setTextColor(COLOR_CYAN, COLOR_BG);
  display->setTextSize(3);
  display->setCursor(102, 76);
  display->print("ORBIT DEFENDER");
  display->setTextSize(1);
  display->setTextColor(COLOR_WHITE, COLOR_BG);
  display->setCursor(168, 118);
  display->print("ESP32 SPACE SHOOTER");

  int16_t cx = screenWidth / 2;
  int16_t cy = 188;
  display->fillTriangle(cx, cy - 15, cx - 13, cy + 13, cx + 13, cy + 13, COLOR_CYAN);
  display->fillCircle(cx - 58, cy - 4, 9, COLOR_PURPLE);
  display->fillCircle(cx + 58, cy + 7, 9, COLOR_RED);

  display->setTextColor(COLOR_YELLOW, COLOR_BG);
  display->setCursor(158, 238);
  display->print("PRESS A / C / STICK TO START");
  display->setTextColor(COLOR_DIM, COLOR_BG);
  display->setCursor(123, 260);
  display->print("A: FIRE    B: BOMB    C: PAUSE");
  display->setCursor(139, 278);
  display->print("MOVE WITH THE JOYSTICK");
}

static void drawPlayScene(bool fullRedraw) {
  if (fullRedraw) {
    drawStarfield();
    previousRectCount = 0;
    drawHud();
    drawnScore = score;
    drawnLives = lives;
    drawnBombs = bombs;
  } else {
    for (uint8_t i = 0; i < previousRectCount; ++i) {
      restoreBackgroundRect(previousRects[i]);
    }
    if (drawnScore != score || drawnLives != lives || drawnBombs != bombs) {
      drawHud();
      drawnScore = score;
      drawnLives = lives;
      drawnBombs = bombs;
    }
  }

  currentRectCount = 0;

  for (uint8_t i = 0; i < SHOT_COUNT; ++i) {
    if (playerShots[i].active) {
      display->fillRect((int16_t)playerShots[i].x - 2,
                        (int16_t)playerShots[i].y - 7, 4, 12, COLOR_YELLOW);
      int16_t shotTipY = (int16_t)playerShots[i].y - 9;
      if (shotTipY >= 25) {
        display->drawPixel((int16_t)playerShots[i].x, shotTipY, COLOR_WHITE);
      }
      rememberCurrentRect((int16_t)playerShots[i].x - 3,
                          (int16_t)playerShots[i].y - 10, 6, 20);
    }
  }
  for (uint8_t i = 0; i < ENEMY_COUNT; ++i) {
    if (enemies[i].active) {
      drawEnemy(enemies[i]);
      rememberCurrentRect((int16_t)enemies[i].x - 17,
                          (int16_t)enemies[i].y - 7, 34, 14);
    }
  }
  for (uint8_t i = 0; i < ENEMY_SHOT_COUNT; ++i) {
    if (enemyShots[i].active) {
      display->fillCircle((int16_t)enemyShots[i].x, (int16_t)enemyShots[i].y, 4, COLOR_RED);
      display->drawPixel((int16_t)enemyShots[i].x, (int16_t)enemyShots[i].y, COLOR_WHITE);
      rememberCurrentRect((int16_t)enemyShots[i].x - 5,
                          (int16_t)enemyShots[i].y - 5, 10, 10);
    }
  }
  drawPlayer();
  rememberCurrentRect((int16_t)playerX - 15, (int16_t)playerY - 13, 30, 29);

  previousRectCount = currentRectCount;
  for (uint8_t i = 0; i < currentRectCount; ++i) {
    previousRects[i] = currentRects[i];
  }
}

static void drawCenteredMessage(const char *line1, const char *line2, uint16_t color) {
  display->fillRoundRect(98, 111, screenWidth - 196, 96, 10, COLOR_PANEL);
  display->drawRoundRect(98, 111, screenWidth - 196, 96, 10, color);
  display->setTextSize(2);
  display->setTextColor(color, COLOR_PANEL);
  display->setCursor(165, 135);
  display->print(line1);
  display->setTextSize(1);
  display->setTextColor(COLOR_WHITE, COLOR_PANEL);
  display->setCursor(153, 174);
  display->print(line2);
}

static void drawPaused() {
  drawPlayScene(true);
  drawCenteredMessage("PAUSED", "PRESS C TO CONTINUE", COLOR_YELLOW);
}

static void drawGameOver() {
  drawStarfield();
  drawHud();
  drawCenteredMessage("GAME OVER", "PRESS C TO PLAY AGAIN", COLOR_RED);
  display->setTextColor(COLOR_WHITE, COLOR_BG);
  display->setTextSize(1);
  display->setCursor(200, 228);
  display->print("FINAL SCORE ");
  display->print(score);
}

static void clearObjects() {
  for (uint8_t i = 0; i < SHOT_COUNT; ++i) {
    playerShots[i].active = false;
  }
  for (uint8_t i = 0; i < ENEMY_COUNT; ++i) {
    enemies[i].active = false;
  }
  for (uint8_t i = 0; i < ENEMY_SHOT_COUNT; ++i) {
    enemyShots[i].active = false;
  }
}

static void startGame() {
  score = 0;
  lives = 3;
  bombs = 3;
  playerX = screenWidth / 2.0f;
  playerY = screenHeight - 34.0f;
  invulnerableUntil = 0;
  lastShotAt = 0;
  lastEnemySpawnAt = millis();
  clearObjects();
  gameState = STATE_PLAYING;
  screenDirty = true;
  previousRectCount = 0;
  tone(PIN_BUZZER, 1050, 100);
}

static void spawnPlayerShot(uint32_t now) {
  if (now - lastShotAt < 190) {
    return;
  }
  for (uint8_t i = 0; i < SHOT_COUNT; ++i) {
    if (!playerShots[i].active) {
      playerShots[i].x = playerX;
      playerShots[i].y = playerY - 12;
      playerShots[i].active = true;
      lastShotAt = now;
      tone(PIN_BUZZER, 1500, 24);
      return;
    }
  }
}

static void spawnEnemy(uint32_t now) {
  uint32_t level = (uint32_t)(score / 100) + 1;
  uint32_t interval = 1150 - min((uint32_t)650, (level - 1) * 90);
  if (now - lastEnemySpawnAt < interval) {
    return;
  }
  for (uint8_t i = 0; i < ENEMY_COUNT; ++i) {
    if (!enemies[i].active) {
      enemies[i].x = random(24, screenWidth - 24);
      enemies[i].y = 42;
      enemies[i].vx = random(-8, 9) / 100.0f;
      float speedBonus = (float)(level - 1) * 0.004f;
      if (speedBonus > 0.04f) speedBonus = 0.04f;
      enemies[i].vy = 0.06f + speedBonus;
      enemies[i].nextShotAt = now + random(900, 1900);
      enemies[i].active = true;
      lastEnemySpawnAt = now;
      return;
    }
  }
}

static void fireEnemyShot(Enemy &enemy, uint32_t now) {
  if (now < enemy.nextShotAt) {
    return;
  }
  for (uint8_t i = 0; i < ENEMY_SHOT_COUNT; ++i) {
    if (!enemyShots[i].active) {
      float dx = playerX - enemy.x;
      float dy = playerY - enemy.y;
      float length = sqrtf(dx * dx + dy * dy);
      if (length < 1.0f) {
        length = 1.0f;
      }
      enemyShots[i].x = enemy.x;
      enemyShots[i].y = enemy.y + 8;
      enemyShots[i].vx = dx / length * 0.14f;
      enemyShots[i].vy = dy / length * 0.14f;
      enemyShots[i].active = true;
      enemy.nextShotAt = now + random(1500, 2600);
      return;
    }
  }
  enemy.nextShotAt = now + 350;
}

static void damagePlayer(uint32_t now) {
  if (now < invulnerableUntil) {
    return;
  }
  --lives;
  invulnerableUntil = now + 1050;
  tone(PIN_BUZZER, 260, 180);
  if (lives <= 0) {
    lives = 0;
    gameState = STATE_GAME_OVER;
    screenDirty = true;
  }
}

static void useBomb() {
  if (bombs <= 0) {
    return;
  }
  --bombs;
  for (uint8_t i = 0; i < ENEMY_COUNT; ++i) {
    if (enemies[i].active) {
      enemies[i].active = false;
      score += 20;
    }
  }
  for (uint8_t i = 0; i < ENEMY_SHOT_COUNT; ++i) {
    enemyShots[i].active = false;
  }
  tone(PIN_BUZZER, 620, 220);
}

static float axisAmount(int raw, int center) {
  int delta = raw - center;
  const int deadZone = 270;
  if (abs(delta) < deadZone) {
    return 0.0f;
  }
  float amount = (float)(abs(delta) - deadZone) / 1450.0f;
  if (amount > 1.0f) {
    amount = 1.0f;
  }
  return delta < 0 ? -amount : amount;
}

static void updateGame(uint32_t now, uint32_t dt) {
  float elapsedMs = (float)dt;
  float moveX = axisAmount(analogRead(PIN_JOY_X), joystickCenterX);
  float moveY = axisAmount(analogRead(PIN_JOY_Y), joystickCenterY);
  float step = elapsedMs * 0.20f;
  playerX -= moveX * step;
  playerY -= moveY * step;
  if (playerX < 14) playerX = 14;
  if (playerX > screenWidth - 14) playerX = screenWidth - 14;
  if (playerY < 54) playerY = 54;
  if (playerY > screenHeight - 17) playerY = screenHeight - 17;

  spawnEnemy(now);
  for (uint8_t i = 0; i < SHOT_COUNT; ++i) {
    if (playerShots[i].active) {
      playerShots[i].y -= 0.42f * elapsedMs;
      if (playerShots[i].y < 26) {
        playerShots[i].active = false;
      }
    }
  }

  for (uint8_t i = 0; i < ENEMY_COUNT; ++i) {
    Enemy &enemy = enemies[i];
    if (!enemy.active) continue;
    enemy.x += enemy.vx * elapsedMs;
    enemy.y += enemy.vy * elapsedMs;
    if (enemy.x < 18 || enemy.x > screenWidth - 18) {
      enemy.vx = -enemy.vx;
    }
    fireEnemyShot(enemy, now);
    if (enemy.y > screenHeight + 16) {
      enemy.active = false;
      continue;
    }
    float dx = enemy.x - playerX;
    float dy = enemy.y - playerY;
    if (enemy.active && dx * dx + dy * dy < 400.0f) {
      enemy.active = false;
      damagePlayer(now);
    }
  }

  for (uint8_t s = 0; s < SHOT_COUNT; ++s) {
    if (!playerShots[s].active) continue;
    for (uint8_t e = 0; e < ENEMY_COUNT; ++e) {
      if (!enemies[e].active) continue;
      float dx = playerShots[s].x - enemies[e].x;
      float dy = playerShots[s].y - enemies[e].y;
      if (dx * dx + dy * dy < 260.0f) {
        playerShots[s].active = false;
        enemies[e].active = false;
        score += 10;
        if (score >= 100 && now - lastHudSoundAt > 300) {
          tone(PIN_BUZZER, 1150, 45);
          lastHudSoundAt = now;
        }
        break;
      }
    }
  }

  for (uint8_t i = 0; i < ENEMY_SHOT_COUNT; ++i) {
    EnemyShot &shot = enemyShots[i];
    if (!shot.active) continue;
    shot.x += shot.vx * elapsedMs;
    shot.y += shot.vy * elapsedMs;
    if (shot.y < 25 || shot.y >= screenHeight || shot.x < 0 || shot.x >= screenWidth) {
      shot.active = false;
      continue;
    }
    float dx = shot.x - playerX;
    float dy = shot.y - playerY;
    if (dx * dx + dy * dy < 150.0f) {
      shot.active = false;
      damagePlayer(now);
    }
  }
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

void setup() {
  Serial.begin(115200);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_JOY_X, INPUT);
  pinMode(PIN_JOY_Y, INPUT);
  analogReadResolution(12);

  buttonFire.begin();
  buttonBomb.begin();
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
  initStars();
  lastFrameAt = millis();
  lastUpdateAt = lastFrameAt;
  drawGameMenu();
  menuDirty = false;
  screenDirty = false;
  Serial.println("Arcade menu ready. Move the stick and press A to enter a game.");
}

static void updateSpaceShooter(uint32_t now, bool firePressed, bool bombPressed,
                               bool startPressed, bool stickPressed) {
  (void)firePressed;

  if (gameState == STATE_TITLE) {
    if (startPressed || stickPressed || buttonFire.down()) {
      startGame();
    }
  } else if (gameState == STATE_PLAYING) {
    if (startPressed) {
      gameState = STATE_PAUSED;
      screenDirty = true;
    } else {
      if (bombPressed || stickPressed) {
        useBomb();
      }
      if (buttonFire.down()) {
        spawnPlayerShot(now);
      }
      uint32_t dt = now - lastUpdateAt;
      if (dt > 80) dt = 80;
      updateGame(now, dt);
      if (gameState == STATE_GAME_OVER) {
        tone(PIN_BUZZER, 300, 350);
      }
    }
  } else if (gameState == STATE_PAUSED) {
    if (startPressed || stickPressed) {
      gameState = STATE_PLAYING;
      lastUpdateAt = now;
      screenDirty = true;
    }
  } else if (gameState == STATE_GAME_OVER) {
    if (startPressed || stickPressed) {
      startGame();
    }
  }

  if (gameState == STATE_PLAYING) {
    lastUpdateAt = now;
  }

  if (now - lastFrameAt >= FRAME_INTERVAL_MS) {
    lastFrameAt = now;
    switch (gameState) {
      case STATE_TITLE:
        if (screenDirty) drawTitle();
        screenDirty = false;
        break;
      case STATE_PLAYING:
        drawPlayScene(screenDirty);
        screenDirty = false;
        break;
      case STATE_PAUSED:
        if (screenDirty) drawPaused();
        screenDirty = false;
        break;
      case STATE_GAME_OVER:
        if (screenDirty) drawGameOver();
        screenDirty = false;
        break;
    }
  }
}

// ------------------------------ Snake -------------------------------------
static const uint8_t SNAKE_CELL = 16;
static const uint8_t SNAKE_COLS = 30;
static const uint8_t SNAKE_ROWS = 18;
static const uint16_t SNAKE_MAX_CELLS = SNAKE_COLS * SNAKE_ROWS;
static const int16_t SNAKE_TOP = 32;
enum SnakeDirection : uint8_t { SNAKE_UP, SNAKE_RIGHT, SNAKE_DOWN, SNAKE_LEFT };
enum SnakeState : uint8_t { SNAKE_PLAYING, SNAKE_PAUSED, SNAKE_OVER };
int16_t snakeX[SNAKE_MAX_CELLS];
int16_t snakeY[SNAKE_MAX_CELLS];
uint16_t snakeLength = 4;
int16_t snakeFoodX = 0;
int16_t snakeFoodY = 0;
uint32_t snakeScore = 0;
uint32_t snakeBestScore = 0;
uint32_t snakeLastMoveAt = 0;
SnakeDirection snakeDirection = SNAKE_RIGHT;
SnakeDirection snakeWantedDirection = SNAKE_RIGHT;
bool snakeTurnPending = false;
SnakeState snakeState = SNAKE_PLAYING;
bool snakeDirty = true;
bool snakeWon = false;

static int16_t snakePixelX(int16_t x) { return x * SNAKE_CELL; }
static int16_t snakePixelY(int16_t y) { return SNAKE_TOP + y * SNAKE_CELL; }

static void snakeDrawCell(int16_t x, int16_t y, uint16_t color) {
  display->fillRoundRect(snakePixelX(x) + 2, snakePixelY(y) + 2,
                         SNAKE_CELL - 4, SNAKE_CELL - 4, 4, color);
}

static void snakeClearCell(int16_t x, int16_t y) {
  display->fillRect(snakePixelX(x) + 1, snakePixelY(y) + 1,
                    SNAKE_CELL - 2, SNAKE_CELL - 2, COLOR_BG);
}

static void snakeDrawHud() {
  display->fillRect(0, 0, screenWidth, SNAKE_TOP, COLOR_PANEL);
  display->drawFastHLine(0, SNAKE_TOP - 1, screenWidth, COLOR_CYAN);
  display->setTextSize(1);
  display->setTextColor(COLOR_WHITE, COLOR_PANEL);
  display->setCursor(8, 11);
  display->print("SCORE ");
  display->print(snakeScore);
  display->setCursor(178, 11);
  display->print("LENGTH ");
  display->print(snakeLength);
  display->setCursor(screenWidth - 126, 11);
  display->print("BEST ");
  display->print(snakeBestScore);
}

static void snakeDrawFood() {
  int16_t x = snakePixelX(snakeFoodX) + SNAKE_CELL / 2;
  int16_t y = snakePixelY(snakeFoodY) + SNAKE_CELL / 2;
  display->fillCircle(x, y, 6, COLOR_RED);
  display->drawPixel(x - 2, y - 2, COLOR_WHITE);
}

static void snakeDrawBoard() {
  display->fillScreen(COLOR_BG);
  display->fillRect(0, SNAKE_TOP, screenWidth, screenHeight - SNAKE_TOP, COLOR_BG);
  for (uint8_t x = 0; x <= SNAKE_COLS; ++x) {
    display->drawFastVLine(x * SNAKE_CELL, SNAKE_TOP,
                           SNAKE_ROWS * SNAKE_CELL, COLOR_STAR);
  }
  for (uint8_t y = 0; y <= SNAKE_ROWS; ++y) {
    display->drawFastHLine(0, SNAKE_TOP + y * SNAKE_CELL,
                           SNAKE_COLS * SNAKE_CELL, COLOR_STAR);
  }
  snakeDrawHud();
  snakeDrawFood();
  for (int16_t i = snakeLength - 1; i >= 0; --i) {
    snakeDrawCell(snakeX[i], snakeY[i], i == 0 ? COLOR_CYAN : COLOR_GREEN);
  }
}

static void snakeDrawOverlay(const char *title, uint16_t color) {
  display->fillRoundRect(76, 112, screenWidth - 152, 96, 10, COLOR_PANEL);
  display->drawRoundRect(76, 112, screenWidth - 152, 96, 10, color);
  display->setTextSize(2);
  display->setTextColor(color, COLOR_PANEL);
  display->setCursor(176, 132);
  display->print(title);
  display->setTextSize(1);
  display->setTextColor(COLOR_WHITE, COLOR_PANEL);
  display->setCursor(136, 169);
  display->print("A FAST   B SLOW");
  display->setCursor(122, 187);
  display->print("C PAUSE   HOLD C FOR MENU");
}

static bool snakeIsOpposite(uint8_t a, uint8_t b) {
  return (a == SNAKE_UP && b == SNAKE_DOWN) ||
         (a == SNAKE_DOWN && b == SNAKE_UP) ||
         (a == SNAKE_LEFT && b == SNAKE_RIGHT) ||
         (a == SNAKE_RIGHT && b == SNAKE_LEFT);
}

static bool snakeOccupies(int16_t x, int16_t y) {
  for (uint16_t i = 0; i < snakeLength; ++i) {
    if (snakeX[i] == x && snakeY[i] == y) return true;
  }
  return false;
}

static void snakeFinish(bool victory) {
  snakeWon = victory;
  if (snakeScore > snakeBestScore) snakeBestScore = snakeScore;
  snakeState = SNAKE_OVER;
  snakeDirty = true;
  tone(PIN_BUZZER, victory ? 1200 : 250, victory ? 180 : 300);
}

static void snakePlaceFood() {
  uint16_t start = random(0, SNAKE_MAX_CELLS);
  for (uint16_t attempt = 0; attempt < SNAKE_MAX_CELLS; ++attempt) {
    uint16_t cell = (start + attempt) % SNAKE_MAX_CELLS;
    int16_t x = cell % SNAKE_COLS;
    int16_t y = cell / SNAKE_COLS;
    if (!snakeOccupies(x, y)) {
      snakeFoodX = x;
      snakeFoodY = y;
      return;
    }
  }
  snakeFinish(true);
}

static void snakeStartGame() {
  snakeLength = 4;
  for (uint16_t i = 0; i < snakeLength; ++i) {
    snakeX[i] = SNAKE_COLS / 2 - i;
    snakeY[i] = SNAKE_ROWS / 2;
  }
  snakeDirection = SNAKE_RIGHT;
  snakeWantedDirection = SNAKE_RIGHT;
  snakeTurnPending = false;
  snakeScore = 0;
  snakeWon = false;
  snakeState = SNAKE_PLAYING;
  snakePlaceFood();
  snakeLastMoveAt = millis();
  snakeDirty = true;
  tone(PIN_BUZZER, 950, 75);
}

static void snakeMove() {
  snakeDirection = snakeWantedDirection;
  snakeTurnPending = false;
  int16_t nextX = snakeX[0];
  int16_t nextY = snakeY[0];
  switch (snakeDirection) {
    case SNAKE_UP: --nextY; break;
    case SNAKE_RIGHT: ++nextX; break;
    case SNAKE_DOWN: ++nextY; break;
    case SNAKE_LEFT: --nextX; break;
  }
  if (nextX < 0 || nextX >= SNAKE_COLS || nextY < 0 || nextY >= SNAKE_ROWS) {
    snakeFinish(false);
    return;
  }

  bool eating = nextX == snakeFoodX && nextY == snakeFoodY;
  uint16_t checkLength = eating ? snakeLength : snakeLength - 1;
  for (uint16_t i = 0; i < checkLength; ++i) {
    if (snakeX[i] == nextX && snakeY[i] == nextY) {
      snakeFinish(false);
      return;
    }
  }
  if (eating && snakeLength >= SNAKE_MAX_CELLS) {
    snakeFinish(true);
    return;
  }

  int16_t oldHeadX = snakeX[0];
  int16_t oldHeadY = snakeY[0];
  if (!eating) {
    snakeClearCell(snakeX[snakeLength - 1], snakeY[snakeLength - 1]);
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
  snakeDrawCell(oldHeadX, oldHeadY, COLOR_GREEN);
  snakeDrawCell(nextX, nextY, COLOR_CYAN);

  if (eating) {
    snakeScore += 10;
    if (snakeScore > snakeBestScore) snakeBestScore = snakeScore;
    tone(PIN_BUZZER, 900 + min((uint32_t)snakeScore * 2, (uint32_t)600), 65);
    if (snakeLength == SNAKE_MAX_CELLS) snakeFinish(true);
    else snakePlaceFood();
    if (snakeState == SNAKE_PLAYING) snakeDrawFood();
    snakeDrawHud();
  }
}

static void updateSnake(uint32_t now, bool startPressed, bool stickPressed) {
  if (snakeState == SNAKE_OVER) {
    if (startPressed || stickPressed) snakeStartGame();
  } else if (startPressed || stickPressed) {
    snakeState = snakeState == SNAKE_PAUSED ? SNAKE_PLAYING : SNAKE_PAUSED;
    snakeLastMoveAt = now;
    snakeDirty = true;
  }

  if (snakeState == SNAKE_PLAYING) {
    float xAxis = axisAmount(analogRead(PIN_JOY_X), joystickCenterX);
    float yAxis = axisAmount(analogRead(PIN_JOY_Y), joystickCenterY);
    SnakeDirection candidate = snakeDirection;
    bool haveDirection = false;
    if (fabsf(xAxis) > fabsf(yAxis) && fabsf(xAxis) > 0.55f) {
      candidate = xAxis < 0 ? SNAKE_RIGHT : SNAKE_LEFT;
      haveDirection = true;
    } else if (fabsf(yAxis) > 0.55f) {
      candidate = yAxis > 0 ? SNAKE_UP : SNAKE_DOWN;
      haveDirection = true;
    }
    if (!snakeTurnPending && haveDirection && candidate != snakeDirection &&
        !snakeIsOpposite(candidate, snakeDirection)) {
      snakeWantedDirection = candidate;
      snakeTurnPending = true;
    }

    uint32_t interval = buttonFire.down() ? 118 : (buttonBomb.down() ? 310 : 220);
    if (now - snakeLastMoveAt >= interval) {
      snakeLastMoveAt = now;
      snakeMove();
    }
  }

  if (snakeDirty) {
    snakeDrawBoard();
    if (snakeState == SNAKE_PAUSED) snakeDrawOverlay("PAUSED", COLOR_YELLOW);
    if (snakeState == SNAKE_OVER) {
      snakeDrawOverlay(snakeWon ? "YOU WIN" : "GAME OVER", snakeWon ? COLOR_GREEN : COLOR_RED);
    }
    snakeDirty = false;
  }
}

// ------------------------------- Pong -------------------------------------
static const int16_t PONG_TOP = 32;
static const int16_t PONG_PADDLE_W = 8;
static const int16_t PONG_PADDLE_H = 50;
struct PongRect { int16_t x; int16_t y; int16_t w; int16_t h; };
float pongPlayerY = 160.0f;
float pongCpuY = 160.0f;
float pongBallX = 240.0f;
float pongBallY = 160.0f;
float pongBallVX = 0.0f;
float pongBallVY = 0.0f;
uint8_t pongPlayerScore = 0;
uint8_t pongCpuScore = 0;
uint32_t pongLastUpdateAt = 0;
uint32_t pongLastFrameAt = 0;
int8_t pongServeDirection = 1;
bool pongWaitingServe = true;
bool pongPaused = false;
bool pongOver = false;
bool pongDirty = true;
PongRect pongPrevious[3];
PongRect pongCurrent[3];
uint8_t pongPreviousCount = 0;
uint8_t pongCurrentCount = 0;
int8_t pongHudPlayerDrawn = -1;
int8_t pongHudCpuDrawn = -1;

static void pongDrawCourt() {
  display->fillScreen(COLOR_BG);
  display->fillRect(0, 0, screenWidth, PONG_TOP, COLOR_PANEL);
  display->drawFastHLine(0, PONG_TOP - 1, screenWidth, COLOR_CYAN);
  int16_t centerX = screenWidth / 2;
  for (int16_t y = PONG_TOP + 4; y < screenHeight - 8; y += 20) {
    display->fillRect(centerX - 1, y, 2, 11, COLOR_GRID);
  }
  display->drawFastHLine(0, PONG_TOP, screenWidth, COLOR_GRID);
  display->drawFastHLine(0, screenHeight - 2, screenWidth, COLOR_GRID);
}

static void pongDrawHud() {
  display->fillRect(0, 0, screenWidth, PONG_TOP - 1, COLOR_PANEL);
  display->setTextSize(2);
  display->setTextColor(COLOR_CYAN, COLOR_PANEL);
  display->setCursor(165, 7);
  display->print(pongPlayerScore);
  display->setTextColor(COLOR_WHITE, COLOR_PANEL);
  display->setCursor(235, 7);
  display->print(pongCpuScore);
  display->setTextSize(1);
  display->setTextColor(COLOR_DIM, COLOR_PANEL);
  display->setCursor(18, 12);
  display->print("YOU");
  display->setCursor(screenWidth - 47, 12);
  display->print("CPU");
  if (pongWaitingServe && !pongPaused && !pongOver) {
    display->setCursor(276, 12);
    display->print("A SERVE");
  }
  pongHudPlayerDrawn = pongPlayerScore;
  pongHudCpuDrawn = pongCpuScore;
}

static void pongRememberRect(int16_t x, int16_t y, int16_t w, int16_t h) {
  int16_t left = x < 0 ? 0 : x;
  int16_t top = y < PONG_TOP ? PONG_TOP : y;
  int16_t right = x + w > screenWidth ? screenWidth : x + w;
  int16_t bottom = y + h > screenHeight ? screenHeight : y + h;
  if (right <= left || bottom <= top || pongCurrentCount >= 3) return;
  pongCurrent[pongCurrentCount++] = {left, top, (int16_t)(right - left), (int16_t)(bottom - top)};
}

static void pongRestoreRect(int16_t x, int16_t y, int16_t w, int16_t h) {
  display->fillRect(x, y, w, h, COLOR_BG);
  int16_t centerX = screenWidth / 2;
  if (centerX >= x && centerX < x + w) {
    for (int16_t dashY = PONG_TOP + 4; dashY < screenHeight - 8; dashY += 20) {
      int16_t top = dashY > y ? dashY : y;
      int16_t bottom = dashY + 11 < y + h ? dashY + 11 : y + h;
      if (bottom > top) display->fillRect(centerX - 1, top, 2, bottom - top, COLOR_GRID);
    }
  }
  if (PONG_TOP >= y && PONG_TOP < y + h)
    display->drawFastHLine(0, PONG_TOP, screenWidth, COLOR_GRID);
  if (screenHeight - 2 >= y && screenHeight - 2 < y + h)
    display->drawFastHLine(0, screenHeight - 2, screenWidth, COLOR_GRID);
}

static void pongDrawDynamic(bool fullRedraw) {
  if (fullRedraw) {
    pongDrawCourt();
    pongDrawHud();
    pongPreviousCount = 0;
  } else {
    for (uint8_t i = 0; i < pongPreviousCount; ++i)
      pongRestoreRect(pongPrevious[i].x, pongPrevious[i].y, pongPrevious[i].w, pongPrevious[i].h);
    if (pongHudPlayerDrawn != pongPlayerScore || pongHudCpuDrawn != pongCpuScore) pongDrawHud();
  }

  pongCurrentCount = 0;
  int16_t playerXpos = 18;
  int16_t cpuXpos = screenWidth - 26;
  display->fillRoundRect(playerXpos, (int16_t)pongPlayerY - PONG_PADDLE_H / 2,
                         PONG_PADDLE_W, PONG_PADDLE_H, 3, COLOR_CYAN);
  pongRememberRect(playerXpos - 1, (int16_t)pongPlayerY - PONG_PADDLE_H / 2 - 1,
                   PONG_PADDLE_W + 2, PONG_PADDLE_H + 2);
  display->fillRoundRect(cpuXpos, (int16_t)pongCpuY - PONG_PADDLE_H / 2,
                         PONG_PADDLE_W, PONG_PADDLE_H, 3, COLOR_RED);
  pongRememberRect(cpuXpos - 1, (int16_t)pongCpuY - PONG_PADDLE_H / 2 - 1,
                   PONG_PADDLE_W + 2, PONG_PADDLE_H + 2);
  display->fillCircle((int16_t)pongBallX, (int16_t)pongBallY, 5, COLOR_YELLOW);
  display->fillCircle((int16_t)pongBallX - 2, (int16_t)pongBallY - 2, 1, COLOR_WHITE);
  pongRememberRect((int16_t)pongBallX - 6, (int16_t)pongBallY - 6, 12, 12);

  pongPreviousCount = pongCurrentCount;
  for (uint8_t i = 0; i < pongCurrentCount; ++i) pongPrevious[i] = pongCurrent[i];
}

static void pongDrawOverlay(const char *title, const char *line, uint16_t color) {
  display->fillRoundRect(90, 113, screenWidth - 180, 92, 9, COLOR_PANEL);
  display->drawRoundRect(90, 113, screenWidth - 180, 92, 9, color);
  display->setTextSize(2);
  display->setTextColor(color, COLOR_PANEL);
  display->setCursor(176, 131);
  display->print(title);
  display->setTextSize(1);
  display->setTextColor(COLOR_WHITE, COLOR_PANEL);
  display->setCursor(132, 169);
  display->print(line);
}

static void pongStartGame() {
  pongPlayerScore = 0;
  pongCpuScore = 0;
  pongPlayerY = screenHeight / 2;
  pongCpuY = screenHeight / 2;
  pongBallX = screenWidth / 2;
  pongBallY = screenHeight / 2;
  pongBallVX = 0;
  pongBallVY = 0;
  pongServeDirection = 1;
  pongWaitingServe = true;
  pongPaused = false;
  pongOver = false;
  pongDirty = true;
  pongPreviousCount = 0;
  pongLastUpdateAt = millis();
  pongLastFrameAt = pongLastUpdateAt;
  tone(PIN_BUZZER, 850, 80);
}

static void pongResetBall(int8_t towardCpu) {
  pongBallX = screenWidth / 2;
  pongBallY = screenHeight / 2;
  pongServeDirection = towardCpu;
  pongBallVX = 0;
  pongBallVY = 0;
  pongWaitingServe = true;
  pongDirty = true;
}

static void pongScorePoint(bool playerScored) {
  if (playerScored) {
    ++pongPlayerScore;
    pongServeDirection = -1;
  } else {
    ++pongCpuScore;
    pongServeDirection = 1;
  }
  tone(PIN_BUZZER, playerScored ? 1050 : 320, 110);
  if (pongPlayerScore >= 5 || pongCpuScore >= 5) {
    pongOver = true;
    pongDirty = true;
  } else {
    pongResetBall(pongServeDirection);
  }
}

static void updatePong(uint32_t now, bool firePressed, bool startPressed,
                       bool stickPressed) {
  if (pongOver) {
    if (startPressed || stickPressed || firePressed) pongStartGame();
  } else if (startPressed || stickPressed) {
    pongPaused = !pongPaused;
    pongDirty = true;
    pongLastUpdateAt = now;
  }

  if (pongWaitingServe && firePressed && !pongPaused && !pongOver) {
    pongBallVX = pongServeDirection * 190.0f;
    pongBallVY = random(-75, 76);
    if (fabsf(pongBallVY) < 28.0f) pongBallVY = pongBallVY < 0 ? -28.0f : 28.0f;
    pongWaitingServe = false;
    pongDirty = true;
  }

  if (!pongPaused && !pongOver) {
    uint32_t dt = now - pongLastUpdateAt;
    if (dt > 50) dt = 50;
    float elapsed = (float)dt;
    float yAxis = axisAmount(analogRead(PIN_JOY_Y), joystickCenterY);
    float paddleSpeed = buttonBomb.down() ? 0.34f : 0.22f;
    pongPlayerY -= yAxis * paddleSpeed * elapsed;
    if (pongPlayerY < PONG_TOP + PONG_PADDLE_H / 2 + 2) pongPlayerY = PONG_TOP + PONG_PADDLE_H / 2 + 2;
    if (pongPlayerY > screenHeight - PONG_PADDLE_H / 2 - 2) pongPlayerY = screenHeight - PONG_PADDLE_H / 2 - 2;

    if (!pongWaitingServe) {
      float cpuTarget = pongBallY;
      float cpuStep = 0.15f * elapsed;
      if (cpuTarget > pongCpuY + cpuStep) pongCpuY += cpuStep;
      else if (cpuTarget < pongCpuY - cpuStep) pongCpuY -= cpuStep;
      else pongCpuY = cpuTarget;
      if (pongCpuY < PONG_TOP + PONG_PADDLE_H / 2 + 2) pongCpuY = PONG_TOP + PONG_PADDLE_H / 2 + 2;
      if (pongCpuY > screenHeight - PONG_PADDLE_H / 2 - 2) pongCpuY = screenHeight - PONG_PADDLE_H / 2 - 2;

      float previousBallX = pongBallX;
      pongBallX += pongBallVX * elapsed / 1000.0f;
      pongBallY += pongBallVY * elapsed / 1000.0f;
      if (pongBallY < PONG_TOP + 6) {
        pongBallY = PONG_TOP + 6;
        pongBallVY = fabsf(pongBallVY);
      } else if (pongBallY > screenHeight - 7) {
        pongBallY = screenHeight - 7;
        pongBallVY = -fabsf(pongBallVY);
      }

      int16_t playerPaddleX = 18;
      int16_t cpuPaddleX = screenWidth - 26;
      if (pongBallVX < 0 && previousBallX - 5 >= playerPaddleX + PONG_PADDLE_W &&
          pongBallX - 5 <= playerPaddleX + PONG_PADDLE_W &&
          fabsf(pongBallY - pongPlayerY) <= PONG_PADDLE_H / 2 + 5) {
        pongBallX = playerPaddleX + PONG_PADDLE_W + 6;
        pongBallVX = fabsf(pongBallVX) * 1.04f;
        pongBallVY += (pongBallY - pongPlayerY) * 3.2f;
        if (pongBallVX > 300.0f) pongBallVX = 300.0f;
        if (pongBallVY > 230.0f) pongBallVY = 230.0f;
        if (pongBallVY < -230.0f) pongBallVY = -230.0f;
        tone(PIN_BUZZER, 720, 35);
      }
      if (pongBallVX > 0 && previousBallX + 5 <= cpuPaddleX &&
          pongBallX + 5 >= cpuPaddleX &&
          fabsf(pongBallY - pongCpuY) <= PONG_PADDLE_H / 2 + 5) {
        pongBallX = cpuPaddleX - 6;
        pongBallVX = -fabsf(pongBallVX) * 1.04f;
        pongBallVY += (pongBallY - pongCpuY) * 2.8f;
        if (pongBallVX < -300.0f) pongBallVX = -300.0f;
        if (pongBallVY > 230.0f) pongBallVY = 230.0f;
        if (pongBallVY < -230.0f) pongBallVY = -230.0f;
        tone(PIN_BUZZER, 600, 35);
      }
      if (pongBallX < -6) pongScorePoint(false);
      else if (pongBallX > screenWidth + 6) pongScorePoint(true);
    }
    pongLastUpdateAt = now;
  } else {
    pongLastUpdateAt = now;
  }

  if (pongDirty) {
    pongDrawDynamic(true);
    if (pongPaused) pongDrawOverlay("PAUSED", "C TO CONTINUE  HOLD C FOR MENU", COLOR_YELLOW);
    if (pongOver) pongDrawOverlay(pongPlayerScore > pongCpuScore ? "YOU WIN" : "CPU WINS",
                                  "A TO PLAY AGAIN  HOLD C FOR MENU", pongPlayerScore > pongCpuScore ? COLOR_GREEN : COLOR_RED);
    pongDirty = false;
  } else if (now - pongLastFrameAt >= FRAME_INTERVAL_MS && !pongPaused && !pongOver) {
    pongLastFrameAt = now;
    pongDrawDynamic(false);
  }
}

// ----------------------------- Breakout -----------------------------------
static const int16_t BREAKOUT_TOP = 32;
static const int16_t BREAKOUT_PADDLE_Y = 288;
static const int16_t BREAKOUT_PADDLE_W = 70;
static const int16_t BREAKOUT_PADDLE_H = 9;
static const int16_t BREAKOUT_RADIUS = 5;
static const uint8_t BREAKOUT_ROWS = 5;
static const uint8_t BREAKOUT_COLS = 10;
static const int16_t BREAKOUT_BRICK_X = 25;
static const int16_t BREAKOUT_BRICK_Y = 52;
static const int16_t BREAKOUT_BRICK_W = 40;
static const int16_t BREAKOUT_BRICK_H = 14;
static const int16_t BREAKOUT_BRICK_DX = 43;
static const int16_t BREAKOUT_BRICK_DY = 18;

bool breakoutBricks[BREAKOUT_ROWS][BREAKOUT_COLS];
uint8_t breakoutRemaining = 0;
uint8_t breakoutLives = 3;
uint16_t breakoutScore = 0;
float breakoutPaddleX = 240.0f;
float breakoutBallX = 240.0f;
float breakoutBallY = 280.0f;
float breakoutBallVX = 0.0f;
float breakoutBallVY = 0.0f;
bool breakoutWaiting = true;
bool breakoutPaused = false;
bool breakoutOver = false;
bool breakoutWon = false;
bool breakoutDirty = true;
uint32_t breakoutLastUpdateAt = 0;
uint32_t breakoutLastFrameAt = 0;
PongRect breakoutPrevious[2];
uint8_t breakoutPreviousCount = 0;
int breakoutDrawnScore = -1;
int breakoutDrawnLives = -1;

static uint16_t breakoutBrickColor(uint8_t row) {
  static const uint16_t colors[BREAKOUT_ROWS] = {
    COLOR_RED, COLOR_YELLOW, COLOR_GREEN, COLOR_CYAN, COLOR_PURPLE
  };
  return colors[row];
}

static void breakoutDrawHud() {
  display->fillRect(0, 0, screenWidth, BREAKOUT_TOP - 1, COLOR_PANEL);
  display->drawFastHLine(0, BREAKOUT_TOP - 1, screenWidth, COLOR_CYAN);
  display->setTextSize(1);
  display->setTextColor(COLOR_WHITE, COLOR_PANEL);
  display->setCursor(10, 11);
  display->print("SCORE ");
  display->print(breakoutScore);
  display->setCursor(174, 11);
  display->print("LIVES ");
  display->print(breakoutLives);
  if (breakoutWaiting && !breakoutPaused && !breakoutOver) {
    display->setTextColor(COLOR_YELLOW, COLOR_PANEL);
    display->setCursor(310, 11);
    display->print("A: LAUNCH");
  }
  breakoutDrawnScore = breakoutScore;
  breakoutDrawnLives = breakoutLives;
}

static void breakoutDrawBoard() {
  display->fillScreen(COLOR_BG);
  breakoutDrawHud();
  for (uint8_t row = 0; row < BREAKOUT_ROWS; ++row) {
    for (uint8_t col = 0; col < BREAKOUT_COLS; ++col) {
      if (!breakoutBricks[row][col]) continue;
      display->fillRect(BREAKOUT_BRICK_X + col * BREAKOUT_BRICK_DX,
                        BREAKOUT_BRICK_Y + row * BREAKOUT_BRICK_DY,
                        BREAKOUT_BRICK_W, BREAKOUT_BRICK_H, breakoutBrickColor(row));
    }
  }
}

// Restore the exact part of each still-present brick covered by a moving item.
static void breakoutRestoreRect(int16_t x, int16_t y, int16_t w, int16_t h) {
  int16_t left = x < 0 ? 0 : x;
  int16_t top = y < BREAKOUT_TOP ? BREAKOUT_TOP : y;
  int16_t right = x + w > screenWidth ? screenWidth : x + w;
  int16_t bottom = y + h > screenHeight ? screenHeight : y + h;
  if (right <= left || bottom <= top) return;
  display->fillRect(left, top, right - left, bottom - top, COLOR_BG);
  for (uint8_t row = 0; row < BREAKOUT_ROWS; ++row) {
    for (uint8_t col = 0; col < BREAKOUT_COLS; ++col) {
      if (!breakoutBricks[row][col]) continue;
      int16_t bx = BREAKOUT_BRICK_X + col * BREAKOUT_BRICK_DX;
      int16_t by = BREAKOUT_BRICK_Y + row * BREAKOUT_BRICK_DY;
      int16_t clipLeft = bx > left ? bx : left;
      int16_t clipTop = by > top ? by : top;
      int16_t clipRight = bx + BREAKOUT_BRICK_W < right ? bx + BREAKOUT_BRICK_W : right;
      int16_t clipBottom = by + BREAKOUT_BRICK_H < bottom ? by + BREAKOUT_BRICK_H : bottom;
      if (clipRight > clipLeft && clipBottom > clipTop) {
        display->fillRect(clipLeft, clipTop, clipRight - clipLeft, clipBottom - clipTop,
                          breakoutBrickColor(row));
      }
    }
  }
}

static void breakoutDrawFrame(bool fullRedraw) {
  if (fullRedraw) {
    breakoutDrawBoard();
    breakoutPreviousCount = 0;
  } else {
    for (uint8_t i = 0; i < breakoutPreviousCount; ++i) {
      breakoutRestoreRect(breakoutPrevious[i].x, breakoutPrevious[i].y,
                          breakoutPrevious[i].w, breakoutPrevious[i].h);
    }
    if (breakoutDrawnScore != breakoutScore || breakoutDrawnLives != breakoutLives)
      breakoutDrawHud();
  }

  int16_t paddleLeft = (int16_t)breakoutPaddleX - BREAKOUT_PADDLE_W / 2;
  display->fillRoundRect(paddleLeft, BREAKOUT_PADDLE_Y, BREAKOUT_PADDLE_W,
                         BREAKOUT_PADDLE_H, 3, COLOR_CYAN);
  breakoutPrevious[0] = {(int16_t)(paddleLeft - 1), BREAKOUT_PADDLE_Y - 1,
                          BREAKOUT_PADDLE_W + 2, BREAKOUT_PADDLE_H + 2};
  display->fillCircle((int16_t)breakoutBallX, (int16_t)breakoutBallY,
                      BREAKOUT_RADIUS, COLOR_YELLOW);
  display->drawPixel((int16_t)breakoutBallX - 1, (int16_t)breakoutBallY - 2, COLOR_WHITE);
  breakoutPrevious[1] = {(int16_t)((int16_t)breakoutBallX - BREAKOUT_RADIUS - 1),
                          (int16_t)((int16_t)breakoutBallY - BREAKOUT_RADIUS - 1),
                          2 * BREAKOUT_RADIUS + 2, 2 * BREAKOUT_RADIUS + 2};
  breakoutPreviousCount = 2;
}

static void breakoutOverlay(const char *title, const char *help, uint16_t color) {
  display->fillRoundRect(90, 162, screenWidth - 180, 74, 8, COLOR_PANEL);
  display->drawRoundRect(90, 162, screenWidth - 180, 74, 8, color);
  display->setTextColor(color, COLOR_PANEL);
  display->setTextSize(2);
  display->setCursor(170, 174);
  display->print(title);
  display->setTextColor(COLOR_WHITE, COLOR_PANEL);
  display->setTextSize(1);
  display->setCursor(120, 207);
  display->print(help);
}

static void breakoutStartGame() {
  for (uint8_t row = 0; row < BREAKOUT_ROWS; ++row) {
    for (uint8_t col = 0; col < BREAKOUT_COLS; ++col) breakoutBricks[row][col] = true;
  }
  breakoutRemaining = BREAKOUT_ROWS * BREAKOUT_COLS;
  breakoutLives = 3;
  breakoutScore = 0;
  breakoutPaddleX = screenWidth / 2.0f;
  breakoutBallX = breakoutPaddleX;
  breakoutBallY = BREAKOUT_PADDLE_Y - BREAKOUT_RADIUS - 1;
  breakoutBallVX = 0;
  breakoutBallVY = 0;
  breakoutWaiting = true;
  breakoutPaused = false;
  breakoutOver = false;
  breakoutWon = false;
  breakoutDirty = true;
  breakoutPreviousCount = 0;
  breakoutLastUpdateAt = millis();
  breakoutLastFrameAt = breakoutLastUpdateAt;
  tone(PIN_BUZZER, 850, 80);
}

static void breakoutLoseBall() {
  if (breakoutLives > 0) --breakoutLives;
  breakoutBallVX = 0;
  breakoutBallVY = 0;
  tone(PIN_BUZZER, 300, 140);
  if (breakoutLives == 0) {
    breakoutOver = true;
    breakoutWon = false;
  } else {
    breakoutWaiting = true;
    breakoutBallX = breakoutPaddleX;
    breakoutBallY = BREAKOUT_PADDLE_Y - BREAKOUT_RADIUS - 1;
  }
  breakoutDirty = true;
}

static void breakoutStepBall(float elapsedMs) {
  float oldX = breakoutBallX;
  float oldY = breakoutBallY;
  breakoutBallX += breakoutBallVX * elapsedMs / 1000.0f;
  breakoutBallY += breakoutBallVY * elapsedMs / 1000.0f;

  if (breakoutBallX < BREAKOUT_RADIUS) {
    breakoutBallX = BREAKOUT_RADIUS;
    breakoutBallVX = fabsf(breakoutBallVX);
    tone(PIN_BUZZER, 480, 20);
  } else if (breakoutBallX > screenWidth - BREAKOUT_RADIUS - 1) {
    breakoutBallX = screenWidth - BREAKOUT_RADIUS - 1;
    breakoutBallVX = -fabsf(breakoutBallVX);
    tone(PIN_BUZZER, 480, 20);
  }
  if (breakoutBallY < BREAKOUT_TOP + BREAKOUT_RADIUS) {
    breakoutBallY = BREAKOUT_TOP + BREAKOUT_RADIUS;
    breakoutBallVY = fabsf(breakoutBallVY);
    tone(PIN_BUZZER, 480, 20);
  }

  if (breakoutBallVY > 0 && oldY + BREAKOUT_RADIUS <= BREAKOUT_PADDLE_Y &&
      breakoutBallY + BREAKOUT_RADIUS >= BREAKOUT_PADDLE_Y &&
      fabsf(breakoutBallX - breakoutPaddleX) <= BREAKOUT_PADDLE_W / 2 + BREAKOUT_RADIUS) {
    breakoutBallY = BREAKOUT_PADDLE_Y - BREAKOUT_RADIUS - 1;
    breakoutBallVY = -fabsf(breakoutBallVY);
    breakoutBallVX = (breakoutBallX - breakoutPaddleX) * 4.0f;
    if (breakoutBallVX > 150.0f) breakoutBallVX = 150.0f;
    if (breakoutBallVX < -150.0f) breakoutBallVX = -150.0f;
    tone(PIN_BUZZER, 720, 35);
  }

  for (uint8_t row = 0; row < BREAKOUT_ROWS; ++row) {
    for (uint8_t col = 0; col < BREAKOUT_COLS; ++col) {
      if (!breakoutBricks[row][col]) continue;
      float left = BREAKOUT_BRICK_X + col * BREAKOUT_BRICK_DX;
      float top = BREAKOUT_BRICK_Y + row * BREAKOUT_BRICK_DY;
      float right = left + BREAKOUT_BRICK_W;
      float bottom = top + BREAKOUT_BRICK_H;
      if (breakoutBallX + BREAKOUT_RADIUS <= left || breakoutBallX - BREAKOUT_RADIUS >= right ||
          breakoutBallY + BREAKOUT_RADIUS <= top || breakoutBallY - BREAKOUT_RADIUS >= bottom) continue;

      bool crossedHorizontalFace = (oldY + BREAKOUT_RADIUS <= top && breakoutBallVY > 0) ||
                                   (oldY - BREAKOUT_RADIUS >= bottom && breakoutBallVY < 0);
      bool crossedVerticalFace = (oldX + BREAKOUT_RADIUS <= left && breakoutBallVX > 0) ||
                                 (oldX - BREAKOUT_RADIUS >= right && breakoutBallVX < 0);
      if (crossedHorizontalFace || !crossedVerticalFace) breakoutBallVY = -breakoutBallVY;
      else breakoutBallVX = -breakoutBallVX;

      breakoutBricks[row][col] = false;
      --breakoutRemaining;
      breakoutScore += 10;
      display->fillRect((int16_t)left, (int16_t)top, BREAKOUT_BRICK_W, BREAKOUT_BRICK_H, COLOR_BG);
      tone(PIN_BUZZER, 900 + row * 70, 35);
      if (breakoutRemaining == 0) {
        breakoutWon = true;
        breakoutOver = true;
        breakoutDirty = true;
      }
      return;
    }
  }

  if (breakoutBallY - BREAKOUT_RADIUS > screenHeight) breakoutLoseBall();
}

static void updateBreakout(uint32_t now, bool firePressed, bool startPressed, bool stickPressed) {
  if (breakoutOver) {
    if (firePressed || startPressed || stickPressed) {
      breakoutStartGame();
      now = millis();
      firePressed = false;
    }
  } else if (startPressed || stickPressed) {
    breakoutPaused = !breakoutPaused;
    breakoutDirty = true;
    breakoutLastUpdateAt = now;
  }

  if (breakoutWaiting && firePressed && !breakoutPaused && !breakoutOver) {
    breakoutBallVX = 75.0f;
    breakoutBallVY = -180.0f;
    breakoutWaiting = false;
    breakoutDirty = true;
  }

  if (!breakoutPaused && !breakoutOver) {
    uint32_t dt = now - breakoutLastUpdateAt;
    if (dt > 40) dt = 40;
    float xAxis = axisAmount(analogRead(PIN_JOY_X), joystickCenterX);
    float speed = buttonBomb.down() ? 0.38f : 0.25f;
    breakoutPaddleX -= xAxis * speed * (float)dt;
    if (breakoutPaddleX < BREAKOUT_PADDLE_W / 2 + 2) breakoutPaddleX = BREAKOUT_PADDLE_W / 2 + 2;
    if (breakoutPaddleX > screenWidth - BREAKOUT_PADDLE_W / 2 - 2)
      breakoutPaddleX = screenWidth - BREAKOUT_PADDLE_W / 2 - 2;
    if (breakoutWaiting) {
      breakoutBallX = breakoutPaddleX;
      breakoutBallY = BREAKOUT_PADDLE_Y - BREAKOUT_RADIUS - 1;
    } else {
      breakoutStepBall((float)dt);
    }
  }
  breakoutLastUpdateAt = now;

  if (breakoutDirty) {
    breakoutDrawFrame(true);
    if (breakoutPaused) breakoutOverlay("PAUSED", "C CONTINUE   HOLD C FOR MENU", COLOR_YELLOW);
    if (breakoutOver) breakoutOverlay(breakoutWon ? "YOU WIN" : "GAME OVER",
                                      "A RETRY   HOLD C FOR MENU",
                                      breakoutWon ? COLOR_GREEN : COLOR_RED);
    breakoutDirty = false;
  } else if (now - breakoutLastFrameAt >= FRAME_INTERVAL_MS && !breakoutPaused && !breakoutOver) {
    breakoutLastFrameAt = now;
    breakoutDrawFrame(false);
  }
}

#include "games/puzzle2048.h"
#include "games/minesweeper.h"
#include "games/maze.h"
#include "games/blocks.h"

static void enterSelectedGame() {
  if (selectedGame == 0) {
    appMode = APP_SPACE;
    startGame();
    Serial.println("MODE SPACE");
  } else if (selectedGame == 1) {
    appMode = APP_SNAKE;
    snakeStartGame();
    Serial.println("MODE SNAKE");
  } else if (selectedGame == 2) {
    appMode = APP_PONG;
    pongStartGame();
    Serial.println("MODE PONG");
  } else if (selectedGame == 3) {
    appMode = APP_BREAKOUT;
    breakoutStartGame();
    Serial.println("MODE BREAKOUT");
  } else if (selectedGame == 4) {
    appMode = APP_2048;
    puzzleStartGame();
    Serial.println("MODE 2048");
  } else if (selectedGame == 5) {
    appMode = APP_MINES;
    mineStartGame();
    Serial.println("MODE MINESWEEPER");
  } else if (selectedGame == 6) {
    appMode = APP_MAZE;
    mazeStartGame();
    Serial.println("MODE MAZE");
  } else {
    appMode = APP_BLOCKS;
    blockStartGame(millis());
    Serial.println("MODE BLOCKS");
  }
}

static void returnToGameMenu() {
  appMode = APP_MENU;
  selectedGame = 0;
  menuDirty = true;
  drawGameMenu();
  menuDirty = false;
  Serial.println("MODE MENU");
}

static void updateArcadeMenu(uint32_t now, float yAxis, bool firePressed) {
  if (fabsf(yAxis) > 0.62f && now - lastMenuMoveAt >= 190) {
    selectedGame = (selectedGame + (yAxis > 0 ? 7 : 1)) % 8;
    lastMenuMoveAt = now;
    menuDirty = true;
  }
  if (menuDirty) {
    drawGameMenu();
    menuDirty = false;
  }
  if (firePressed) enterSelectedGame();
}

#ifdef ARCADE_SELF_TEST
#include "tests/arcade_self_test.h"
#endif

void loop() {
#ifdef ARCADE_SELF_TEST
  if (Serial.available() && Serial.read() == 'T') {
    runArcadeSelfTests();
    return;
  }
#endif
  uint32_t now = millis();
  bool firePressed = buttonFire.update(now);
  bool bombPressed = buttonBomb.update(now);
  bool startPressed = buttonStart.update(now);
  bool stickPressed = joystickPress.update(now);
  bool longCPressed = buttonStart.longPressEvent(now, 900);

  if (now - lastInputReportAt >= 700) {
    lastInputReportAt = now;
    Serial.printf("MODE=%u X=%d Y=%d A=%d B=%d C=%d SW=%d\n",
                  (unsigned)appMode, analogRead(PIN_JOY_X), analogRead(PIN_JOY_Y),
                  buttonFire.down(), buttonBomb.down(), buttonStart.down(), joystickPress.down());
  }

  if (appMode == APP_MENU) {
    updateArcadeMenu(now, axisAmount(analogRead(PIN_JOY_Y), joystickCenterY), firePressed);
  } else if (longCPressed) {
    returnToGameMenu();
  } else {
    switch (appMode) {
      case APP_SPACE:
        updateSpaceShooter(now, firePressed, bombPressed, startPressed, stickPressed);
        break;
      case APP_SNAKE:
        updateSnake(now, startPressed, stickPressed);
        break;
      case APP_PONG:
        updatePong(now, firePressed, startPressed, stickPressed);
        break;
      case APP_BREAKOUT:
        updateBreakout(now, firePressed, startPressed, stickPressed);
        break;
      case APP_2048:
        updatePuzzle(firePressed, bombPressed, startPressed, stickPressed);
        break;
      case APP_MINES:
        updateMines(firePressed, bombPressed, startPressed, stickPressed);
        break;
      case APP_MAZE:
        updateMaze(firePressed, bombPressed, startPressed, stickPressed);
        break;
      case APP_BLOCKS:
        updateBlocks(now, firePressed, startPressed, stickPressed);
        break;
      default: break;
    }
  }
}
