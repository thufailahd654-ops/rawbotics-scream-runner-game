#include <WiFi.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <EEPROM.h>

// ── Display ──────────────────────────────────────────────
#define SCREEN_W  128
#define SCREEN_H   64
#define OLED_ADDR 0x3C
Adafruit_SSD1306 display(SCREEN_W, SCREEN_H, &Wire, -1);

// ── Sound Sensor ─────────────────────────────────────────
#define SOUND_DO   35      // Digital out ONLY — no AO needed
// Most modules: LOW = sound detected, HIGH = silence
// If inverted on your module, flip SOUND_ACTIVE below
#define SOUND_ACTIVE LOW

// ── EEPROM ───────────────────────────────────────────────
#define EEPROM_SIZE 8
#define HS_ADDR     0

// ── Layout ───────────────────────────────────────────────
#define GROUND_Y  54
#define STICK_X   22
#define CEILING_Y 10      // max height stickman can reach

// ── Physics ──────────────────────────────────────────────
float playerY  = GROUND_Y;
float velY     = 0;
bool  onGround = true;
bool  holding  = false;   // is player currently screaming?

const float GRAVITY      =  0.55f;
const float HOLD_THRUST  = -2.8f;  // upward force while holding
const float MAX_UP_VEL   = -7.5f;  // terminal velocity upward
const float RELEASE_VEL  = -1.0f;  // small upward nudge on release

// ── Animation ────────────────────────────────────────────
int animFrame = 0;
int animTick  = 0;

// ── Obstacles ────────────────────────────────────────────
struct Obstacle { float x; int w, h; bool active; };
const int MAX_OBS = 3;
Obstacle obs[MAX_OBS];

// ── Difficulty ───────────────────────────────────────────
float obsSpeed      = 1.8f;
int   spawnMinGap   = 90;
int   spawnMaxGap   = 140;
int   tallChance    = 0;

// ── Score ─────────────────────────────────────────────────
int  score     = 0;
int  highScore = 0;
unsigned long lastScoreTick = 0;

// ── State ─────────────────────────────────────────────────
enum State { TITLE, PLAYING, DEAD };
State gameState = TITLE;
unsigned long lastFrame = 0;
const int FRAME_MS = 25;

// ── Start/restart debounce ────────────────────────────────
unsigned long soundStartTime  = 0;
bool          waitingRelease  = false;

// ─────────────────────────────────────────────────────────
void loadHighScore() {
  EEPROM.begin(EEPROM_SIZE);
  EEPROM.get(HS_ADDR, highScore);
  if (highScore < 0 || highScore > 99999) highScore = 0;
}
void saveHighScore() {
  EEPROM.begin(EEPROM_SIZE);
  EEPROM.put(HS_ADDR, highScore);
  EEPROM.commit();
}

bool soundActive() {
  return digitalRead(SOUND_DO) == SOUND_ACTIVE;
}

void updateDifficulty() {
  obsSpeed = 1.8f + (score * 0.018f);
  if (obsSpeed > 5.5f) obsSpeed = 5.5f;
  spawnMinGap = max(55,  90 - score / 5);
  spawnMaxGap = max(80, 140 - score / 4);
  if (score < 10)       tallChance = 0;
  else if (score < 30)  tallChance = 1;
  else if (score < 60)  tallChance = 2;
  else if (score < 100) tallChance = 3;
  else                  tallChance = 4;
}

void spawnObs(int idx) {
  float rightmost = SCREEN_W;
  for (int i = 0; i < MAX_OBS; i++) {
    if (i != idx && obs[i].active && obs[i].x > rightmost)
      rightmost = obs[i].x;
  }
  obs[idx].active = true;
  obs[idx].x      = rightmost + random(spawnMinGap, spawnMaxGap);
  bool big        = (random(0, 10) < tallChance);
  obs[idx].w      = big ? 9 : 7;
  obs[idx].h      = big ? 20 : 9;
}

void initObstacles() {
  for (int i = 0; i < MAX_OBS; i++) {
    obs[i].active = true;
    obs[i].x      = SCREEN_W + 60 + i * 80;
    obs[i].w      = 7;
    obs[i].h      = 9;
  }
}

// ── Stickman ─────────────────────────────────────────────
struct LegPos { int tx, ty, sx, sy; };
const LegPos frontLeg[8] = {
  { -3,7, 1,6 }, { -1,7, 2,6 }, {  1,7, 2,6 }, {  3,7, 0,6 },
  {  3,7,-2,6 }, {  2,7,-3,5 }, {  0,7,-3,5 }, { -2,7,-1,6 },
};
const LegPos backLeg[8] = {
  {  3,7,-1,6 }, {  3,7,-2,6 }, {  2,7,-3,5 }, {  0,7,-3,5 },
  { -2,7,-1,6 }, { -3,7, 1,6 }, { -1,7, 2,6 }, {  1,7, 2,6 },
};

void drawStickman(int fx, int fy, int frame, bool jumping, bool screaming) {
  int headCY   = fy - 22;
  int torsoTop = headCY + 4;
  int torsoBot = fy - 9;
  int hipX = fx, hipY = torsoBot;

  display.drawCircle(fx, headCY, 4, SSD1306_WHITE);
  if (screaming) {
    display.drawPixel(fx + 2, headCY + 2, SSD1306_WHITE);
    display.drawPixel(fx + 3, headCY + 2, SSD1306_WHITE);
    display.drawPixel(fx + 2, headCY + 3, SSD1306_WHITE);
  }

  display.drawLine(fx, torsoTop, fx, torsoBot, SSD1306_WHITE);

  if (jumping) {
    display.drawLine(fx, torsoTop+2, fx-6, torsoTop-2, SSD1306_WHITE);
    display.drawLine(fx, torsoTop+2, fx+6, torsoTop-2, SSD1306_WHITE);
    display.drawLine(hipX, hipY, hipX-5, hipY+5, SSD1306_WHITE);
    display.drawLine(hipX-5, hipY+5, hipX-3, hipY+11, SSD1306_WHITE);
    display.drawLine(hipX, hipY, hipX+5, hipY+5, SSD1306_WHITE);
    display.drawLine(hipX+5, hipY+5, hipX+7, hipY+11, SSD1306_WHITE);
  } else {
    int aSwing = (frame < 4) ? 3 : -3;
    display.drawLine(fx, torsoTop+3, fx-5, torsoTop+3+aSwing,  SSD1306_WHITE);
    display.drawLine(fx, torsoTop+3, fx+5, torsoTop+3-aSwing,  SSD1306_WHITE);

    const LegPos& bl = backLeg[frame];
    int bKX = hipX+bl.tx, bKY = hipY+bl.ty;
    display.drawLine(hipX, hipY, bKX, bKY,              SSD1306_WHITE);
    display.drawLine(bKX,  bKY,  bKX+bl.sx, bKY+bl.sy, SSD1306_WHITE);

    const LegPos& fl = frontLeg[frame];
    int fKX = hipX+fl.tx, fKY = hipY+fl.ty;
    display.drawLine(hipX, hipY, fKX, fKY,              SSD1306_WHITE);
    display.drawLine(fKX,  fKY,  fKX+fl.sx, fKY+fl.sy, SSD1306_WHITE);
  }
}

void drawScene() {
  display.clearDisplay();
  display.drawLine(0, GROUND_Y, SCREEN_W, GROUND_Y, SSD1306_WHITE);
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0,  0); display.print("SC:"); display.print(score);
  display.setCursor(72, 0); display.print("HI:"); display.print(highScore);

  for (int i = 0; i < MAX_OBS; i++) {
    if (!obs[i].active) continue;
    int ox = (int)obs[i].x;
    int oy = GROUND_Y - obs[i].h;
    display.fillRect(ox, oy, obs[i].w, obs[i].h, SSD1306_WHITE);
    for (int row = oy+4; row < GROUND_Y; row += 4)
      display.drawLine(ox, row, ox+obs[i].w, row, SSD1306_BLACK);
    display.drawLine(ox+obs[i].w/2, oy, ox+obs[i].w/2, GROUND_Y, SSD1306_BLACK);
  }

  bool airborne = !onGround;
  drawStickman(STICK_X, (int)playerY, animFrame, airborne, holding && airborne);
  display.display();
}

void drawTitle() {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(2);
  display.setCursor(8, 3);   display.print("SCREAM!");
  display.setTextSize(1);
  display.setCursor(2, 26);  display.print("Hold voice = go up");
  display.setCursor(2, 36);  display.print("Release   = fall");
  display.setCursor(2, 46);  display.print("Shout to start");
  display.setCursor(2, 56);  display.print("HI:"); display.print(highScore);
  display.display();
}

void drawDead() {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(2);
  display.setCursor(22, 5);  display.print("OUCH!");
  display.setTextSize(1);
  display.setCursor(4, 28);  display.print("Score: "); display.print(score);
  display.setCursor(4, 38);  display.print("Best:  "); display.print(highScore);
  display.setCursor(4, 50);  display.print("Shout to restart");
  display.display();
}

void resetGame() {
  playerY        = GROUND_Y;
  velY           = 0;
  onGround       = true;
  holding        = false;
  animFrame      = 0;
  animTick       = 0;
  score          = 0;
  obsSpeed       = 1.8f;
  spawnMinGap    = 90;
  spawnMaxGap    = 140;
  tallChance     = 0;
  waitingRelease = false;
  initObstacles();
  gameState      = PLAYING;
  lastScoreTick  = millis();
}

void setup() {
  Serial.begin(115200);
  randomSeed(analogRead(33));
  pinMode(SOUND_DO, INPUT);

  if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR)) {
    Serial.println("OLED fail"); while (true);
  }

  loadHighScore();
  drawTitle();
}

void loop() {
  unsigned long now = millis();
  bool doActive = soundActive();

  if (gameState == TITLE || gameState == DEAD) {
    if (doActive && !waitingRelease) waitingRelease = true;
    if (!doActive && waitingRelease) { delay(150); resetGame(); }
    return;
  }

  if (now - lastFrame < FRAME_MS) return;
  lastFrame = now;

  holding = doActive;

  if (holding) {
    velY += HOLD_THRUST;
    if (velY < MAX_UP_VEL) velY = MAX_UP_VEL;
    onGround = false;
  } else {
    velY += GRAVITY;
  }

  playerY += velY;

  if (playerY < CEILING_Y + 22) { playerY = CEILING_Y + 22; velY = 0; }
  if (playerY >= GROUND_Y)      { playerY = GROUND_Y; velY = 0; onGround = true; }

  if (onGround) {
    if (++animTick >= 4) { animTick = 0; animFrame = (animFrame+1) % 8; }
  }

  for (int i = 0; i < MAX_OBS; i++) {
    if (!obs[i].active) continue;
    obs[i].x -= obsSpeed;
    if (obs[i].x < -(obs[i].w + 2)) spawnObs(i);
  }

  if (now - lastScoreTick > 130) {
    score++;
    lastScoreTick = now;
    updateDifficulty();
  }

  int sL = STICK_X - 3, sR = STICK_X + 4;
  int sT = (int)playerY - 26, sB = (int)playerY;

  for (int i = 0; i < MAX_OBS; i++) {
    if (!obs[i].active) continue;
    int ox = (int)obs[i].x;
    int ot = GROUND_Y - obs[i].h;
    if (sR > ox+1 && sL < ox+obs[i].w-1 && sB > ot && sT < GROUND_Y) {
      if (score > highScore) { highScore = score; saveHighScore(); }
      gameState = DEAD;
      drawDead();
      delay(500);
      return;
    }
  }

  drawScene();
}
