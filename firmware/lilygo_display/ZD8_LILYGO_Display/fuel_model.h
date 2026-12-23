#pragma once
#include "capture_protocol.h"
#include <math.h>
#include <stdint.h>

// Standalone fuel display model shared by host tests and upcoming gauge UIs.
// Prepares Fuel Flow Rate, Fuel Used, and Fuel Remaining with thermal volume
// compensation, slosh rejection, and NVS persistence hooks.
namespace zd8 {
namespace fuel {

struct Config {
  float tankCapacityL = 50.0f;
  float flowScaleUlPerSec = 1.0f;        // 0x241 B2..B3 u16 LE -> uL/s
  float flowSmoothTauS = 0.6f;           // 1st-order LPF time constant for display
  uint32_t maxFlowGapMs = 500;           // Skip integration across gaps > 500 ms
  uint16_t brimmedRawThreshold = 34;     // 0x393 raw <= 34 is top-stop pegged
  uint16_t sentinelRawMin = 1022;        // 1022/1023 are invalid sentinels
  float betaPerC = 0.00095f;             // Motor gasoline volumetric coeff (/C)
  float refTempC = 15.0f;                // Standard 15 C reference temperature
  float calmAccelMs2 = 1.5f;             // ~0.15 g limit for calm 0x393 trim
  float calmSpeedKmh = 5.0f;             // Max speed for stationary/calm trim
  float slopeLonMs2 = 0.45f;             // ~2.6 deg stationary pitch/grade
  float sloshSwingThresholdL = 12.0f;   // 5 s peak-to-peak swing threshold (major slosh)
  float highGSloshMs2 = 4.90f;           // ~0.50 g lateral/longitudinal trigger
  float highGSloshDevL = 8.0f;           // Instant deviation from remainingL under high G
  uint32_t sloshHoldMs = 3000;           // Hold slosh alert for 3 s
  float calmTrimMaxSwing5sL = 2.5f;      // Stability gate for calm 0x393 trim
  float refuelJumpL = 2.5f;              // Step increase threshold for refuel
  uint32_t engineOnRefuelHoldMs = 4000;  // Sustained stationary jump for refuel
  uint32_t startupSettleMaxMs = 5000;    // Max wait for startup calibration
  uint32_t startupMinSamples = 5;        // Calm samples before immediate lock
  uint32_t untrackedOdoTenthKm = 5;      // >= 0.5 km gap since last save
  uint32_t fallbackSaveIntervalMs = 600000; // Periodic save (10 min) if no parking brake
  float fallbackSaveDeltaL = 1.0f;       // Min fuel delta (1.0 L) for periodic save
};

struct SavedState {
  uint32_t magic = 0x5A443846u;  // "ZD8F"
  uint16_t version = 1;
  uint16_t valid = 0;
  float remainingL = 0.0f;
  float tripUsedL = 0.0f;
  float airC = 15.0f;
  uint8_t airCValid = 0;
  uint32_t lastOdoTenthKm = 0;
  uint8_t odoValid = 0;
  uint32_t saveCount = 0;
};

struct View {
  // Stat 1: Fuel Flow Rate
  float flowLh = 0.0f;
  float flowLhSmooth = 0.0f;
  bool dfcoCut = false;

  // Stat 2: Fuel Used
  float driveUsedL = 0.0f;
  float tripUsedL = 0.0f;

  // Stat 3: Fuel Remaining
  float remainingL = 0.0f;
  float remaining15CL = 0.0f;
  float sensorRawL = 0.0f;
  float sensorCalmL = 0.0f;
  bool remainingValid = false;
  bool toppedOff = false;

  // Startup calibration & thermal drift diagnostics
  bool startupCalibrated = false;
  float startupSensorL = 0.0f;
  float startupExpectedL = 0.0f;
  float startupPredictedTempCompL = 0.0f;
  float startupThermalShiftL = 0.0f;
  float startupDriftL = 0.0f;
  float startupDriftTempCompL = 0.0f;

  // Edge-case & health flags
  bool engineRunning = false;
  bool pushingCar = false;
  bool rollingIdle = false;
  bool sloshAlert = false;
  bool slopeAffected = false;
  bool refuelDetected = false;
  bool untrackedGap = false;
  bool airCValid = false;
  float airC = 15.0f;
  uint32_t saveCount = 0;
  float maxSloshSwing10sL = 0.0f;
};

class Model {
 public:
  explicit Model(const Config &cfg = Config{}) : cfg_(cfg) {}

  void begin(const SavedState &saved, bool allowPersist = true) {
    saved_ = saved;
    allowPersist_ = allowPersist;
    view_ = View{};
    if (saved_.magic == 0x5A443846u && saved_.version == 1 && saved_.valid != 0) {
      view_.tripUsedL = saved_.tripUsedL > 0.0f ? saved_.tripUsedL : 0.0f;
      view_.saveCount = saved_.saveCount;
      if (saved_.remainingL > 0.0f && saved_.remainingL <= cfg_.tankCapacityL) {
        view_.remainingL = saved_.remainingL;
        view_.remainingValid = true;
      }
      if (saved_.airCValid != 0) {
        view_.airC = saved_.airC;
        view_.airCValid = true;
      }
    } else {
      saved_.valid = 0;
    }

    lastFlowMs_ = 0;
    hasLastFlow_ = false;
    lastTickMs_ = 0;
    firstFuelMs_ = 0;
    hasFirstFuel_ = false;
    startupSumL_ = 0.0f;
    startupCount_ = 0;
    startupRawMin_ = 1023;
    rpm_ = 0.0f;
    speedKmh_ = 0.0f;
    latMs2_ = 0.0f;
    lonMs2_ = 0.0f;
    hasImu_ = false;
    hasSpeed_ = false;
    lastParkBrake_ = false;
    hasParkBrake_ = false;
    wasEngineRunning_ = false;
    savePending_ = false;
    lastSaveMs_ = 0;
    lastSavedDriveUsedL_ = 0.0f;
    odoTenthKm_ = 0;
    hasOdo_ = false;
    refuelHoldStartMs_ = 0;
    refuelHolding_ = false;
    stationaryFuelL_ = 0.0f;
    sloshHoldUntilMs_ = 0;
    for (uint32_t i = 0; i < kSloshBuckets; ++i) {
      sloshBuckets_[i].used = false;
      sloshBuckets_[i].bucketId = 0;
      sloshBuckets_[i].minL = 0.0f;
      sloshBuckets_[i].maxL = 0.0f;
    }
    update15CVolume();
  }

  void resetTrip() {
    view_.tripUsedL = 0.0f;
    if (allowPersist_) savePending_ = true;
  }

  bool consumeSaveRequest(SavedState &out) {
    if (!allowPersist_ || !savePending_) return false;
    savePending_ = false;
    ++view_.saveCount;
    out = snapshotState();
    lastSavedDriveUsedL_ = view_.driveUsedL;
    return true;
  }

  SavedState snapshotState() const {
    SavedState s;
    s.magic = 0x5A443846u;
    s.version = 1;
    s.valid = view_.remainingValid ? 1 : 0;
    s.remainingL = view_.remainingL;
    s.tripUsedL = view_.tripUsedL;
    s.airC = view_.airC;
    s.airCValid = view_.airCValid ? 1 : 0;
    s.lastOdoTenthKm = odoTenthKm_;
    s.odoValid = hasOdo_ ? 1 : 0;
    s.saveCount = view_.saveCount;
    return s;
  }

  const View &view() const { return view_; }

  void tick(uint32_t now_ms) {
    lastTickMs_ = now_ms;
    updateMotionFlags(now_ms);
    if (!view_.startupCalibrated && hasFirstFuel_ &&
        (now_ms - firstFuelMs_) >= cfg_.startupSettleMaxMs &&
        startupCount_ > 0) {
      finalizeStartup(now_ms);
    }
    if (view_.sloshAlert && now_ms >= sloshHoldUntilMs_) {
      view_.sloshAlert = false;
    }
    if (allowPersist_ && view_.remainingValid &&
        (view_.driveUsedL - lastSavedDriveUsedL_) >= cfg_.fallbackSaveDeltaL &&
        (now_ms - lastSaveMs_) >= cfg_.fallbackSaveIntervalMs) {
      requestSave(now_ms);
    }
  }

  void ingest(const Frame &f, uint32_t now_ms) {
    if (!valid_frame(f) || f.flags != 0 || f.dlc != 8) return;
    const uint8_t *b = f.data;
    switch (f.id) {
      case 0x040: {
        const uint32_t rawRpm =
            (uint32_t(b[2]) | (uint32_t(b[3]) << 8)) & 0x3FFFu;
        rpm_ = float(rawRpm);
        const bool running = rpm_ >= 300.0f;
        if (wasEngineRunning_ && !running && view_.driveUsedL > lastSavedDriveUsedL_) {
          requestSave(now_ms);
        }
        wasEngineRunning_ = running;
        view_.engineRunning = running;
        updateMotionFlags(now_ms);
        break;
      }
      case 0x139: {
        const uint32_t rawSpd =
            (uint32_t(b[2]) | (uint32_t(b[3]) << 8)) & 0x1FFFu;
        speedKmh_ = float(rawSpd) * 0.015694f * 3.6f;
        hasSpeed_ = true;
        updateMotionFlags(now_ms);
        if (!view_.startupCalibrated && startupCount_ > 0 &&
            speedKmh_ >= 3.0f) {
          finalizeStartup(now_ms);
        }
        break;
      }
      case 0x13B: {
        latMs2_ = float(signed8(b[6])) * 0.2f;
        lonMs2_ = float(signed8(b[7])) * -0.1f;
        hasImu_ = true;
        updateMotionFlags(now_ms);
        break;
      }
      case 0x241: {
        const uint16_t rawFlow =
            uint16_t(uint16_t(b[2]) | (uint16_t(b[3]) << 8));
        const float ulPerS = float(rawFlow) * cfg_.flowScaleUlPerSec;
        const float flowLh = ulPerS * 0.0036f;
        view_.flowLh = flowLh;

        if (hasLastFlow_ && now_ms >= lastFlowMs_) {
          const uint32_t dtMs = now_ms - lastFlowMs_;
          if (dtMs > 0 && dtMs <= cfg_.maxFlowGapMs) {
            const float dtS = float(dtMs) * 0.001f;
            const float alpha = dtS / (cfg_.flowSmoothTauS + dtS);
            view_.flowLhSmooth += alpha * (flowLh - view_.flowLhSmooth);

            if (view_.engineRunning) {
              const float usedL = ulPerS * dtS * 1e-6f;
              view_.driveUsedL += usedL;
              view_.tripUsedL += usedL;
              if (view_.remainingValid) {
                view_.remainingL -= usedL;
                if (view_.remainingL < 0.0f) view_.remainingL = 0.0f;
                update15CVolume();
              }
            }
          }
        } else {
          view_.flowLhSmooth = flowLh;
        }
        lastFlowMs_ = now_ms;
        hasLastFlow_ = true;
        updateMotionFlags(now_ms);
        break;
      }
      case 0x390: {
        view_.airC = float(b[4]) * 0.5f - 40.0f;
        view_.airCValid = true;
        update15CVolume();
        break;
      }
      case 0x393: {
        const uint16_t raw =
            uint16_t((uint16_t(b[4]) | (uint16_t(b[5]) << 8)) & 1023u);
        if (raw >= cfg_.sentinelRawMin) break;

        const float litres =
            cfg_.tankCapacityL * (1.0f - float(raw) / 1023.0f);
        view_.sensorRawL = litres;

        recordSloshSample(now_ms, litres);
        const float swing10s = computeSloshSwing10s(now_ms);
        if (swing10s > view_.maxSloshSwing10sL) {
          view_.maxSloshSwing10sL = swing10s;
        }
        const float swing5s = computeSloshSwingWindow(now_ms, 10u);
        const bool highG = hasImu_ && accelMagMs2() >= cfg_.highGSloshMs2;
        if (swing5s >= cfg_.sloshSwingThresholdL ||
            (highG && view_.remainingValid &&
             fabsf(litres - view_.remainingL) >= cfg_.highGSloshDevL)) {
          view_.sloshAlert = true;
          sloshHoldUntilMs_ = now_ms + cfg_.sloshHoldMs;
        }
        if (!view_.sloshAlert && (!view_.remainingValid || view_.remainingL >= 45.0f)) {
          view_.toppedOff = raw <= cfg_.brimmedRawThreshold;
        } else if (raw > cfg_.brimmedRawThreshold) {
          view_.toppedOff = false;
        }

        if (!hasFirstFuel_) {
          hasFirstFuel_ = true;
          firstFuelMs_ = now_ms;
        }

        const bool calm = isCalm();
        if (calm && !view_.sloshAlert && !view_.slopeAffected &&
            swing5s < cfg_.calmTrimMaxSwing5sL) {
          if (view_.sensorCalmL <= 0.0f) {
            view_.sensorCalmL = litres;
          } else {
            view_.sensorCalmL += 0.15f * (litres - view_.sensorCalmL);
          }
        }
        const bool stationaryLevel =
            (!hasSpeed_ || speedKmh_ < 1.0f) && !view_.slopeAffected;
        if (stationaryLevel) {
          if (stationaryFuelL_ <= 0.0f) {
            stationaryFuelL_ = litres;
          } else {
            stationaryFuelL_ += 0.25f * (litres - stationaryFuelL_);
          }
        } else {
          stationaryFuelL_ = 0.0f;
        }

        if (!view_.startupCalibrated) {
          if (calm || startupCount_ == 0) {
            startupSumL_ += litres;
            ++startupCount_;
            if (raw < startupRawMin_) startupRawMin_ = raw;
          }
          if ((calm && startupCount_ >= cfg_.startupMinSamples) ||
              (hasSpeed_ && speedKmh_ >= 3.0f && startupCount_ >= 1) ||
              (now_ms - firstFuelMs_) >= cfg_.startupSettleMaxMs) {
            finalizeStartup(now_ms);
          }
        } else {
          // Engine-on refuel check (stationary, level, sustained >= 4 s)
          if (view_.engineRunning && stationaryLevel &&
              view_.remainingValid &&
              (stationaryFuelL_ - view_.remainingL) >= cfg_.refuelJumpL) {
            if (!refuelHolding_) {
              refuelHolding_ = true;
              refuelHoldStartMs_ = now_ms;
            } else if ((now_ms - refuelHoldStartMs_) >= cfg_.engineOnRefuelHoldMs) {
              view_.refuelDetected = true;
              view_.sloshAlert = false;
              view_.remainingL = stationaryFuelL_;
              view_.sensorCalmL = stationaryFuelL_;
              update15CVolume();
              refuelHolding_ = false;
              requestSave(now_ms);
            }
          } else {
            refuelHolding_ = false;
          }

          // Slow calm-only trim when not brimmed and not sloshing
          if (calm && !view_.toppedOff && !view_.sloshAlert &&
              !view_.slopeAffected && swing5s < cfg_.calmTrimMaxSwing5sL &&
              view_.remainingValid && !refuelHolding_) {
            float delta = litres - view_.remainingL;
            const float maxStep = 0.0005f;  // <= 0.005 L/s at 10 Hz
            float step = delta * 0.002f;
            if (step > maxStep) step = maxStep;
            if (step < -maxStep) step = -maxStep;
            view_.remainingL += step;
            update15CVolume();
          }
        }
        break;
      }
      case 0x3A2: {
        const uint32_t odo = uint32_t(b[2]) | (uint32_t(b[3]) << 8) |
                             (uint32_t(b[4]) << 16);
        if (!hasOdo_) {
          hasOdo_ = true;
          odoTenthKm_ = odo;
          if (saved_.valid != 0 && saved_.odoValid != 0 &&
              odo >= saved_.lastOdoTenthKm &&
              (odo - saved_.lastOdoTenthKm) >= cfg_.untrackedOdoTenthKm) {
            view_.untrackedGap = true;
          }
        } else {
          odoTenthKm_ = odo;
        }
        break;
      }
      case 0x3AC: {
        const bool park = (b[6] & 32u) != 0;
        if (hasParkBrake_ && !lastParkBrake_ && park) {
          requestSave(now_ms);
        }
        lastParkBrake_ = park;
        hasParkBrake_ = true;
        break;
      }
      default:
        break;
    }
    tick(now_ms);
  }

 private:
  static constexpr uint32_t kSloshBuckets = 20;  // 20 x 500 ms = 10 s window

  struct SloshBucket {
    bool used = false;
    uint32_t bucketId = 0;
    float minL = 0.0f;
    float maxL = 0.0f;
  };

  Config cfg_;
  SavedState saved_{};
  bool allowPersist_ = true;
  View view_{};

  uint32_t lastFlowMs_ = 0;
  bool hasLastFlow_ = false;
  uint32_t lastTickMs_ = 0;
  uint32_t firstFuelMs_ = 0;
  bool hasFirstFuel_ = false;
  float startupSumL_ = 0.0f;
  uint32_t startupCount_ = 0;
  uint16_t startupRawMin_ = 1023;

  float rpm_ = 0.0f;
  float speedKmh_ = 0.0f;
  float latMs2_ = 0.0f;
  float lonMs2_ = 0.0f;
  bool hasImu_ = false;
  bool hasSpeed_ = false;

  bool lastParkBrake_ = false;
  bool hasParkBrake_ = false;
  bool wasEngineRunning_ = false;
  bool savePending_ = false;
  uint32_t lastSaveMs_ = 0;
  float lastSavedDriveUsedL_ = 0.0f;

  uint32_t odoTenthKm_ = 0;
  bool hasOdo_ = false;

  uint32_t refuelHoldStartMs_ = 0;
  bool refuelHolding_ = false;
  float stationaryFuelL_ = 0.0f;
  uint32_t sloshHoldUntilMs_ = 0;
  SloshBucket sloshBuckets_[kSloshBuckets]{};

  static int32_t signed8(uint8_t v) {
    return (v & 0x80u) ? int32_t(v) - 256 : int32_t(v);
  }

  float accelMagMs2() const {
    return sqrtf(latMs2_ * latMs2_ + lonMs2_ * lonMs2_);
  }

  bool isCalm() const {
    const bool spdOk = !hasSpeed_ || speedKmh_ <= cfg_.calmSpeedKmh;
    const bool imuOk = !hasImu_ || accelMagMs2() <= cfg_.calmAccelMs2;
    return spdOk && imuOk;
  }

  void updateMotionFlags(uint32_t /*now_ms*/) {
    const bool moving = hasSpeed_ && speedKmh_ >= 1.0f;
    view_.pushingCar = moving && !view_.engineRunning;
    view_.dfcoCut =
        view_.engineRunning && rpm_ > 1000.0f && speedKmh_ > 5.0f &&
        view_.flowLh <= 0.001f;
    view_.rollingIdle =
        moving && view_.engineRunning && view_.flowLh > 0.001f &&
        view_.flowLh < 2.0f;
    view_.slopeAffected =
        (!hasSpeed_ || speedKmh_ < 1.0f) && hasImu_ &&
        fabsf(lonMs2_) > cfg_.slopeLonMs2;
  }

  void update15CVolume() {
    if (!view_.remainingValid) {
      view_.remaining15CL = 0.0f;
      return;
    }
    const float t = view_.airCValid ? view_.airC : cfg_.refTempC;
    const float denom = 1.0f + cfg_.betaPerC * (t - cfg_.refTempC);
    view_.remaining15CL = denom > 0.5f ? (view_.remainingL / denom) : view_.remainingL;
  }

  void requestSave(uint32_t now_ms) {
    if (!allowPersist_ || !view_.remainingValid) return;
    savePending_ = true;
    lastSaveMs_ = now_ms;
  }

  void finalizeStartup(uint32_t /*now_ms*/) {
    if (startupCount_ == 0) return;
    const float avgL = startupSumL_ / float(startupCount_);
    view_.startupSensorL = avgL;
    view_.sensorCalmL = avgL;
    view_.startupCalibrated = true;

    if (saved_.valid != 0 && saved_.remainingL > 0.0f) {
      view_.startupExpectedL = saved_.remainingL;
      if (saved_.airCValid != 0 && view_.airCValid) {
        const float factor =
            1.0f + cfg_.betaPerC * (view_.airC - saved_.airC);
        view_.startupPredictedTempCompL = saved_.remainingL * factor;
      } else {
        view_.startupPredictedTempCompL = saved_.remainingL;
      }
      view_.startupThermalShiftL =
          view_.startupPredictedTempCompL - view_.startupExpectedL;
      view_.startupDriftL = avgL - view_.startupExpectedL;
      view_.startupDriftTempCompL = avgL - view_.startupPredictedTempCompL;

      const float compDelta = avgL - view_.startupPredictedTempCompL;
      if (compDelta >= cfg_.refuelJumpL && !view_.slopeAffected) {
        view_.refuelDetected = true;
        view_.remainingL = avgL;
      } else if (startupRawMin_ <= cfg_.brimmedRawThreshold &&
                 view_.startupPredictedTempCompL > avgL) {
        float brimmed = view_.startupPredictedTempCompL;
        if (brimmed > cfg_.tankCapacityL) brimmed = cfg_.tankCapacityL;
        view_.remainingL = brimmed;
      } else if (!view_.untrackedGap || view_.slopeAffected) {
        float kept = view_.startupPredictedTempCompL;
        if (kept < 0.0f) kept = 0.0f;
        if (kept > cfg_.tankCapacityL) kept = cfg_.tankCapacityL;
        view_.remainingL = kept;
      } else {
        view_.remainingL = avgL;
      }
    } else {
      view_.startupExpectedL = avgL;
      view_.startupPredictedTempCompL = avgL;
      view_.startupThermalShiftL = 0.0f;
      view_.startupDriftL = 0.0f;
      view_.startupDriftTempCompL = 0.0f;
      view_.remainingL = avgL;
    }

    // Subtract any fuel already burned during the brief startup settle window
    if (view_.driveUsedL > 0.0f) {
      view_.remainingL -= view_.driveUsedL;
      if (view_.remainingL < 0.0f) view_.remainingL = 0.0f;
    }
    view_.remainingValid = true;
    update15CVolume();
  }

  void recordSloshSample(uint32_t now_ms, float litres) {
    const uint32_t bId = now_ms / 500u;
    SloshBucket &b = sloshBuckets_[bId % kSloshBuckets];
    if (!b.used || b.bucketId != bId) {
      b.used = true;
      b.bucketId = bId;
      b.minL = litres;
      b.maxL = litres;
    } else {
      if (litres < b.minL) b.minL = litres;
      if (litres > b.maxL) b.maxL = litres;
    }
  }

  float computeSloshSwingWindow(uint32_t now_ms, uint32_t windowBuckets) const {
    const uint32_t curId = now_ms / 500u;
    bool any = false;
    float minV = 0.0f;
    float maxV = 0.0f;
    for (uint32_t i = 0; i < kSloshBuckets; ++i) {
      const SloshBucket &b = sloshBuckets_[i];
      if (!b.used || b.bucketId > curId || (curId - b.bucketId) >= windowBuckets) {
        continue;
      }
      if (!any) {
        minV = b.minL;
        maxV = b.maxL;
        any = true;
      } else {
        if (b.minL < minV) minV = b.minL;
        if (b.maxL > maxV) maxV = b.maxL;
      }
    }
    return any ? (maxV - minV) : 0.0f;
  }

  float computeSloshSwing10s(uint32_t now_ms) const {
    return computeSloshSwingWindow(now_ms, kSloshBuckets);
  }
};

}  // namespace fuel
}  // namespace zd8
