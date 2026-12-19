#pragma once

// Enabled only for a diagnostic build with -DARCADE_SELF_TEST. These tests run
// the same game functions as the production sketch on the connected ESP32.
static int arcadeTestFailures = 0;

static void arcadeCheck(bool condition, const char *name) {
  Serial.printf("TEST %s %s\n", condition ? "PASS" : "FAIL", name);
  if (!condition) ++arcadeTestFailures;
}

static void runArcadeSelfTests() {
  arcadeTestFailures = 0;
  Serial.println("TEST BEGIN");

  DebouncedButton testC(255);
  testC.updateSample(LOW, 100);
  arcadeCheck(testC.updateSample(LOW, 124), "C press debounced");
  arcadeCheck(!testC.longPressEvent(1023, 900), "C short press is not long");
  arcadeCheck(testC.longPressEvent(1024, 900), "C long press after 900 ms");
  arcadeCheck(!testC.longPressEvent(1300, 900), "C long press fires once");
  testC.updateSample(HIGH, 1301);
  testC.updateSample(HIGH, 1325);
  testC.updateSample(LOW, 1400);
  testC.updateSample(LOW, 1424);
  arcadeCheck(testC.longPressEvent(2324, 900), "C long press rearms after release");

  appMode = APP_MENU;
  selectedGame = 0;
  lastMenuMoveAt = 0;
  menuDirty = false;
  updateArcadeMenu(1000, -1.0f, false);
  arcadeCheck(selectedGame == 1 && appMode == APP_MENU, "menu stick moves selection down");
  updateArcadeMenu(1200, -1.0f, false);
  arcadeCheck(selectedGame == 2, "menu reaches pong");
  updateArcadeMenu(1400, -1.0f, false);
  arcadeCheck(selectedGame == 3, "menu reaches breakout");
  updateArcadeMenu(1600, -1.0f, false);
  arcadeCheck(selectedGame == 4, "menu reaches 2048");
  updateArcadeMenu(1800, -1.0f, false);
  arcadeCheck(selectedGame == 5, "menu reaches minesweeper");
  updateArcadeMenu(2000, -1.0f, false);
  arcadeCheck(selectedGame == 6, "menu reaches maze");
  updateArcadeMenu(2200, -1.0f, false);
  arcadeCheck(selectedGame == 7, "menu reaches block stack");
  updateArcadeMenu(2400, -1.0f, false);
  arcadeCheck(selectedGame == 0, "menu wraps down");
  updateArcadeMenu(2600, 1.0f, false);
  arcadeCheck(selectedGame == 7, "menu wraps up");
  updateArcadeMenu(2700, 0.0f, true);
  arcadeCheck(appMode == APP_BLOCKS, "menu A enters selected game");
  returnToGameMenu();
  arcadeCheck(appMode == APP_MENU, "return restores menu");

  selectedGame = 0;
  enterSelectedGame();
  arcadeCheck(appMode == APP_SPACE && gameState == STATE_PLAYING && lives == 3,
              "menu enters space shooter");
  clearObjects();
  playerX = 240;
  playerY = 280;
  lastShotAt = 0;
  spawnPlayerShot(1000);
  arcadeCheck(playerShots[0].active, "space fire creates projectile");
  float shotY = playerShots[0].y;
  updateGame(1000, 32);
  arcadeCheck(playerShots[0].active && playerShots[0].y < shotY &&
                  playerShots[0].y > shotY - 20,
              "space projectile advances by elapsed time");
  clearObjects();
  invulnerableUntil = 0;
  lives = 3;
  enemies[0].active = true;
  enemies[0].x = 20;
  enemies[0].y = screenHeight + 17;
  enemies[0].vx = 0;
  enemies[0].vy = 0;
  enemies[0].nextShotAt = 20000;
  updateGame(2000, 0);
  arcadeCheck(lives == 3 && !enemies[0].active, "space missed enemy costs no life");
  enemies[0].active = true;
  enemies[0].x = playerX;
  enemies[0].y = playerY;
  enemies[0].nextShotAt = 20000;
  updateGame(3000, 0);
  arcadeCheck(lives == 2 && !enemies[0].active, "space collision costs one life");
  updateSpaceShooter(3100, false, false, true, false);
  arcadeCheck(gameState == STATE_PAUSED, "space pause");
  updateSpaceShooter(3200, false, false, true, false);
  arcadeCheck(gameState == STATE_PLAYING, "space resume");

  selectedGame = 1;
  enterSelectedGame();
  arcadeCheck(appMode == APP_SNAKE && snakeState == SNAKE_PLAYING && snakeLength == 4,
              "menu enters snake");
  arcadeCheck(!snakeOccupies(snakeFoodX, snakeFoodY), "snake food starts off body");
  int16_t snakeOldHeadX = snakeX[0];
  snakeFoodX = snakeOldHeadX + 2;
  snakeFoodY = snakeY[0];
  snakeMove();
  arcadeCheck(snakeX[0] == snakeOldHeadX + 1 && snakeLength == 4,
              "snake moves one cell");
  snakeFoodX = snakeX[0] + 1;
  snakeFoodY = snakeY[0];
  snakeMove();
  arcadeCheck(snakeLength == 5 && snakeScore == 10 &&
                  !snakeOccupies(snakeFoodX, snakeFoodY),
              "snake eats grows and places food");
  arcadeCheck(snakeIsOpposite(SNAKE_LEFT, SNAKE_RIGHT) &&
                  !snakeIsOpposite(SNAKE_UP, SNAKE_RIGHT),
              "snake rejects reversal");
  snakeDirection = SNAKE_RIGHT;
  snakeWantedDirection = SNAKE_UP;
  snakeTurnPending = true;
  snakeMove();
  arcadeCheck(snakeDirection == SNAKE_UP && !snakeTurnPending,
              "snake queued turn applies once");
  snakeStartGame();
  snakeLength = 4;
  snakeX[0] = 5; snakeY[0] = 5;
  snakeX[1] = 5; snakeY[1] = 6;
  snakeX[2] = 4; snakeY[2] = 6;
  snakeX[3] = 4; snakeY[3] = 5;
  snakeFoodX = 9; snakeFoodY = 9;
  snakeWantedDirection = SNAKE_LEFT;
  snakeMove();
  arcadeCheck(snakeState == SNAKE_PLAYING && snakeX[0] == 4 && snakeY[0] == 5,
              "snake can move into vacated tail");
  snakeX[0] = 5; snakeY[0] = 5;
  snakeX[1] = 5; snakeY[1] = 6;
  snakeX[2] = 4; snakeY[2] = 6;
  snakeX[3] = 4; snakeY[3] = 5;
  snakeWantedDirection = SNAKE_DOWN;
  snakeMove();
  arcadeCheck(snakeState == SNAKE_OVER, "snake body collision ends game");
  snakeStartGame();
  snakeX[0] = 0;
  snakeY[0] = 0;
  snakeDirection = SNAKE_LEFT;
  snakeWantedDirection = SNAKE_LEFT;
  snakeMove();
  arcadeCheck(snakeState == SNAKE_OVER, "snake wall collision ends game");
  snakeStartGame();
  updateSnake(millis(), true, false);
  arcadeCheck(snakeState == SNAKE_PAUSED, "snake pause");
  updateSnake(millis(), true, false);
  arcadeCheck(snakeState == SNAKE_PLAYING, "snake resume");

  selectedGame = 2;
  enterSelectedGame();
  arcadeCheck(appMode == APP_PONG && pongWaitingServe &&
                  pongPlayerScore == 0 && pongCpuScore == 0,
              "menu enters pong");
  uint32_t now = millis();
  updatePong(now, true, false, false);
  arcadeCheck(!pongWaitingServe && pongBallVX > 0, "pong A serves");
  pongBallX = 18 + PONG_PADDLE_W + 6;
  pongBallY = pongPlayerY;
  pongBallVX = -190;
  pongBallVY = 0;
  pongLastUpdateAt = now;
  updatePong(now + 20, false, false, false);
  arcadeCheck(pongBallVX > 0, "pong paddle reflects ball");
  pongBallX = 18;
  pongBallY = pongPlayerY;
  pongBallVX = -190;
  pongBallVY = 0;
  pongLastUpdateAt = now + 20;
  updatePong(now + 40, false, false, false);
  arcadeCheck(pongBallVX < 0, "pong missed paddle cannot reflect from behind");
  pongBallX = -7;
  pongBallVX = -190;
  pongBallY = 120;
  pongLastUpdateAt = now + 20;
  updatePong(now + 40, false, false, false);
  arcadeCheck(pongCpuScore == 1 && pongWaitingServe, "pong missed ball gives CPU a point");
  pongScorePoint(true);
  arcadeCheck(pongPlayerScore == 1, "pong player point");
  pongCpuScore = 4;
  pongScorePoint(false);
  arcadeCheck(pongOver && pongCpuScore == 5, "pong first to five wins");
  pongStartGame();
  updatePong(millis(), false, true, false);
  arcadeCheck(pongPaused, "pong pause");
  updatePong(millis(), false, true, false);
  arcadeCheck(!pongPaused, "pong resume");

  selectedGame = 3;
  enterSelectedGame();
  arcadeCheck(appMode == APP_BREAKOUT && breakoutWaiting && breakoutLives == 3 &&
                  breakoutRemaining == BREAKOUT_ROWS * BREAKOUT_COLS,
              "menu enters breakout with full board");
  now = millis();
  updateBreakout(now, true, false, false);
  arcadeCheck(!breakoutWaiting && breakoutBallVY < 0, "breakout A launches ball");
  breakoutBallX = breakoutPaddleX + 10;
  breakoutBallY = BREAKOUT_PADDLE_Y - BREAKOUT_RADIUS - 1;
  breakoutBallVX = 0;
  breakoutBallVY = 180;
  breakoutStepBall(20);
  arcadeCheck(breakoutBallVY < 0 && breakoutBallVX > 0, "breakout paddle reflects ball");
  breakoutBallX = BREAKOUT_RADIUS + 1;
  breakoutBallY = 200;
  breakoutBallVX = -120;
  breakoutBallVY = 0;
  breakoutStepBall(20);
  arcadeCheck(breakoutBallVX > 0, "breakout side wall reflects ball");
  breakoutBallX = BREAKOUT_BRICK_X + 10;
  breakoutBallY = BREAKOUT_BRICK_Y + BREAKOUT_BRICK_H + BREAKOUT_RADIUS + 1;
  breakoutBallVX = 0;
  breakoutBallVY = -180;
  breakoutStepBall(20);
  arcadeCheck(!breakoutBricks[0][0] && breakoutRemaining == 49 &&
                  breakoutScore == 10 && breakoutBallVY > 0,
              "breakout removes brick scores and reflects ball");
  breakoutBallY = screenHeight + BREAKOUT_RADIUS + 1;
  breakoutBallX = 10;
  breakoutBallVX = 0;
  breakoutBallVY = 180;
  breakoutStepBall(10);
  arcadeCheck(breakoutLives == 2 && breakoutWaiting && !breakoutOver,
              "breakout missed ball loses one life");
  breakoutLives = 1;
  breakoutLoseBall();
  arcadeCheck(breakoutLives == 0 && breakoutOver && !breakoutWon,
              "breakout zero lives ends game");
  breakoutStartGame();
  for (uint8_t row = 0; row < BREAKOUT_ROWS; ++row)
    for (uint8_t col = 0; col < BREAKOUT_COLS; ++col) breakoutBricks[row][col] = false;
  breakoutBricks[0][0] = true;
  breakoutRemaining = 1;
  breakoutWaiting = false;
  breakoutBallX = BREAKOUT_BRICK_X + 10;
  breakoutBallY = BREAKOUT_BRICK_Y + BREAKOUT_BRICK_H + BREAKOUT_RADIUS + 1;
  breakoutBallVX = 0;
  breakoutBallVY = -180;
  breakoutStepBall(20);
  arcadeCheck(breakoutOver && breakoutWon && breakoutRemaining == 0,
              "breakout last brick wins");
  breakoutStartGame();
  updateBreakout(millis(), false, true, false);
  arcadeCheck(breakoutPaused, "breakout pause");
  updateBreakout(millis(), false, true, false);
  arcadeCheck(!breakoutPaused, "breakout resume");
  returnToGameMenu();
  arcadeCheck(appMode == APP_MENU, "breakout returns to menu");

  selectedGame = 4;
  enterSelectedGame();
  uint8_t puzzleInitialCount = 0;
  for (uint8_t row = 0; row < PUZZLE_SIZE; ++row)
    for (uint8_t col = 0; col < PUZZLE_SIZE; ++col)
      if (puzzleCells[row][col] == 2 || puzzleCells[row][col] == 4) ++puzzleInitialCount;
  arcadeCheck(appMode == APP_2048 && puzzleInitialCount == 2 && puzzleScore == 0,
              "2048 starts with two tiles");

  memset(puzzleCells, 0, sizeof(puzzleCells));
  puzzleScore = 0;
  puzzleWon = false;
  puzzleCells[0][0] = 2; puzzleCells[0][1] = 2;
  puzzleCells[0][2] = 2; puzzleCells[0][3] = 2;
  arcadeCheck(puzzleShift(PUZZLE_LEFT) && puzzleCells[0][0] == 4 &&
                  puzzleCells[0][1] == 4 && puzzleCells[0][2] == 0 &&
                  puzzleCells[0][3] == 0 && puzzleScore == 8,
              "2048 tiles merge once per move");
  memset(puzzleCells, 0, sizeof(puzzleCells));
  puzzleScore = 0;
  puzzleCells[0][0] = 2; puzzleCells[0][2] = 2; puzzleCells[0][3] = 4;
  arcadeCheck(puzzleShift(PUZZLE_RIGHT) && puzzleCells[0][3] == 4 &&
                  puzzleCells[0][2] == 4 && puzzleCells[0][1] == 0 && puzzleScore == 4,
              "2048 right shift respects merge order");
  memset(puzzleCells, 0, sizeof(puzzleCells));
  puzzleScore = 0;
  puzzleCells[0][1] = 2; puzzleCells[2][1] = 2;
  arcadeCheck(puzzleShift(PUZZLE_DOWN) && puzzleCells[3][1] == 4 &&
                  puzzleCells[2][1] == 0 && puzzleScore == 4,
              "2048 down shift merges column");
  arcadeCheck(!puzzleShift(PUZZLE_DOWN) && puzzleScore == 4,
              "2048 unchanged move does not score");

  memset(puzzleCells, 0, sizeof(puzzleCells));
  puzzleCells[0][0] = 2; puzzleCells[0][1] = 2;
  puzzleScore = 0; puzzleOver = false; puzzleWon = false; puzzleCanUndo = false;
  bool moved2048 = puzzleTryMove(PUZZLE_LEFT);
  uint8_t puzzleAfterCount = 0;
  for (uint8_t row = 0; row < PUZZLE_SIZE; ++row)
    for (uint8_t col = 0; col < PUZZLE_SIZE; ++col)
      if (puzzleCells[row][col] != 0) ++puzzleAfterCount;
  arcadeCheck(moved2048 && puzzleScore == 4 && puzzleCells[0][0] == 4 &&
                  puzzleAfterCount == 2 && puzzleCanUndo,
              "2048 valid move spawns one tile");
  puzzleUndo();
  arcadeCheck(puzzleCells[0][0] == 2 && puzzleCells[0][1] == 2 &&
                  puzzleScore == 0 && !puzzleCanUndo && !puzzleOver,
              "2048 undo restores board and score");
  memset(puzzleCells, 0, sizeof(puzzleCells));
  puzzleCells[0][0] = 1024; puzzleCells[0][1] = 1024;
  puzzleScore = 0; puzzleWon = false; puzzleOver = false;
  puzzleTryMove(PUZZLE_LEFT);
  arcadeCheck(puzzleWon && puzzleOver && puzzleCells[0][0] == 2048,
              "2048 reaching target wins");
  puzzleUndo();
  arcadeCheck(!puzzleWon && !puzzleOver && puzzleCells[0][0] == 1024 &&
                  puzzleCells[0][1] == 1024, "2048 undo after win");
  for (uint8_t row = 0; row < PUZZLE_SIZE; ++row)
    for (uint8_t col = 0; col < PUZZLE_SIZE; ++col)
      puzzleCells[row][col] = ((row + col) % 2 == 0) ? 2 : 4;
  arcadeCheck(!puzzleCanMove(), "2048 detects board with no legal moves");
  puzzleCells[0][0] = puzzleCells[0][1];
  arcadeCheck(puzzleCanMove(), "2048 detects possible merge on full board");
  puzzleStartGame();
  updatePuzzle(false, false, true, false);
  arcadeCheck(puzzlePaused, "2048 pause");
  updatePuzzle(false, false, true, false);
  arcadeCheck(!puzzlePaused, "2048 resume");
  returnToGameMenu();
  arcadeCheck(appMode == APP_MENU, "2048 returns to menu");

  selectedGame = 5;
  enterSelectedGame();
  arcadeCheck(appMode == APP_MINES && !mineGenerated && mineRevealed == 0,
              "mines starts ungenerated");
  mineToggleFlag();
  mineReveal(0, 0);
  arcadeCheck(mineFlags == 1 && !mineGenerated && !mineCells[0][0].revealed,
              "mines flag prevents opening");
  mineToggleFlag();
  mineReveal(4, 5);
  int countMines = 0;
  bool safeArea = true, countsCorrect = true;
  for (int r = 0; r < MINES_ROWS; ++r) {
    for (int c = 0; c < MINES_COLS; ++c) {
      if (mineCells[r][c].mine) ++countMines;
      if (abs(r - 4) <= 1 && abs(c - 5) <= 1 && mineCells[r][c].mine) safeArea = false;
      int neighbors = 0;
      for (int dr = -1; dr <= 1; ++dr)
        for (int dc = -1; dc <= 1; ++dc)
          if ((dr || dc) && mineInside(r + dr, c + dc) && mineCells[r + dr][c + dc].mine) ++neighbors;
      if (mineCells[r][c].adjacent != neighbors) countsCorrect = false;
    }
  }
  arcadeCheck(countMines == MINES_COUNT && safeArea && mineCells[4][5].revealed && !mineOver,
              "mines first opening and neighbors safe with twelve mines");
  arcadeCheck(countsCorrect, "mines adjacent counts correct");
  arcadeCheck(mineRevealed >= 9, "mines expands empty area");
  bool exploded = false;
  for (int r = 0; r < MINES_ROWS && !exploded; ++r)
    for (int c = 0; c < MINES_COLS && !exploded; ++c)
      if (mineCells[r][c].mine) { mineReveal(r, c); exploded = true; }
  arcadeCheck(mineOver && !mineWon, "mines opening mine loses");
  mineStartGame();
  mineGenerate(0, 0);
  for (int r = 0; r < MINES_ROWS; ++r)
    for (int c = 0; c < MINES_COLS; ++c)
      if (!mineCells[r][c].mine && !mineOver) mineReveal(r, c);
  arcadeCheck(mineOver && mineWon && mineRevealed == MINES_ROWS * MINES_COLS - MINES_COUNT,
              "mines revealing all safe cells wins");
  mineStartGame();
  updateMines(false, false, true, false);
  arcadeCheck(minePaused, "mines pause");
  updateMines(false, false, true, false);
  arcadeCheck(!minePaused, "mines resume");
  returnToGameMenu();
  arcadeCheck(appMode == APP_MENU, "mines returns to menu");

  selectedGame = 6;
  enterSelectedGame();
  arcadeCheck(appMode == APP_MAZE && mazePos == 0 && mazeHints == 3 && !mazeWon,
              "maze starts at entrance with three hints");
  bool mazesValid = true;
  for (int trial = 0; trial < 20; ++trial) {
    mazeStartGame();
    uint8_t reached[MAZE_TOTAL] = {0}, queue[MAZE_TOTAL];
    int head = 0, tail = 0, passages = 0;
    reached[0] = 1; queue[tail++] = 0;
    while (head < tail) {
      uint8_t cell = queue[head++];
      for (uint8_t d = 0; d < 4; ++d) {
        int next = mazeNeighbor(cell, d);
        if (next < 0) { if (!(mazeWalls[cell] & mazeWall[d])) mazesValid = false; continue; }
        bool closed = mazeWalls[cell] & mazeWall[d];
        bool oppositeClosed = mazeWalls[next] & mazeWall[(d + 2) % 4];
        if (closed != oppositeClosed) mazesValid = false;
        if (!closed) {
          ++passages;
          if (!reached[next]) { reached[next] = 1; queue[tail++] = next; }
        }
      }
    }
    if (tail != MAZE_TOTAL || passages != 2 * (MAZE_TOTAL - 1)) mazesValid = false;
  }
  arcadeCheck(mazesValid, "maze generation connected symmetric and enclosed");
  uint8_t posBefore = mazePos;
  arcadeCheck(!mazeStep(0) && mazePos == posBefore && mazeMoves == 0,
              "maze walls block movement");
  int hint = mazeNextHint();
  arcadeCheck(hint >= 0 && mazeShowHint() && mazeHintPos == hint && mazeHints == 2,
              "maze hint finds a route and consumes one hint");
  arcadeCheck(!mazeShowHint() && mazeHints == 2, "maze repeated hint does not waste hints");
  int hintDirection = -1;
  for (int d = 0; d < 4; ++d) if (mazeNeighbor(mazePos, d) == hint) hintDirection = d;
  arcadeCheck(hintDirection >= 0 && mazeStep(hintDirection) && mazePos == hint &&
                  mazeHintPos == MAZE_NO_HINT && mazeMoves == 1,
              "maze follows hint and clears marker");
  int pathSteps = 0;
  while (!mazeWon && pathSteps < MAZE_TOTAL) {
    int next = mazeNextHint(), dir = -1;
    for (int d = 0; d < 4; ++d) if (mazeNeighbor(mazePos, d) == next) dir = d;
    if (dir < 0 || !mazeStep(dir)) break;
    ++pathSteps;
  }
  arcadeCheck(mazeWon && mazePos == MAZE_TOTAL - 1, "maze reaches exit and wins");
  updateMaze(true, false, false, false);
  arcadeCheck(!mazeWon && mazePos == 0 && mazeHints == 3, "maze A starts a new maze");
  updateMaze(false, false, true, false);
  bool blockedWhilePaused = !mazeShowHint() && !mazeStep(1) && mazeHints == 3;
  arcadeCheck(mazePaused && blockedWhilePaused, "maze pauses and blocks actions");
  updateMaze(false, false, true, false);
  arcadeCheck(!mazePaused, "maze resumes");
  returnToGameMenu();
  arcadeCheck(appMode == APP_MENU, "maze returns to menu");

  selectedGame = 7;
  enterSelectedGame();
  arcadeCheck(appMode == APP_BLOCKS && blockScore == 0 && blockLines == 0 &&
                  !blockOver && blockFits(blockType, blockRotation, blockX, blockY),
              "blocks starts with a valid piece");
  bool shapesValid = true;
  for (int type = 0; type < 7; ++type) {
    for (int rotation = 0; rotation < 4; ++rotation) {
      int squares = 0;
      for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 4; ++col)
          if (blockSquare(type, rotation, col, row)) ++squares;
      if (squares != 4) shapesValid = false;
    }
  }
  arcadeCheck(shapesValid, "blocks seven shapes have four squares in every rotation");
  blockBagIndex = 7;
  bool seen[7] = {false, false, false, false, false, false, false};
  bool bagValid = true;
  for (int i = 0; i < 7; ++i) {
    uint8_t type = blockRandomPiece();
    if (type >= 7 || seen[type]) bagValid = false;
    else seen[type] = true;
  }
  arcadeCheck(bagValid, "blocks seven piece bag has no duplicates");
  memset(blockBoard, 0, sizeof(blockBoard));
  blockType = 1; blockRotation = 0; blockX = -1; blockY = 0;
  arcadeCheck(blockFits(blockType, 0, blockX, blockY) && !blockMove(-1, 0),
              "blocks cannot move through side wall");
  blockX = 3; blockY = 18; blockRotation = 0; blockNext = 0;
  blockFall();
  arcadeCheck(blockBoard[18][4] == 2 && blockBoard[18][5] == 2 &&
                  blockBoard[19][4] == 2 && blockBoard[19][5] == 2 &&
                  blockType == 0 && !blockOver,
              "blocks falling piece locks and next piece spawns");
  memset(blockBoard, 0, sizeof(blockBoard));
  for (int c = 0; c < BLOCK_COLS; ++c) {
    blockBoard[18][c] = 1; blockBoard[19][c] = 1;
  }
  blockBoard[17][3] = 4; blockLines = 0; blockScore = 0;
  arcadeCheck(blockClearLines() == 2 && blockBoard[19][3] == 4 &&
                  blockLines == 2 && blockScore == 300,
              "blocks clears adjacent lines and updates score");
  memset(blockBoard, 0, sizeof(blockBoard));
  blockType = 2; blockRotation = 0; blockX = 3; blockY = 1;
  arcadeCheck(blockRotate() && blockRotation == 1 && blockFits(blockType, blockRotation, blockX, blockY),
              "blocks rotates without collision");
  memset(blockBoard, 1, sizeof(blockBoard));
  blockNext = 1; blockOver = false;
  blockSpawn();
  arcadeCheck(blockOver, "blocks detects blocked spawn game over");
  updateBlocks(1000, true, false, false);
  arcadeCheck(!blockOver && blockLines == 0 && blockScore == 0, "blocks A restarts after game over");
  updateBlocks(1100, false, true, false);
  int beforeY = blockY;
  blockFall();
  arcadeCheck(blockPaused && blockY == beforeY, "blocks pause stops falling");
  updateBlocks(1200, false, true, false);
  arcadeCheck(!blockPaused && blockLastFallAt == 1200, "blocks resumes without immediate drop");
  returnToGameMenu();
  arcadeCheck(appMode == APP_MENU, "blocks returns to menu");

  Serial.printf("TEST END failures=%d\n", arcadeTestFailures);
  appMode = APP_MENU;
  selectedGame = 0;
  menuDirty = false;
  drawGameMenu();
}
