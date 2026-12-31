// tilt_input.h - turns the QMI8658 readings into steering, throttle and brake (hardware independent).
//
//   The board is the steering wheel, held like a wheel with the screen facing you:
//     roll the board (turn it clockwise / counter-clockwise)  -> steer right / left
//     top edge tilted away from you, towards flat            -> accelerate (flat = full throttle)
//     top edge raised, board vertical                        -> brake      (vertical = full brake)
//
//   Roll is measured by blending the gyroscope (smooth, works even when the board is flat, where gravity
//   cannot show the roll) with the accelerometer (drift-free, works whenever the board is tilted up).
#pragma once
#include <math.h>

#define STEER_FULL_DEG   35.0f   // wheel angle for full steering lock
#define STEER_DEAD_DEG    2.5f   // small dead zone around "straight"
#define THR_FULL_DEG     10.0f   // tilt from flat at or below which the throttle is full
#define THR_ZERO_DEG     50.0f   // tilt from flat at which the throttle is zero
#define BRAKE_START_DEG  62.0f   // brake starts here ...
#define BRAKE_FULL_DEG   88.0f   // ... and is full at (almost) vertical
#define GYRO_SIGN_START   1.0f   // +1: positive gyro Z = clockwise seen from the front (detected automatically anyway)

struct Tilt {
  float zs = -1.0f;              // sign of the sensor's Z reading while flat and screen up
  float theta = 0, th0 = 0;      // estimated roll (rad, clockwise positive) and the "straight" reference
  float bias = 0;                // gyro Z bias (rad/s, sensor units)
  float sgn = GYRO_SIGN_START;   // gyro sign (auto-detected)
  float sgnAcc = 0;
  float prevAcc = 0; bool havePrev = false;
  float alphaDeg = 90, w = 0;    // signed tilt from flat (deg) and the accelerometer's weight in the blend

  static float wrap(float a) { while (a > 3.14159265f) a -= 6.2831853f; while (a < -3.14159265f) a += 6.2831853f; return a; }
  static float smooth(float t) { t = t < 0 ? 0 : (t > 1 ? 1 : t); return t * t * (3 - 2 * t); }

  // flat readings taken while holding the board still and level, screen up
  void calibrate(float az, float gzDpsAvg, float ax, float ay) {
    zs = az >= 0 ? 1.0f : -1.0f;
    bias = gzDpsAvg * 0.01745329f;
    th0 = 0; w = 0; havePrev = false; sgnAcc = 0;
    float s = sqrtf(ax * ax + ay * ay);
    theta = (s > 0.4f) ? atan2f(-ax, -ay) : 0.0f;
  }
  void recentre() { th0 = theta; }

  // ax,ay,az in g; gz in degrees/second
  void update(float dt, float ax, float ay, float az, float gzDps) {
    float s = sqrtf(ax * ax + ay * ay);                       // in-plane gravity = sin(tilt from flat)
    float un = zs * az;                                       // component along the screen normal
    float phi = atan2f(s, un);                                // tilt of the screen from flat (0..pi)
    alphaDeg = phi * 57.2957795f * ((-ay) >= 0 ? 1.0f : -1.0f);
    float gzr = gzDps * 0.01745329f;
    float norm = sqrtf(ax * ax + ay * ay + az * az);
    w = smooth((s - 0.05f) / 0.15f);
    if (fabsf(norm - 1.0f) > 0.22f) w = 0;                    // the board is being shaken, do not trust gravity now
    float thAcc = atan2f(-ax, -ay);

    float rate = sgn * (gzr - bias);
    float err = 0;
    if (w > 0) err = wrap(thAcc - theta);
    theta += (rate + 2.5f * w * err) * dt;
    if (w > 0) {
      bias -= sgn * 0.15f * w * err * dt;
      if (bias > 0.12f) bias = 0.12f; if (bias < -0.12f) bias = -0.12f;
    }
    theta = wrap(theta);

    // gyro sign detection: while the board is clearly tilted, accel and gyro rotations must agree
    if (w > 0.8f) {
      if (havePrev) {
        float dA = wrap(thAcc - prevAcc);
        if (fabsf(dA) < 0.5f) {
          sgnAcc += dA * (gzr - bias) * dt;
          if (sgnAcc > 1.0f) sgnAcc = 1.0f; if (sgnAcc < -1.0f) sgnAcc = -1.0f;
          if (sgnAcc > 0.035f && sgn < 0) { sgn = 1.0f; theta = thAcc; }
          if (sgnAcc < -0.035f && sgn > 0) { sgn = -1.0f; theta = thAcc; }
        }
      }
      prevAcc = thAcc; havePrev = true;
    } else havePrev = false;
  }

  float steer() const {
    float d = wrap(theta - th0) * 57.2957795f;
    float a = fabsf(d); if (a < STEER_DEAD_DEG) return 0;
    a = (a - STEER_DEAD_DEG) / (STEER_FULL_DEG - STEER_DEAD_DEG); if (a > 1) a = 1;
    a = a * (0.55f + 0.45f * a);                              // a little finer around straight
    return d < 0 ? -a : a;
  }
  float throttle() const { float t = (THR_ZERO_DEG - alphaDeg) / (THR_ZERO_DEG - THR_FULL_DEG); return t < 0 ? 0 : (t > 1 ? 1 : t); }
  float brake() const { float b = (alphaDeg - BRAKE_START_DEG) / (BRAKE_FULL_DEG - BRAKE_START_DEG); return b < 0 ? 0 : (b > 1 ? 1 : b); }
};
