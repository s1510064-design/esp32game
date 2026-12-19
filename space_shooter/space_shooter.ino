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

enum GameState : uint8_t { STATE_TITLE, STATE_PLAYING, STATE_PAUSED, STATE_GAME_OVER };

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
  drawTitle();
  screenDirty = false;
  Serial.println("Orbit Defender ready. Press C or joystick switch to start.");
}

void loop() {
  uint32_t now = millis();
  bool firePressed = buttonFire.update(now);
  bool bombPressed = buttonBomb.update(now);
  bool startPressed = buttonStart.update(now);
  bool stickPressed = joystickPress.update(now);
  (void)firePressed;

  if (now - lastInputReportAt >= 500) {
    lastInputReportAt = now;
    uint8_t activeShots = 0;
    for (uint8_t i = 0; i < SHOT_COUNT; ++i) {
      if (playerShots[i].active) ++activeShots;
    }
    Serial.printf("IN x=%d y=%d A=%d B=%d C=%d SW=%d pos=%.0f,%.0f shots=%u\n",
                  analogRead(PIN_JOY_X), analogRead(PIN_JOY_Y),
                  buttonFire.down(), buttonBomb.down(), buttonStart.down(), joystickPress.down(),
                  playerX, playerY, activeShots);
  }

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
