// The computer driver's functions and the drivetrain (docs/behaviour/simstate.md 8.9).
#include <cstddef>
#include <optional>

#include "sim/aim_stage.h"
#include "sim/approach_stage.h"
#include "sim/avoid_stage.h"
#include "sim/catch_up_stage.h"
#include "sim/chase_stage.h"
#include "sim/close_rival.h"
#include "sim/gap_stage.h"
#include "sim/bound_support.h"
#include "sim/bound_tree.h"
#include "sim/driver_input_stage.h"
#include "sim/drivetrain_stage.h"
#include "sim/lane_plan_stage.h"
#include "sim/look_ahead_stage.h"
#include "sim/pulse_stage.h"
#include "sim/pulse_target_stage.h"
#include "sim/race.h"
#include "sim/race_mode_rules.h"
#include "sim/race_roles.h"
#include "sim/rev_band_stage.h"

namespace kamata::sim {

using bound::fail;

void BoundTree::lanePlanning(std::uint32_t car) { stepCarLanePlan(carAt(car), data_.constants.lanePlan, world(), bound::LanePlanners{*this, car}); }

void BoundTree::pulse(std::uint32_t car) { stepCarPulse(carAt(car), data_.constants.timeStep); }

void BoundTree::lookAhead(std::uint32_t car) {
  const LookAheadGlobals course{state_.race.reverse != 0, course_.count()};
  if (course.nodeCount == 0) fail("lookAhead", "the course has no nodes");
  stepCarLookAhead(
      carAt(car), course, data_.constants.timeStep, [this](std::int32_t node) { return course_.laneStep(node); },
      [this](std::int32_t node) { return course_.segmentRecord(node); });
}

void BoundTree::driverInput(std::uint32_t car) {
  const bool done = stepCarDriverInput(
      carAt(car), bodyAt(car), data_.constants.driverInput, world(), [this](std::uint32_t ref) { return specAt(ref).lookAhead; }, [this](std::int32_t node) { return course_.segmentRecord(node).length; },
      [this](std::int32_t node) { return course_.segmentRecord(node).angle; });
  if (!done) fail("driverInput", "the course has no nodes");
}

void BoundTree::clutchLoad(std::uint32_t car) {
  Car& c = carAt(car);
  const GearTableRead read = stepCarDrivetrain(c, bodyAt(car), engineAt(bodyAt(car).engineData), data_.constants.drivetrain, world(), [this](std::uint32_t ref) {
    const CarSpec& spec = specAt(ref);
    return LaunchTuning{spec.aiFactor, spec.launchShare};
  });
  if (read == GearTableRead::GearOutsideTables) fail("clutchLoad", "a gear is not one of the engine data's gears");
  if (data_.rivalPace != 1.0f && bodyAt(car).playerFlag != 0 && c.sideForce.z > 0.0f) c.sideForce.z *= data_.rivalPace;
  const bool pulls = bodyAt(car).playerFlag != 0 && c.brakeRamp <= 0.0f && c.sideForce.z > 0.0f;
  if (const std::optional<float> drive = pulls ? roleDrive(car) : std::nullopt) {
    c.sideForce.z *= *drive;
    return;
  }
  if (pulls && data_.roles.field) c.sideForce.z *= fieldForce(car);
  const std::uint32_t player = state_.race.playerList[0];
  if (data_.closeRivals > 0.0f && player != 0 && bodyAt(car).playerFlag != 0 && c.brakeRamp <= 0.0f && c.sideForce.z > 0.0f) {
    const Car& other = carAt(player);
    c.sideForce.z *= 1.0f + data_.closeRivals * closeRivalShare(c.carPosition, other.carPosition, other.velocity);
  }
}

// RR2 project: the car of a part of the race (race_roles.h); 0: nobody has it.
std::uint32_t BoundTree::roleCar(std::int32_t computer) const {
  const Race& race = state_.race;
  return computer < 0 || computer >= race.computerCount || race.playerList[0] == 0 ? 0u : race.computerList[static_cast<std::size_t>(computer)];
}

// The hunter a car is; none for the other cars.
std::optional<std::size_t> BoundTree::hunterOf(std::uint32_t car) const {
  for (std::size_t k = 0; k < kMostHunters; ++k)
    if (car != 0 && car == roleCar(data_.roles.hunters[k].car)) return k;
  return std::nullopt;
}

// `other` as `car` sees it, along the course.
Chase BoundTree::chaseOf(std::uint32_t car, std::uint32_t other) {
  const Car &own = carAt(car), &ahead = carAt(other);
  return {static_cast<float>(static_cast<std::int32_t>(ahead.trackKey - own.trackKey)) / kTrackKeysPerMetre, own.speed - ahead.speed};
}

float BoundTree::roadOf(std::uint32_t car) { return static_cast<float>(static_cast<std::int32_t>(carAt(car).trackKey)) / kTrackKeysPerMetre; }

// The number of a computer car in the race's order; -1: it is none.
std::int32_t BoundTree::fighterOf(std::uint32_t car) const {
  const Race& race = state_.race;
  for (std::int32_t k = 0; k < race.computerCount; ++k)
    if (race.computerList[static_cast<std::size_t>(k)] == car) return k;
  return -1;
}

// The car a driver of the field has a rivalry with; 0: none.
std::uint32_t BoundTree::feudOf(std::uint32_t car) const {
  const std::int32_t own = fighterOf(car);
  return own < 0 || own >= static_cast<std::int32_t>(kMostFighters) ? 0u : roleCar(data_.roles.feuds[static_cast<std::size_t>(own)]);
}

// Whether a driver goes for the pass on `other` on this stretch: the one on the better form does.
bool BoundTree::outforms(std::uint32_t car, std::uint32_t other) {
  const std::uint32_t seed = state_.words.savedSeed;
  return formOf(car, roadOf(car), seed) > formOf(other, roadOf(car), seed);
}

// The computer car right ahead, in the way or near it, for a driver of the field; 0: none.
std::uint32_t BoundTree::carInFront(std::uint32_t car) {
  const Car& c = carAt(car);
  const std::uint32_t other = c.carsAhead[0];
  return !data_.roles.field || other == 0 || bodyAt(other).playerFlag == 0 || static_cast<float>(c.aheadGaps[0]) / kTrackKeysPerMetre > kPassReach ? 0u : other;
}

// What the engine of a car that fights is times; none for the cars that drive as the game's.
std::optional<float> BoundTree::roleDrive(std::uint32_t car) {
  const RaceRoles& roles = data_.roles;
  const std::uint32_t player = state_.race.playerList[0], mate = roleCar(roles.mate);
  if (car != 0 && car == mate) return mateDrive(chaseOf(car, player), roles.skill);
  if (const std::optional<std::size_t> hunter = hunterOf(car)) {
    float grit = roles.hunters[*hunter].grit;
    if (mate != 0 && mateHolds(chaseOf(car, mate).behind)) grit = heldGrit(grit, roles.skill);
    return hunterDrive(chaseOf(car, player), roadOf(car), grit, *hunter == 0);
  }
  return std::nullopt;
}

// The same for a driver of the field.
float BoundTree::fieldForce(std::uint32_t car) {
  const std::uint32_t front = carInFront(car), feud = feudOf(car);
  const bool passes = front != 0 && outforms(car, front);
  float force = fieldDrive(formOf(car, roadOf(car), state_.words.savedSeed), passes);
  const std::int32_t own = fighterOf(car), extras = data_.roles.extras;
  const bool extra = own < extras;
  force *= 1.0f + kSpread * (extra ? spreadOf(own, extras) : spreadOf(own - extras, state_.race.computerCount - extras));
  if (extra && data_.roles.extrasPull) force *= 1.0f + kExtraForce;
  if (feud != 0) force *= feudDrive(chaseOf(car, feud), outforms(car, feud));
  // The two cars ahead: the lists hold the nearest seven.
  const Car& c = carAt(car);
  constexpr float kTogether = 35.0f;
  const std::uint32_t first = c.carsAhead[0], second = c.carsAhead[1];
  if (!passes && first != 0 && second != 0 && first != state_.race.playerList[0] && static_cast<float>(c.aheadGaps[1] - c.aheadGaps[0]) / kTrackKeysPerMetre < kTogether &&
      static_cast<float>(c.aheadGaps[0]) / kTrackKeysPerMetre < kRoomReach)
    force = std::min(force, roomDrive(chaseOf(car, first)));
  return force;
}

// The mate leaves the line to the player behind it, and goes where a hunter behind it is; else it looks for a way past the car ahead. It never closes the door on the player as the others do.
void BoundTree::mateLine(std::uint32_t car) {
  Car& c = carAt(car);
  if (c.pulsePlanned != 0 || c.pulseBlocked != 0) return;
  const std::uint32_t player = state_.race.playerList[0], follower = c.carsBehind[0];
  if (const float behind = chaseOf(player, car).behind; behind > 0.0f && behind < kMateYieldReach) {
    c.pulseSecondTarget = yieldAim(carAt(player).lateral);
  } else if (hunterOf(follower) && mateHolds(chaseOf(follower, car).behind)) {
    c.pulseSecondTarget = carAt(follower).laneFraction;
  } else {
    pullOut(car);
    return;
  }
  setUpPulse(car, 1);
}

// A driver of the field that goes for a pass pulls out behind the other car, on a piece of road with no corner to brake for.
void BoundTree::pullOut(std::uint32_t car) {
  Car& c = carAt(car);
  constexpr float kStraight = 0.6f, kSameLine = 2.8f;   // the share of the corner speed's limit; metres across the road
  if (bodyAt(car).playerFlag == 0 || c.pulsePlanned != 0 || c.pulseBlocked != 0 || !(c.scaledTurn < c.negativeScale * kStraight)) return;
  const std::uint32_t other = carInFront(car);
  const bool passes = other != 0 && (car == roleCar(data_.roles.mate) || outforms(car, other));
  if (!passes || static_cast<float>(c.aheadGaps[0]) / kTrackKeysPerMetre > kPassAside) return;
  const float line = carAt(other).lateral, apart = c.lateral - line;
  if (apart > kSameLine || apart < -kSameLine) {
    c.pulseSecondTarget = c.laneFraction;   // it is beside the other car's line: it stays there
  } else {
    const float aim = passAim(line, c.roomLower, c.roomUpper);
    if (aim == line) return;
    const NodeRoom room = course_.nodeRoom(static_cast<std::int32_t>(c.node));
    c.pulseSecondTarget = nodeFraction(aim, room.negative, room.positive);
  }
  setUpPulse(car, 1);
}

void BoundTree::followAim(std::uint32_t car) {
  if (!stepCarFollowAim(carAt(car), data_.constants.follow, world(), bound::AimCourseView(course_), table())) fail("followAim", "the course has no nodes");
}

void BoundTree::revBand(std::uint32_t car) {
  stepCarRevBand(carAt(car), bodyAt(car), world(), [this](std::uint32_t ref) {
    const EngineData& engine = engineAt(ref);
    return EngineBand{engine.redline, downshiftRevs(engine)};
  });
}

void BoundTree::avoidance(std::uint32_t car) {
  stepCarAvoid(
      carAt(car), bodyAt(car), data_.constants.avoid, data_.constants.timeStep, [this](std::int32_t node) { return course_.laneEntry(node); },
      [this](std::int32_t node) { return course_.nodeRoom(node); },
      [this](std::uint32_t other) {
        const Car& c = carAt(other);
        const CarBody& b = bodyAt(other);
        return NeighbourCar{b.footprint[0].z, b.footprint[2].z, c.lateral};
      });
}

void BoundTree::approachingCars(std::uint32_t car) {
  const ApproachOutcome outcome = stepCarApproach(carAt(car), bodyAt(car), data_.constants.approach, world(), [this](std::uint32_t listed) {
    const Car& c = carAt(listed);
    const CarBody& b = bodyAt(listed);
    return ListedCarView{{b.footprint[0].z, b.footprint[2].z}, c.carPosition, c.positionBefore, b.playerFlag != 0, c.lateral};
  });
  if (outcome == ApproachOutcome::Trapped) fail("approachingCars", "more than two soonest values are kept");
}

std::optional<float> BoundTree::gapPlanner(std::uint32_t car) {
  Car& c = carAt(car);
  if (c.carsInWay > kMaxCarsInWay) fail("gapPlanner", "more cars in the way than the car keeps");
  return pickCarGap(c, [this](std::int32_t node) { return course_.laneCenter(node); }, [this](std::int32_t node) { return course_.nodeRoom(node); });
}

void BoundTree::setUpPulse(std::uint32_t car, std::int32_t kind) {
  setUpCarPulse(carAt(car), kind, data_.constants.timeStep, [this](std::int32_t node) { return course_.laneEntry(node); });
}

void BoundTree::chase(std::uint32_t car) {
  if (car != 0 && car == roleCar(data_.roles.mate)) {
    mateLine(car);
    return;
  }
  if (data_.roles.field) pullOut(car);
  const World now = world();
  stepCarChase(
      carAt(car), bodyAt(car), data_.constants.chase, now, [this](std::int32_t node) { return course_.laneEntry(node); },
      [this, &now](std::uint32_t other) {
        // A race without a player has no leader and the original reads the low memory for it. Where the chase uses what it reads (the race modes it runs in) that is
        // a refusal; elsewhere the value is not used and zeros stand for it (ours, docs/behaviour/simstate.md 9.7).
        if (other == 0) {
          if (chaseRunsInRaceMode(now.raceMode)) fail("chase", "the race has no leader in a mode that uses it");
          return LeaderCar{};
        }
        const Car& c = carAt(other);
        return LeaderCar{c.lateral, c.laneFraction};
      });
}

void BoundTree::catchUp(std::uint32_t car) {
  const CatchUpGlobals race{raceModeOf(state_.race), state_.race.playerList[0], state_.race.lapThreshold};
  stepCarCatchUp(
      carAt(car), bodyAt(car), race, [this](std::uint32_t other) {
        if (other == 0) fail("catchUp", "the race has no leader in a mode that asks for its score");
        return static_cast<std::int32_t>(carAt(other).trackKey);
      },
      [this](std::uint32_t player, bool flagged) {
        if (player >= state_.status.size()) fail("catchUp", "the car's player is beyond the status table");
        state_.status[player].catchUp = flagged ? 1 : 0;
      });
}

void BoundTree::pulseTarget(std::uint32_t car) {
  Car& c = carAt(car);
  bound::withFirstRandom(state_, data_, car, c, [&](CarParticles& particles, RandomStream& random) {
    stepCarPulseTarget(c, bodyAt(car), random, data_.constants.pulseTarget, particles, [&](int kind) {
      setUpCarPulse(c, kind, data_.constants.timeStep, [this](std::int32_t node) { return course_.laneEntry(node); });
    });
  });
}

}  // namespace kamata::sim
