#include "config.h"
#include "screensaver.h"
#include "UI.h"

#ifdef ESP_DISPLAY
#include "esp32.h"
#elif defined RA_DISPLAY
#include "display/RA8875.h"
#else
#include "display/ILI9341_t3n.h"
#endif

#include "midi_devices.h"

#if defined ESP_DISPLAY
extern espdisplay display;
#elif defined RA_DISPLAY
extern RA8875 display;
#else
extern ILI9341_t3n display;
#endif

uint8_t screensaver_brightness = 255;
uint16_t screensaver_counthue = 0;
extern uint16_t ColorHSV(uint16_t hue, uint8_t sat, uint8_t val);
extern bool remote_active;
bool oled_ring_screensaver_active = false;

#if defined RA_DISPLAY
FLASHMEM void boot_animation() {
  display.setTextSize(2);
  display.fillScreen(0);
  randomSeed(analogRead(0));

  // ---- Adjust these to fill your screen ----
  const int charSpacing = 12;          // extra pixels between chars (try 8..15)
  const int startX = 10;               // left margin – increase if text is cut off
  // -----------------------------------------
  display.setFontSpacing(charSpacing);

  const int cols = 14, rows = 10;
  const int cellW = 16 + charSpacing;  // logical width per character
  const int cellH = 21;
  const int startY = 18;

  // ---- NEW: limit the X position for the word start (0..maxStartX) ----
  const int maxStartX = cols - 10;     // so that the 10‑char word fits entirely
  // --------------------------------------------------------------------

  char chars[cols * rows];
  char text1[] = "WELCOME TO";
  char text2[] = "MICRODEXED";
  uint8_t pos_x1 = random(maxStartX + 1);   // now limited
  uint8_t pos_y1 = random(4) + 1;
  uint8_t pos_x2 = random(maxStartX + 1);   // limited
  uint8_t pos_y2 = random(4) + 5;
  uint8_t fade_point = 60;
  uint8_t hue = random(2);

  // Initial random characters
  for (int i = 0; i < cols * rows; i++)
    chars[i] = 32 + random(92 - 32);

  for (uint8_t f = 0; f < 122; f++) {
    uint16_t grayColor = ColorHSV(0, 0, 255 - f * 2);
    uint16_t wordColor = ColorHSV(hue * 110, f * 3.8, 254);
    uint16_t fadeColor = ColorHSV(hue * 110, fade_point * 3.8, 254 + fade_point - (f * 1.9));

    // Update character values (morphing)
    for (int idx = 0; idx < cols * rows; idx++) {
      int x = idx % cols, y = idx / cols;
      bool inWord1 = (y == pos_y1 && x >= pos_x1 && x < pos_x1 + 10);
      bool inWord2 = (y == pos_y2 && x >= pos_x2 && x < pos_x2 + 10);
      if ((inWord1 || inWord2) && f < fade_point) {
        char target = inWord1 ? text1[x - pos_x1] : text2[x - pos_x2];
        if (chars[idx] > target) chars[idx]--;
        else if (chars[idx] < target) chars[idx]++;
      }
      else {
        if ((chars[idx] > 32 && random(2) != 0) || (f >= fade_point && chars[idx] > 32 && random(7) != 1))
          chars[idx]--;
      }
    }

    // Draw all characters – group colour changes to minimise SPI
    uint16_t lastColor = 0xFFFF;
    for (int y = 0; y < rows; y++) {
      for (int x = 0; x < cols; x++) {
        int idx = y * cols + x;
        // Optional: skip drawing if x would be off-screen (if startX + x*cellW >= display.width())
        int cursorX = startX + x * cellW;
        // if (cursorX >= display.width()) continue;   // optional clip

        bool inWord1 = (y == pos_y1 && x >= pos_x1 && x < pos_x1 + 10);
        bool inWord2 = (y == pos_y2 && x >= pos_x2 && x < pos_x2 + 10);

        uint16_t color;
        if ((inWord1 || inWord2) && f < fade_point)
          color = wordColor;
        else if (inWord1 || inWord2)
          color = fadeColor;
        else
          color = grayColor;

        // Only call setTextColor when the colour actually changes
        if (color != lastColor) {
          display.setTextColor(color, 0);  // opaque black background
          lastColor = color;
        }
        display.setCursor(cursorX, startY + y * cellH);
        display.print(chars[idx]);
      }
    }
  }
}

#else

FLASHMEM void boot_animation()
{
  display.setTextSize(2);
  randomSeed(analogRead(0));
  char chars[16 * 10];
  char chars_buffer[16 * 10];
  char text1[10] = { 'W', 'E', 'L', 'C', 'O', 'M', 'E', ' ', 'T', 'O' };
  char text2[10] = { 'M', 'I', 'C', 'R', 'O', 'D', 'E', 'X', 'E', 'D' };
  uint8_t pos_x_1 = random(4);
  uint8_t pos_y_1 = random(4) + 1;
  uint8_t pos_x_2 = random(4) + 3;
  uint8_t pos_y_2 = random(4) + 5;
  uint8_t match_count_1 = 0;
  uint8_t match_count_2 = 0;
  uint8_t count = 0;
  uint8_t hue = random(2);
  uint8_t fade_point = 60;

  for (uint8_t t = 0; t < 16 * 10; t++)
  {
    chars[t] = 32 + random(92 - 32);
  }

  for (uint8_t f = 0; f < 125; f++)
  {
    for (uint8_t x = 0; x < 16; x++)
    {
      for (uint8_t y = 0; y < 10; y++)
      {
        if (y == pos_y_1 && x >= pos_x_1 && x < pos_x_1 + 10 && f < fade_point)
        {
          if (chars[count] > text1[match_count_1])
            chars[count]--;
          else  if (chars[count] < text1[match_count_1])
            chars[count]++;
          match_count_1++;
          display.setTextColor(ColorHSV(hue * 110, f * 3.8, 254), 0);
        }
        else
          if (y == pos_y_2 && x >= pos_x_2 && x < pos_x_2 + 10 && f < fade_point)
          {
            if (chars[count] > text2[match_count_2])
              chars[count]--;
            else  if (chars[count] < text2[match_count_2])
              chars[count]++;
            match_count_2++;
            display.setTextColor(ColorHSV(hue * 110, f * 3.8, 254), 0);
          }
          else
          {
            if ((chars[count] > 32 && random(2) != 0) || (f >= fade_point && chars[count] > 32 && random(7) != 1))
              chars[count]--;

            if ((y == pos_y_1 && x >= pos_x_1 && x < pos_x_1 + 10) || (y == pos_y_2 && x >= pos_x_2 && x < pos_x_2 + 10))
              display.setTextColor(ColorHSV(hue * 110, fade_point * 3.8, 254 + fade_point - (f * 1.9)), 0);
            else
              display.setTextColor(ColorHSV(0, 0, 255 - f * 2), 0);
          }
        if (chars_buffer[count] != chars[count] || y == pos_y_1 || y == pos_y_2)
        {
          display.setCursor(20 + x * 18, 18 + y * 21);
          display.print(chars[count]);
          chars_buffer[count] = chars[count];
        }
        count++;
      }
    }
    count = 0;
    match_count_1 = 0;
    match_count_2 = 0;
    delay(30);
  }
}
#endif

#ifndef ESP_DISPLAY

uint8_t const qix_num = 22;

typedef struct qix_s
{
  float x0s[qix_num] = {}, y0s[qix_num] = {}, x1s[qix_num] = {}, y1s[qix_num] = {};
  float dx0 = 3.3, dx1 = 4.4, dy0 = 4.8, dy1 = 1.3;
} qix_t;

#ifdef COMPILE_FOR_PSRAM
EXTMEM   // (RAM1 is short; PSRAM is neither cleared nor loaded at the start: qix_screensaver() sets it)
#endif
qix_s qix;
bool qix_ready = false;

/*
 * Permission is hereby granted, free of charge, to any person obtaining a copy of
 * this software and associated documentation files (the "Software"), to deal in
 * the Software without restriction, including without limitation the rights to
 * use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
 * the Software, and to permit persons to whom the Software is furnished to do so,
 * subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
 * FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
 * COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
 * IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
 * CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#ifndef Vector_H
#define Vector_H

template <class T>
class Vector2 {
public:
  T x, y;

  Vector2() :x(0), y(0) {}
  Vector2(T x, T y) : x(x), y(y) {}
  Vector2(const Vector2& v) : x(v.x), y(v.y) {}

  Vector2& operator=(const Vector2& v) {
    x = v.x;
    y = v.y;
    return *this;
  }

  bool operator==(Vector2& v) {
    return x == v.x && y == v.y;
  }

  Vector2 operator+(Vector2& v) {
    return Vector2(x + v.x, y + v.y);
  }
  Vector2 operator-(Vector2& v) {
    return Vector2(x - v.x, y - v.y);
  }

  Vector2& operator+=(Vector2& v) {
    x += v.x;
    y += v.y;
    return *this;
  }
  Vector2& operator-=(Vector2& v) {
    x -= v.x;
    y -= v.y;
    return *this;
  }

  Vector2& operator*=(double s) {
    x *= s;
    y *= s;
    return *this;
  }

  Vector2& operator/=(double s) {
    x /= s;
    y /= s;
    return *this;
  }

  Vector2& normalize() {
    if (length() == 0) return *this;
    *this *= (1.0 / length());
    return *this;
  }

  float dist(Vector2 v) const {
    Vector2 d(v.x - x, v.y - y);
    return d.length();
  }
  float length() const {
    return sqrt(x * x + y * y);
  }

  float mag() const {
    return length();
  }

  float magSq() {
    return (x * x + y * y);
  }

  void truncate(double length) {
    double angle = atan2f(y, x);
    x = length * cos(angle);
    y = length * sin(angle);
  }

  void limit(float max) {
    if (magSq() > max * max) {
      normalize();
      *this *= max;
    }
  }
};

typedef Vector2<float> PVector;

#endif

/*
 * Portions of this code are adapted from "Flocking" in "The Nature of Code" by Daniel Shiffman: http://natureofcode.com/
 * Copyright (c) 2014 Daniel Shiffman
 * http://www.shiffman.net
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of
 * this software and associated documentation files (the "Software"), to deal in
 * the Software without restriction, including without limitation the rights to
 * use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
 * the Software, and to permit persons to whom the Software is furnished to do so,
 * subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
 * FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
 * COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
 * IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
 * CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

 // Flocking
 // Daniel Shiffman <http://www.shiffman.net>
 // The Nature of Code, Spring 2009

 // Boid class
 // Methods for Separation, Cohesion, Alignment added

static const int boidCount = 70;

namespace {   // local class: its methods can be placed in flash (FLASHMEM)
class Boid {
public:

  PVector location;
  PVector velocity;
  PVector acceleration;

  float maxforce;    // Maximum steering force
  float maxspeed;    // Maximum speed

  float desiredseparation = 14;
  float neighbordist = 30;
  //float mass;

  Boid() {}

  Boid(float x, float y) {
    acceleration = PVector(0, 0);
    velocity = PVector(randomf(), randomf());
    location = PVector(x, y);
    maxspeed = 1.5;
    maxforce = 0.22;
  }

  FLASHMEM static float randomf() {
    return mapfloat(random(0, 255), 0, 255, -.5, .5);
  }

  static float mapfloat(float x, float in_min, float in_max, float out_min, float out_max) {
    return (x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
  }

  FLASHMEM void run(Boid boids[]) {
    flock(boids);
    update();
    wrapAroundBorders();
    //bounceOffBorders();
  }

  // Method to update location
  void update() {
    // Update velocity
    velocity += acceleration;
    // Limit speed
    velocity.limit(maxspeed);
    location += velocity;
    // Reset acceleration to 0 each cycle
    acceleration *= 0;
  }

  void applyForce(PVector force) {
    // We could add mass here if we want A = F / M
    acceleration += force;
  }

  void repelForce(PVector obstacle, float radius) {
    //Force that drives boid away from obstacle.

    PVector futPos = location + velocity; //Calculate future position for more effective behavior.
    PVector dist = obstacle - futPos;
    float d = dist.mag();

    if (d <= radius) {
      PVector repelVec = location - obstacle;
      repelVec.normalize();
      if (d != 0) { //Don't divide by zero.
        // float scale = 1.0 / d; //The closer to the obstacle, the stronger the force.
        repelVec.normalize();
        repelVec *= (maxforce * 7);
        if (repelVec.mag() < 0) { //Don't let the boids turn around to avoid the obstacle.
          repelVec.y = 0;
        }
      }
      applyForce(repelVec);
    }
  }

  // We accumulate a new acceleration each time based on three rules
  FLASHMEM void flock(Boid boids[]) {
    PVector sep = separate(boids);   // Separation
    PVector ali = align(boids);      // Alignment
    PVector coh = cohesion(boids);   // Cohesion
    // Arbitrarily weight these forces
    sep *= 1.5;
    ali *= 1.0;
    coh *= 1.0;
    // Add the force vectors to acceleration
    applyForce(sep);
    applyForce(ali);
    applyForce(coh);
  }

  // Separation
  // Method checks for nearby boids and steers away
  FLASHMEM PVector separate(Boid boids[]) {
    PVector steer = PVector(0, 0);
    int count = 0;
    // For every boid in the system, check if it's too close
    for (int i = 0; i < boidCount; i++) {
      Boid other = boids[i];
      float d = location.dist(other.location);
      // If the distance is greater than 0 and less than an arbitrary amount (0 when you are yourself)
      if ((d > 0) && (d < desiredseparation)) {
        // Calculate vector pointing away from neighbor
        PVector diff = location - other.location;
        diff.normalize();
        diff /= d;        // Weight by distance
        steer += diff;
        count++;            // Keep track of how many
      }
    }
    // Average -- divide by how many
    if (count > 0) {
      steer /= (float)count;
    }

    // As long as the vector is greater than 0
    if (steer.mag() > 0) {
      // Implement Reynolds: Steering = Desired - Velocity
      steer.normalize();
      steer *= maxspeed;
      steer -= velocity;
      steer.limit(maxforce);
    }
    return steer;
  }

  // Alignment
  // For every nearby boid in the system, calculate the average velocity
  PVector align(Boid boids[]) {
    PVector sum = PVector(0, 0);
    int count = 0;
    for (int i = 0; i < boidCount; i++) {
      Boid other = boids[i];
      float d = location.dist(other.location);
      if ((d > 0) && (d < neighbordist)) {
        sum += other.velocity;
        count++;
      }
    }
    if (count > 0) {
      sum /= (float)count;
      sum.normalize();
      sum *= maxspeed;
      PVector steer = sum - velocity;
      steer.limit(maxforce);
      return steer;
    }
    else {
      return PVector(0, 0);
    }
  }

  // Cohesion
  // For the average location (i.e. center) of all nearby boids, calculate steering vector towards that location
  PVector cohesion(Boid boids[]) {
    PVector sum = PVector(0, 0);   // Start with empty vector to accumulate all locations
    int count = 0;
    for (int i = 0; i < boidCount; i++) {
      Boid other = boids[i];
      float d = location.dist(other.location);
      if ((d > 0) && (d < neighbordist)) {
        sum += other.location; // Add location
        count++;
      }
    }
    if (count > 0) {
      sum /= count;
      return seek(sum);  // Steer towards the location
    }
    else {
      return PVector(0, 0);
    }
  }

  // A method that calculates and applies a steering force towards a target
  // STEER = DESIRED MINUS VELOCITY
  PVector seek(PVector target) {
    PVector desired = target - location;  // A vector pointing from the location to the target
    // Normalize desired and scale to maximum speed
    desired.normalize();
    desired *= maxspeed;
    // Steering = Desired minus Velocity
    PVector steer = desired - velocity;
    steer.limit(maxforce);  // Limit to maximum steering force
    return steer;
  }

  // A method that calculates a steering force towards a target
  // STEER = DESIRED MINUS VELOCITY
  void arrive(PVector target) {
    PVector desired = target - location;  // A vector pointing from the location to the target
    float d = desired.mag();
    // Normalize desired and scale with arbitrary damping within 50 pixels
    desired.normalize();
    if (d < 4) {
      float m = map(d, 0, 50, 0, maxspeed);
      desired *= m;
    }
    else {
      desired *= maxspeed;
    }

    // Steering = Desired minus Velocity
    PVector steer = desired - velocity;
    steer.limit(maxforce);  // Limit to maximum steering force
    applyForce(steer);

  }

  // Wraparound
  void wrapAroundBorders() {
    if (location.x < 0) location.x = DISPLAY_WIDTH - 1;
    if (location.y < 0) location.y = DISPLAY_HEIGHT - 1;
    if (location.x >= DISPLAY_WIDTH) location.x = 0;
    if (location.y >= DISPLAY_HEIGHT) location.y = 0;
  }

  // bool bounceOffBorders() {
  //     bool bounced = false;

  //     if (location.x >= DISPLAY_WIDTH - 1) {
  //         location.x = DISPLAY_WIDTH - 1;
  //         velocity.x *= -1;
  //         bounced = true;
  //     }
  //     else if (location.x < 0) {
  //         location.x = 0;
  //         velocity.x *= -1;
  //         bounced = true;
  //     }

  //     if (location.y >= DISPLAY_HEIGHT - 1) {
  //         location.y = DISPLAY_HEIGHT - 1;
  //         velocity.y *= -1;
  //         bounced = true;
  //     }
  //     else if (location.y < 0) {
  //         location.y = 0;
  //         velocity.y *= -1;
  //         bounced = true;
  //     }
  //     return bounced;
  // }

};
}  // namespace
/*******************************************************************************/
// start code 3d cube
/*******************************************************************************/

// variables for 3dcube
float r = 0.2; // z
float p = 0;   // x
float q = 0;   // y
float a1x, a1y, a1z;
float a2x, a2y, a2z;
float a3x, a3y, a3z;
float a4x, a4y, a4z;
float a5x, a5y, a5z;
float a6x, a6y, a6z;
float a7x, a7y, a7z;
float a8x, a8y, a8z;
float b1x, b1y;
float b2x, b2y;
float b3x, b3y;
float b4x, b4y;
float b5x, b5y;
float b6x, b6y;
float b7x, b7y;
float b8x, b8y;

float b1x_old, b1y_old;
float b2x_old, b2y_old;
float b3x_old, b3y_old;
float b4x_old, b4y_old;
float b5x_old, b5y_old;
float b6x_old, b6y_old;
float b7x_old, b7y_old;
float b8x_old, b8y_old;

float scaler = 2;
float x_rot, y_rot, z_rot;

FLASHMEM void InitializeCube(void)
{
  // define the points of the cube
  a1x = 1;
  a1y = 1;
  a1z = 1;
  a2x = 1;
  a2y = 1;
  a2z = -1;
  a3x = -1;
  a3y = 1;
  a3z = -1;
  a4x = -1;
  a4y = 1;
  a4z = 1;
  a5x = 1;
  a5y = -1;
  a5z = 1;
  a6x = 1;
  a6y = -1;
  a6z = -1;
  a7x = -1;
  a7y = -1;
  a7z = -1;
  a8x = -1;
  a8y = -1;
  a8z = 1;

  x_rot = 0.016;
  y_rot = 0.02;
  z_rot = 0.0224;

  return;
}

FLASHMEM void topolar(float a, float b, float* r, float* theta)
{
  *theta = atan2(b, a);
  *r = sqrt(pow(a, 2) + pow(b, 2));
  return;
}

FLASHMEM void torect(float r, float theta, float* a, float* b)
{
  *a = r * cos(theta);
  *b = r * sin(theta);
  return;
}

FLASHMEM void project(float ax, float ay, float az, float* bx, float* by)
{
  // three point perspective
  *bx = ax / (p * ax + q * ay + r * az + 1) * (float)9.4 * scaler + (DISPLAY_WIDTH / 2);
  *by = ay / (p * ax + q * ay + r * az + 1) * (float)9.4 * scaler + (DISPLAY_HEIGHT / 2) - 8;
}

FLASHMEM void rotate(float* a, float* b, float theta)
{
  float r, theta_new;

  topolar(*a, *b, &r, &theta_new);
  theta_new = theta_new + theta;
  torect(r, theta_new, a, b);
  return;
}

FLASHMEM void rotatex(float* ax, float* ay, float* az, float theta)
{
  rotate(ay, az, theta);
  return;
}

FLASHMEM void rotatey(float* ax, float* ay, float* az, float theta)
{
  rotate(az, ax, theta);
  return;
}

FLASHMEM void rotatez(float* ax, float* ay, float* az, float theta)
{
  rotate(ax, ay, theta);
  return;
}

FLASHMEM void RotateCubeX(float angle)
{
  // rotate the points of the the cube around the X axis
  rotatex(&a1x, &a1y, &a1z, angle);
  rotatex(&a2x, &a2y, &a2z, angle);
  rotatex(&a3x, &a3y, &a3z, angle);
  rotatex(&a4x, &a4y, &a4z, angle);
  rotatex(&a5x, &a5y, &a5z, angle);
  rotatex(&a6x, &a6y, &a6z, angle);
  rotatex(&a7x, &a7y, &a7z, angle);
  rotatex(&a8x, &a8y, &a8z, angle);
  return;
}

FLASHMEM void RotateCubeY(float angle)
{
  // rotate the points of the the cube around the Y axis
  rotatey(&a1x, &a1y, &a1z, angle);
  rotatey(&a2x, &a2y, &a2z, angle);
  rotatey(&a3x, &a3y, &a3z, angle);
  rotatey(&a4x, &a4y, &a4z, angle);
  rotatey(&a5x, &a5y, &a5z, angle);
  rotatey(&a6x, &a6y, &a6z, angle);
  rotatey(&a7x, &a7y, &a7z, angle);
  rotatey(&a8x, &a8y, &a8z, angle);
  return;
}

FLASHMEM void RotateCubeZ(float angle)
{
  // rotate the points of the cube around the Z axis
  rotatez(&a1x, &a1y, &a1z, angle);
  rotatez(&a2x, &a2y, &a2z, angle);
  rotatez(&a3x, &a3y, &a3z, angle);
  rotatez(&a4x, &a4y, &a4z, angle);
  rotatez(&a5x, &a5y, &a5z, angle);
  rotatez(&a6x, &a6y, &a6z, angle);
  rotatez(&a7x, &a7y, &a7z, angle);
  rotatez(&a8x, &a8y, &a8z, angle);
  return;
}

FLASHMEM void ProjectCube()
{
  // project the 3 points of the cube into the X,Y plane
  project(a1x, a1y, a1z, &b1x, &b1y);
  project(a2x, a2y, a2z, &b2x, &b2y);
  project(a3x, a3y, a3z, &b3x, &b3y);
  project(a4x, a4y, a4z, &b4x, &b4y);
  project(a5x, a5y, a5z, &b5x, &b5y);
  project(a6x, a6y, a6z, &b6x, &b6y);
  project(a7x, a7y, a7z, &b7x, &b7y);
  project(a8x, a8y, a8z, &b8x, &b8y);
}

FLASHMEM void DrawCube()
{
  int col = ColorHSV(screensaver_counthue, 254, screensaver_brightness);

  display.drawLine(b5x_old, b5y_old, b8x_old, b8y_old, COLOR_BACKGROUND);
  display.drawLine(b5x_old, b5y_old, b6x_old, b6y_old, COLOR_BACKGROUND);
  display.drawLine(b2x_old, b2y_old, b6x_old, b6y_old, COLOR_BACKGROUND);
  display.drawLine(b8x_old, b8y_old, b7x_old, b7y_old, COLOR_BACKGROUND);
  display.drawLine(b2x_old, b2y_old, b3x_old, b3y_old, COLOR_BACKGROUND);
  display.drawLine(b7x_old, b7y_old, b6x_old, b6y_old, COLOR_BACKGROUND);
  display.drawLine(b7x_old, b7y_old, b3x_old, b3y_old, COLOR_BACKGROUND);
  display.drawLine(b1x_old, b1y_old, b5x_old, b5y_old, COLOR_BACKGROUND);
  display.drawLine(b4x_old, b4y_old, b3x_old, b3y_old, COLOR_BACKGROUND);
  display.drawLine(b1x_old, b1y_old, b4x_old, b4y_old, COLOR_BACKGROUND);
  display.drawLine(b4x_old, b4y_old, b8x_old, b8y_old, COLOR_BACKGROUND);
  display.drawLine(b1x_old, b1y_old, b2x_old, b2y_old, COLOR_BACKGROUND);

  display.drawLine(b5x, b5y, b8x, b8y, col);
  display.drawLine(b5x, b5y, b6x, b6y, col);
  display.drawLine(b2x, b2y, b6x, b6y, col);
  display.drawLine(b8x, b8y, b7x, b7y, col);
  display.drawLine(b2x, b2y, b3x, b3y, col);
  display.drawLine(b7x, b7y, b6x, b6y, col);
  display.drawLine(b7x, b7y, b3x, b3y, col);
  display.drawLine(b1x, b1y, b5x, b5y, col);
  display.drawLine(b4x, b4y, b3x, b3y, col);
  display.drawLine(b1x, b1y, b4x, b4y, col);
  display.drawLine(b4x, b4y, b8x, b8y, col);
  display.drawLine(b1x, b1y, b2x, b2y, col);

  b1x_old = b1x;
  b1y_old = b1y;
  b2x_old = b2x;
  b2y_old = b2y;
  b3x_old = b3x;
  b3y_old = b3y;
  b4x_old = b4x;
  b4y_old = b4y;
  b5x_old = b5x;
  b5y_old = b5y;
  b6x_old = b6x;
  b6y_old = b6y;
  b7x_old = b7x;
  b7y_old = b7y;
  b8x_old = b8x;
  b8y_old = b8y;

  return;
}

FLASHMEM void qix_screensaver()
{
  if (!qix_ready) {
    qix = qix_s();
    qix_ready = true;
  }
  display.drawLine(qix.x0s[qix_num - 1], qix.y0s[qix_num - 1], qix.x1s[qix_num - 1], qix.y1s[qix_num - 1], 0);
  for (uint8_t j = 0; j < qix_num - 1; j++)
  {
    uint16_t hsv = (screensaver_counthue + 2 * j) % 360;
    display.drawLine(qix.x0s[j], qix.y0s[j], qix.x1s[j], qix.y1s[j], ColorHSV(hsv, 254, screensaver_brightness));
  }
  for (uint8_t j = qix_num - 1; j >= 1; j--)
  {
    qix.x0s[j] = qix.x0s[j - 1];
    qix.x1s[j] = qix.x1s[j - 1];
    qix.y0s[j] = qix.y0s[j - 1];
    qix.y1s[j] = qix.y1s[j - 1];
  }
  qix.x0s[0] += qix.dx0;
  qix.x1s[0] += qix.dx1;
  qix.y0s[0] += qix.dy0;
  qix.y1s[0] += qix.dy1;
#define limit(v, dv, max_v)         \
    {                               \
        if (v < 0)                  \
        {                           \
            v = 0;                  \
            dv = (rand() & 6) + 2;  \
        }                           \
        if (v >= max_v)             \
        {                           \
            v = max_v - 1;          \
            dv = -(rand() & 6) - 2; \
        }                           \
    }
  limit(qix.x0s[0], qix.dx0, TFT_HEIGHT);
  limit(qix.x1s[0], qix.dx1, TFT_HEIGHT);
  limit(qix.y0s[0], qix.dy0, TFT_WIDTH);
  limit(qix.y1s[0], qix.dy1, TFT_WIDTH);
#undef limit
}

FLASHMEM void cube_frame()
{
  // rotate the cube points around the defined axis
  RotateCubeX(x_rot);
  RotateCubeY(y_rot);
  RotateCubeZ(z_rot);

  // perform a 2D project of the 3D object onto the X,Y plane
  // with Z perspective
  ProjectCube();
  // Draw the cube on the screen
  DrawCube();
}

FLASHMEM void cube_screensaver()
{
  cube_frame();

  static float time = 0.0f;
  time += 0.05f; // Adjust this value to control animation speed

  // Smooth oscillation between 2 and 7 using sine wave
  scaler = 4.5f + 2.5f * sinf(time); // 4.5 ± 2.5 = range [2, 7]
}

/*
copyright 2007 Mike Edwards

 This program is free software; you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation; version 2 of the License.

 This program is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.
 */

 //using the algorithm from http://freespace.virgin.net/hugo.elias/models/m_perlin.html

//common:


FLASHMEM float Noise2(float x, float y)
{
  long noise;
  noise = (long)x + (long)y * 57;
  return (1.0 - ((long)(noise * (noise * noise * 15731L + 789221L) + 1376312589L) & 0x7fffffff) / 1073741824.0);
}

FLASHMEM float SmoothNoise2(float x, float y)
{
  float corners, sides, center;
  corners = (Noise2(x - 1, y - 1) + Noise2(x + 1, y - 1) + Noise2(x - 1, y + 1) + Noise2(x + 1, y + 1)) / 16;
  sides = (Noise2(x - 1, y) + Noise2(x + 1, y) + Noise2(x, y - 1) + Noise2(x, y + 1)) / 8;
  center = Noise2(x, y) / 4;
  return (corners + sides + center);
}

FLASHMEM float CosineInterpolate(float a, float b, float x)
{
  float ft = x * 3.1415927;
  float f = (1 - cos(ft)) * .5;
  return(a * (1 - f) + b * f);
}

float Interpolate(float a, float b, float x)
{
  return(CosineInterpolate(a, b, x));
}
FLASHMEM float InterpolatedNoise2(float x, float y)
{
  float v1, v2, v3, v4, i1, i2, fractionX, fractionY;
  long longX, longY;
  longX = (long)(x);
  fractionX = x - longX;
  longY = (long)(y);
  fractionY = y - longY;
  v1 = SmoothNoise2(longX, longY);
  v2 = SmoothNoise2(longX + 1, longY);
  v3 = SmoothNoise2(longX, longY + 1);
  v4 = SmoothNoise2(longX + 1, longY + 1);
  i1 = Interpolate(v1, v2, fractionX);
  i2 = Interpolate(v3, v4, fractionX);
  return(Interpolate(i1, i2, fractionY));
}
float LinearInterpolate(float a, float b, float x)
{
  return(a * (1 - x) + b * x);
}
float  persistence;

#if defined RA_DISPLAY

// Single octave of our fast integer noise (range roughly -1..1)
FLASHMEM static float single_octave(float x, float y) {
  int ix = (int)floorf(x);
  int iy = (int)floorf(y);
  float fx = x - ix;
  float fy = y - iy;

  // Hash function (same as before)
  auto hash = [](int a, int b) -> uint32_t {
    uint32_t n = a + b * 57;
    n = (n << 13) ^ n;
    return (n * (n * n * 15731 + 789221) + 1376312589) & 0x7fffffff;
    };

  uint32_t h00 = hash(ix, iy);
  uint32_t h10 = hash(ix + 1, iy);
  uint32_t h01 = hash(ix, iy + 1);
  uint32_t h11 = hash(ix + 1, iy + 1);

  // Map hash to [-1, 1]
  auto to_float = [](uint32_t h) -> float {
    return ((h % 1024) / 512.0f) - 1.0f;
    };

  float v00 = to_float(h00);
  float v10 = to_float(h10);
  float v01 = to_float(h01);
  float v11 = to_float(h11);

  // Smooth interpolation
  float sx = fx * fx * (3 - 2 * fx);
  float sy = fy * fy * (3 - 2 * fy);

  float v0 = v00 * (1 - sx) + v10 * sx;
  float v1 = v01 * (1 - sx) + v11 * sx;
  return v0 * (1 - sy) + v1 * sy;
}

// Fractal Brownian Motion (fBm) – exactly like the original but faster
FLASHMEM float PerlinNoise2(float x, float y, float persistence, int octaves) {
  float total = 0.0f;
  float frequency = 1.0f;
  float amplitude = 1.0f;
  float maxValue = 0.0f;

  for (int i = 0; i < octaves; i++) {
    total += single_octave(x * frequency, y * frequency) * amplitude;
    maxValue += amplitude;
    amplitude *= persistence;
    frequency *= 2.0f;
  }
  // Normalise to roughly [-1, 1] (original Perlin noise also does this)
  return total / maxValue;
}


// Clipping boundaries for your 640×480 area
#define TERRAIN_CLIP_X_MIN 0
#define TERRAIN_CLIP_X_MAX 639/2   // 640 - 1
#define TERRAIN_CLIP_Y_MIN 0
#define TERRAIN_CLIP_Y_MAX 479/2   // 480 - 1

// Helper: compute outcode for Cohen–Sutherland
FLASHMEM static int terrain_outcode(int16_t x, int16_t y) {
  int code = 0;
  if (x < TERRAIN_CLIP_X_MIN) code |= 1;      // left
  else if (x > TERRAIN_CLIP_X_MAX) code |= 2; // right
  if (y < TERRAIN_CLIP_Y_MIN) code |= 4;      // bottom
  else if (y > TERRAIN_CLIP_Y_MAX) code |= 8; // top
  return code;
}

// Clipped line drawing for terrain – only draws inside 640×480
FLASHMEM void drawlineClipped(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t color) {
  int outcode0 = terrain_outcode(x0, y0);
  int outcode1 = terrain_outcode(x1, y1);
  bool accept = false;

  while (true) {
    if (!(outcode0 | outcode1)) {
      // Both endpoints inside – accept
      accept = true;
      break;
    }
    else if (outcode0 & outcode1) {
      // Both outside on the same side – reject completely
      break;
    }
    else {
      // Need to clip
      int outcodeOut = outcode0 ? outcode0 : outcode1;
      int16_t x, y;

      // Find intersection with clipping boundary
      if (outcodeOut & 1) { // left
        x = TERRAIN_CLIP_X_MIN;
        y = y0 + (int32_t)(y1 - y0) * (TERRAIN_CLIP_X_MIN - x0) / (x1 - x0);
      }
      else if (outcodeOut & 2) { // right
        x = TERRAIN_CLIP_X_MAX;
        y = y0 + (int32_t)(y1 - y0) * (TERRAIN_CLIP_X_MAX - x0) / (x1 - x0);
      }
      else if (outcodeOut & 4) { // bottom
        y = TERRAIN_CLIP_Y_MIN;
        x = x0 + (int32_t)(x1 - x0) * (TERRAIN_CLIP_Y_MIN - y0) / (y1 - y0);
      }
      else { // top
        y = TERRAIN_CLIP_Y_MAX;
        x = x0 + (int32_t)(x1 - x0) * (TERRAIN_CLIP_Y_MAX - y0) / (y1 - y0);
      }

      // Replace the outside point with the intersection
      if (outcodeOut == outcode0) {
        x0 = x; y0 = y;
        outcode0 = terrain_outcode(x0, y0);
      }
      else {
        x1 = x; y1 = y;
        outcode1 = terrain_outcode(x1, y1);
      }
    }
  }
  if (accept) {
    // Draw the clipped line using your existing macro
    display.drawLine(x0, y0, x1, y1, color);
  }
}

// Use the actual drawing area size
#define DISPLAY_WIDTH_TERRAIN  640/2
#define DISPLAY_HEIGHT_TERRAIN 480/2

FLASHMEM void terrain_project(float ax, float ay, float az, float* bx, float* by)
{
  // Three‑point perspective, centered in 640×480 area
  *bx = ax / (p * ax + q * ay + r * az + 1) + ((DISPLAY_WIDTH / 2));
  *by = ay / (p * ax + q * ay + r * az + 1) + ((DISPLAY_HEIGHT / 2.2));


}
using namespace std;
int fly = 1;

namespace {   // local class: its methods can be placed in flash (FLASHMEM)
class Terrain {
public:
  int cols, rows;
  int scl = 29;                         // from speed optimisation
  int xoffset = DISPLAY_WIDTH_TERRAIN / 2;
  int octaves;
  float yy = 3.0;                        // adjust as needed to fill screen
  float ang = -0.045;


 FLASHMEM  void setup() {
    fly = 1;
    cols = DISPLAY_WIDTH_TERRAIN / scl;   // 640/32 = 20
    rows = DISPLAY_HEIGHT_TERRAIN / scl + 12; // 480/32+12 = 27
    octaves = 3;
  }


  FLASHMEM void draw(int yOffset)
  {
    float d_x1 = 0;
    float d_x2 = 0;
    float d_y1 = 0;
    float d_y2 = 0;
    int col;
    uint8_t z_shift = 0;
    for (int y = yOffset; y < rows; y++) {
      // darken at horizon a bit
      uint8_t brightness = screensaver_brightness;
      float factor = (y - yOffset) * 0.05;
      brightness *= min(factor, 1.0);

      for (int x = 0; x < cols + 4; x++) {
        for (uint8_t d = 0; d < 2; d++) {
          if (d == 0)
          {
            col = COLOR_BACKGROUND;
            z_shift = 1;
          }
          else
          {
            col = ColorHSV(screensaver_counthue, 254, brightness);
            z_shift = 0;
          }
          a1x = x * scl - xoffset;
          a1y = y * yy;
          a1z = PerlinNoise2((float)x, y - fly + z_shift, persistence, octaves);
          rotatex(&a1x, &a1y, &a1z, ang);
          terrain_project(a1x, a1y, a1z, &b1x, &b1y);
          d_x1 = b1x;
          d_y1 = b1y;
          a1x = (x + 1) * scl - xoffset;
          a1y = y * yy;
          a1z = PerlinNoise2((float)(x + 1), y - fly + z_shift, persistence, octaves);
          rotatex(&a1x, &a1y, &a1z, ang);
          terrain_project(a1x, a1y, a1z, &b1x, &b1y);
          d_x2 = b1x;
          d_y2 = b1y;
          drawlineClipped(d_x1, d_y1, d_x2, d_y2, col);
          a1y = y * yy + yy;
          a1z = PerlinNoise2((float)(x + 1), (y + 1 - fly + z_shift), persistence, octaves);
          rotatex(&a1x, &a1y, &a1z, ang);
          terrain_project(a1x, a1y, a1z, &b1x, &b1y);
          d_x1 = b1x;
          d_y1 = b1y;
          drawlineClipped(d_x1, d_y1, d_x2, d_y2, col);
        }
      }
      check_midi_devices();
    }
    fly = fly + 1;
  }
};
}  // namespace


Terrain terrain;
int yTerrainOffset = 0;

FLASHMEM void terrain_init()
{
  terrain.setup();
  if (rand() & 0x01) {
    yTerrainOffset = 3;
    splash_draw_header();
    splash_draw_D();
    splash_draw_X(1);
    splash_draw_reverseD();
  }
  else {
    yTerrainOffset = 0;
    draw_logo2(20);
  }
}
FLASHMEM void terrain_frame()
{
  terrain.draw(yTerrainOffset);
}


#else

FLASHMEM float PerlinNoise2(float x, float y, float persistance, int octaves)
{
  float frequency, amplitude;
  float total = 0.0;
  for (int i = 0; i <= octaves - 1; i++)
  {
    frequency = pow(2, i);
    amplitude = pow(persistence, i);
    total = total + InterpolatedNoise2(x * frequency, y * frequency) * amplitude;
  }
  return(total);
}

FLASHMEM void terrain_project(float ax, float ay, float az, float* bx, float* by)
{
  // three point perspective
  *bx = ax / (p * ax + q * ay + r * az + 1) + DISPLAY_WIDTH / 2;
  *by = ay / (p * ax + q * ay + r * az + 1) + 110;

}
using namespace std;
int fly = 1;

namespace {   // local class: its methods can be placed in flash (FLASHMEM)
class Terrain {
public:
  int cols, rows;
  int scl = 16;
  int xoffset = DISPLAY_WIDTH / 2 + scl * 2;
  int octaves;
  float yy = 3.0;
  float ang = -0.04;
 FLASHMEM  void setup()
  {
    // display.fillScreen(COLOR_BACKGROUND);
    fly = 1;
    cols = DISPLAY_WIDTH / scl;
    rows = DISPLAY_HEIGHT / scl + 7;
    //persistence affects the degree to which the "finer" noise is seen
    persistence = 0.25;
    //octaves are the number of "layers" of noise that get computed
    octaves = 3;
  }
  FLASHMEM void draw(int yOffset)
  {
    float d_x1 = 0;
    float d_x2 = 0;
    float d_y1 = 0;
    float d_y2 = 0;
    int col;
    uint8_t z_shift = 0;
    for (int y = yOffset; y < rows; y++) {
      // darken at horizon a bit
      uint8_t brightness = screensaver_brightness;
      float factor = (y - yOffset) * 0.05;
      brightness *= min(factor, 1.0);

      for (int x = 0; x < cols + 4; x++) {
        for (uint8_t d = 0; d < 2; d++) {
          if (d == 0)
          {
            col = COLOR_BACKGROUND;
            z_shift = 1;
          }
          else
          {
            col = ColorHSV(screensaver_counthue, 254, brightness);
            z_shift = 0;
          }
          a1x = x * scl - xoffset;
          a1y = y * yy;
          a1z = PerlinNoise2((float)x, y - fly + z_shift, persistence, octaves);
          rotatex(&a1x, &a1y, &a1z, ang);
          terrain_project(a1x, a1y, a1z, &b1x, &b1y);
          d_x1 = b1x;
          d_y1 = b1y;
          a1x = (x + 1) * scl - xoffset;
          a1y = y * yy;
          a1z = PerlinNoise2((float)(x + 1), y - fly + z_shift, persistence, octaves);
          rotatex(&a1x, &a1y, &a1z, ang);
          terrain_project(a1x, a1y, a1z, &b1x, &b1y);
          d_x2 = b1x;
          d_y2 = b1y;
          display.drawLine(d_x1, d_y1, d_x2, d_y2, col);
          a1y = y * yy + yy;
          a1z = PerlinNoise2((float)(x + 1), (y + 1 - fly + z_shift), persistence, octaves);
          rotatex(&a1x, &a1y, &a1z, ang);
          terrain_project(a1x, a1y, a1z, &b1x, &b1y);
          d_x1 = b1x;
          d_y1 = b1y;
          display.drawLine(d_x1, d_y1, d_x2, d_y2, col);
        }
      }
      check_midi_devices();
    }
    fly = fly + 1;
  }
};
}  // namespace

Terrain terrain;
int yTerrainOffset = 0;

FLASHMEM void terrain_init()
{
  terrain.setup();
  if (rand() & 0x01) {
    yTerrainOffset = 3;
    splash_draw_header();
    splash_draw_D();
    splash_draw_X(1);
    splash_draw_reverseD();
  }
  else {
    yTerrainOffset = 0;
    draw_logo2(20);
  }
}
FLASHMEM void terrain_frame()
{
  terrain.draw(yTerrainOffset);
}
#endif

namespace {   // local class: its methods can be placed in flash (FLASHMEM)
class PatternFlock {
public:

  Boid boids[boidCount];
  Boid predator;
  PVector wind;

  int flock_buffer_x[boidCount] = {};
  int flock_buffer_y[boidCount] = {};

  int predator_buffer_x = 0;
  int predator_buffer_y = 0;

  FLASHMEM void start() {
    for (int i = 0; i < boidCount; i++) {
      boids[i] = Boid(random(DISPLAY_WIDTH), random(DISPLAY_HEIGHT));
    }
    predator = Boid(random(DISPLAY_WIDTH), random(DISPLAY_HEIGHT));
    predator.maxforce *= 1.6666666;
    predator.maxspeed *= 1.1;
    predator.neighbordist = 25.0;
    predator.desiredseparation = 0.0;
  }

  unsigned int drawFrame() {
    bool applyWind = random(0, 255) > 250;
    if (applyWind) {
      wind.x = Boid::randomf();
      wind.y = Boid::randomf();
    }

    int col = ColorHSV(0, 0, screensaver_brightness);
    for (int i = 0; i < boidCount; i++) {
      Boid* boid = &boids[i];

      // flee from predator
      boid->repelForce(predator.location, 25);

      boid->run(boids);
      PVector location = boid->location;

      display.fillRect(flock_buffer_x[i], flock_buffer_y[i], 2, 2, COLOR_BACKGROUND);
      display.fillRect(location.x, location.y, 2, 2, col);

      flock_buffer_x[i] = location.x;
      flock_buffer_y[i] = location.y;

      if (applyWind) {
        boid->applyForce(wind);
        applyWind = false;
      }
    }

    predator.run(boids);
    PVector location = predator.location;
    display.fillCircle(predator_buffer_x, predator_buffer_y, 3, COLOR_BACKGROUND);
    display.fillCircle(location.x, location.y, 3, ColorHSV(screensaver_counthue, 255, screensaver_brightness));
    predator_buffer_x = location.x;
    predator_buffer_y = location.y;

    return 50;
  }
};
}  // namespace
#ifdef COMPILE_FOR_PSRAM
EXTMEM   // (RAM1 is short; PSRAM is not cleared at the start: start() and its constructor do)
#endif
PatternFlock flock_instance;

FLASHMEM void flock_init()
{
  flock_instance.start();
}
FLASHMEM void flock_frame()
{
  flock_instance.drawFrame();
}

namespace {   // local class: its methods can be placed in flash (FLASHMEM)
class GameOfLife {
private:
  uint16_t col = COLOR_SYSTEXT;
  uint8_t CELL_SIZE = 4; // Adjustable cell size
  uint16_t GRID_WIDTH;
  uint16_t GRID_HEIGHT;
  uint8_t** grid;
  uint8_t** newGrid;

public:
  GameOfLife(uint8_t cellSize = 4) : CELL_SIZE(cellSize) {
    GRID_WIDTH = DISPLAY_WIDTH / CELL_SIZE;
    GRID_HEIGHT = DISPLAY_HEIGHT / CELL_SIZE;

    // Allocate grid memory
    grid = new uint8_t * [GRID_WIDTH];
    newGrid = new uint8_t * [GRID_WIDTH];
    for (uint16_t x = 0; x < GRID_WIDTH; x++) {
      grid[x] = new uint8_t[GRID_HEIGHT];
      newGrid[x] = new uint8_t[GRID_HEIGHT];
    }
  }

  ~GameOfLife() {
    // Free memory
    for (uint16_t x = 0; x < GRID_WIDTH; x++) {
      delete[] grid[x];
      delete[] newGrid[x];
    }
    delete[] grid;
    delete[] newGrid;
  }

    FLASHMEM void gol_initialize() {
    randomSeed(analogRead(0));
      col = ColorHSV(screensaver_counthue, 254, 254);
    for (uint16_t x = 0; x < GRID_WIDTH; x++) {
      for (uint16_t y = 0; y < GRID_HEIGHT; y++) {
        // Random initialization - about 15% of cells alive
        grid[x][y] = (random(100) < 15) ? 1 : 0;
        drawCell(x, y, grid[x][y]);
      }
    }
  }

  FLASHMEM void update() {
  
    computeNextGeneration();
  }

  FLASHMEM void setCellSize(uint8_t size) {
    if (size < 2) size = 2;
    if (size > 20) size = 20;
    if (size != CELL_SIZE) {
      CELL_SIZE = size;
      resetGridDimensions();
      gol_initialize();
    }
  }

private:
  FLASHMEM void resetGridDimensions() {
    // Free old memory
    for (uint16_t x = 0; x < GRID_WIDTH; x++) {
      delete[] grid[x];
      delete[] newGrid[x];
    }
    delete[] grid;
    delete[] newGrid;

    // Calculate new dimensions
    GRID_WIDTH = DISPLAY_WIDTH / CELL_SIZE;
    GRID_HEIGHT = DISPLAY_HEIGHT / CELL_SIZE;

    // Allocate new memory
    grid = new uint8_t * [GRID_WIDTH];
    newGrid = new uint8_t * [GRID_WIDTH];
    for (uint16_t x = 0; x < GRID_WIDTH; x++) {
      grid[x] = new uint8_t[GRID_HEIGHT];
      newGrid[x] = new uint8_t[GRID_HEIGHT];
    }
  }

  FLASHMEM void computeNextGeneration() {
    // Compute next generation
    for (uint16_t x = 0; x < GRID_WIDTH; x++) {
      for (uint16_t y = 0; y < GRID_HEIGHT; y++) {
        uint8_t neighbors = countNeighbors(x, y);

        // Apply Conway's rules
        if (grid[x][y] == 1) {
          newGrid[x][y] = (neighbors == 2 || neighbors == 3) ? 1 : 0;
        }
        else {
          newGrid[x][y] = (neighbors == 3) ? 1 : 0;
        }
      }
    }

    // Copy new generation to current and update display
    for (uint16_t x = 0; x < GRID_WIDTH; x++) {
      for (uint16_t y = 0; y < GRID_HEIGHT; y++) {
        if (grid[x][y] != newGrid[x][y]) {
          grid[x][y] = newGrid[x][y];
          drawCell(x, y, grid[x][y]);
        }
      }
    }
  }

  FLASHMEM uint8_t countNeighbors(uint16_t x, uint16_t y) {
    uint8_t count = 0;
    for (int8_t i = -1; i <= 1; i++) {
      for (int8_t j = -1; j <= 1; j++) {
        if (i == 0 && j == 0) continue;

        int16_t nx = x + i;
        int16_t ny = y + j;

        // Wrap around the edges
        if (nx < 0) nx = GRID_WIDTH - 1;
        if (nx >= GRID_WIDTH) nx = 0;
        if (ny < 0) ny = GRID_HEIGHT - 1;
        if (ny >= GRID_HEIGHT) ny = 0;

        count += grid[nx][ny];
      }
    }
    return count;
  }

  FLASHMEM void drawCell(uint16_t x, uint16_t y, uint8_t state) {
    display.fillRect(x * CELL_SIZE, y * CELL_SIZE, CELL_SIZE, CELL_SIZE, state ? col : COLOR_BACKGROUND);
  }
};
}  // namespace

// Global instance
GameOfLife life;

FLASHMEM void gol_setup() {
  // Initialize your display here

  life.gol_initialize();
}

FLASHMEM void gol_loop() {
  life.update();
  delay(120); // Adjust speed as needed
}

//Connection Machine CM5
// Use bit-packed storage for exact same dimensions: 18 rows x 34 columns
constexpr uint16_t CM5_ROWS = 18, CM5_COLS = 34;
constexpr uint16_t CM5_WORDS = (CM5_ROWS * CM5_COLS + 31) / 32; // 612 bits -> 20 words
uint32_t ar_bits[CM5_WORDS] = { 0 };
uint8_t pixel;
uint8_t w = 16;
uint8_t spacer = 4;
#define RNUM_SEED 0xBAD
static uint16_t rnum = RNUM_SEED;

FLASHMEM static uint16_t get_random_bit(void)
{
#define X rnum
  uint16_t lfsr_bit = ((X >> 0) ^ (X >> 1) ^ (X >> 3) ^ (X >> 12)) & 1;
  uint16_t rand_bit = (X | (X >> 2)) & 1;
#undef X
  rnum = (lfsr_bit << 15) | (rnum >> 1);
  return rand_bit;
}

// Get pixel from bit-packed array 
FLASHMEM bool get_pixel(uint8_t i, uint8_t j) {
  uint16_t index = i * 34 + j;  // 34 columns like original
  uint8_t array_index = index / 32;
  uint8_t bit_index = index % 32;
  return (ar_bits[array_index] >> bit_index) & 1;
}

// Set pixel in bit-packed array 
FLASHMEM void set_pixel(uint8_t i, uint8_t j, bool state) {
  uint16_t index = i * 34 + j;  // 34 columns like original
  uint8_t array_index = index / 32;
  uint8_t bit_index = index % 32;

  if (state) {
    ar_bits[array_index] |= (1UL << bit_index);
  }
  else {
    ar_bits[array_index] &= ~(1UL << bit_index);
  }
}

FLASHMEM void paintCM5_I(int x, int y) {
  uint8_t i, j;
  uint8_t ledsize = 3;
  for (i = 0; i < w; i++) {
    for (j = 0; j < 32; j++) {
      bool pixel = get_pixel(i, j);
      if (j % 2 == 0) {
        if (pixel)
          display.fillRect(((w - i) * spacer) - spacer + x, j * spacer + y, ledsize, ledsize, RED);
        else
          display.fillRect(((w - i) * spacer) - spacer + x, j * spacer + y, ledsize, ledsize, COLOR_BACKGROUND);
      }
      else {
        if (pixel)
          display.fillRect(((i + 1) * spacer) - spacer + x, j * spacer + y, ledsize, ledsize, RED);
        else
          display.fillRect(((i + 1) * spacer) - spacer + x, j * spacer + y, ledsize, ledsize, COLOR_BACKGROUND);
      }
    }
  }
}

FLASHMEM void CM5_init() {
  display.fillScreen(COLOR_BACKGROUND);
  // Clear the bit array
  for (int i = 0; i < CM5_WORDS; i++) {
    ar_bits[i] = 0;
  }
}

FLASHMEM void CM5_frame_I() {
  uint16_t bit;

  for (int j = 32; j >= 0; j--) {
    bit = get_random_bit();
    if (bit == 0) {
      set_pixel(w, j, true);  // ar[w][j] = 1 where w=16
    }
    else {
      set_pixel(w, j, false); // ar[w][j] = 0
    }
  }

  // shifting logic
  for (int j = 0; j < 32; j++) {
    for (int i = 0; i < w + 1; i++) {
      bool pixel_val = get_pixel(i + 1, j);
      set_pixel(i, j, pixel_val);
    }
  }

  // drawing calls
  for (int xx = 0; xx < 3; xx++) {
    paintCM5_I((xx * 32) * spacer, spacer);
    paintCM5_I((xx * 32) * spacer, spacer * 32);
  }

  check_midi_devices();
  delay(100);
}

FLASHMEM void paintCM5_II(int x, int y) {
  uint8_t offset = DISPLAY_WIDTH / 2 - ((spacer * 2) * 9);
  uint8_t i, j;
  uint8_t ledsize = 6;

  for (i = 0; i < w; i++) {
    for (j = 0; j < 32; j++) {
      bool pixel = get_pixel(i, j);
      if (j % 2 == 0) {
        if (pixel)
          display.fillRect(offset + ((w - i) * spacer * 2) + x, (j * 3) * spacer + y, ledsize, ledsize, RED);
        else
          display.fillRect(offset + ((w - i) * spacer * 2) + x, (j * 3) * spacer + y, ledsize, ledsize, COLOR_BACKGROUND);
      }
      else {
        if (pixel)
          display.fillRect(offset + ((i + 1) * spacer * 2) + x, (j * 3) * spacer + y, ledsize, ledsize, RED);
        else
          display.fillRect(offset + ((i + 1) * spacer * 2) + x, (j * 3) * spacer + y, ledsize, ledsize, COLOR_BACKGROUND);
      }
    }
  }
}

FLASHMEM void CM5_frame_II() {
  uint16_t bit;

  for (int j = 32; j >= 0; j--) {
    bit = get_random_bit();
    if (bit == 0) {
      set_pixel(w, j, true);
    }
    else {
      set_pixel(w, j, false);
    }
  }

  // shifting logic
  for (int j = 0; j < 32; j++) {
    for (int i = 0; i < w + 1; i++) {
      bool pixel_val = get_pixel(i + 1, j);
      set_pixel(i, j, pixel_val);
    }
  }

  paintCM5_II(0, 2);
  delay(150);
  check_midi_devices();

}


#include <math.h>

// External declarations for global variables
extern bool remote_active;
extern void checkWebRemote();
// Assuming display is defined elsewhere with appropriate methods


#if defined RA_DISPLAY
uint8_t textcounter = 0;
#endif

#endif
