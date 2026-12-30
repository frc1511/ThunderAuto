#pragma once

#include <ThunderLibCore/Auto/ThunderAutoMode.hpp>
#include <ThunderLibCore/Auto/ThunderAutoProject.hpp>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

using namespace thunder::core;

/**
 * Something that's wrong with a step of an auto mode.
 */
struct AutoModeProblem {
  enum class Type {
    // No action, trajectory, or condition has been selected for the step.
    NOTHING_SELECTED,

    // The trajectory doesn't start where a previous trajectory ends.
    NOT_CONTINUOUS,
  };

  Type type;
  ThunderAutoModeStepPath stepPath;
  ThunderAutoModeStepType stepType;

  // Name of whatever the step runs.
  std::string itemName;

  // For NOT_CONTINUOUS only: the trajectory that runs before this one, where it ends, and where this one
  // starts.
  std::string previousTrajectoryName;
  wpi::math::Pose2d previousEndPose;
  wpi::math::Pose2d startPose;

  /**
   * Whether this keeps the robot from running the auto mode.
   */
  bool isAutoModeBlocked() const noexcept;

  /**
   * Get an explanation of what's wrong.
   */
  std::string message() const;
};

/**
 * Find everything that's wrong with an auto mode, in the order of its steps.
 *
 * Trajectories are compared with every trajectory that might run right before them, which can be more than
 * one after a branch.
 */
std::vector<AutoModeProblem> FindAutoModeProblems(
    const ThunderAutoMode& autoMode,
    const std::map<std::string, ThunderAutoTrajectorySkeleton>& trajectories);

/**
 * Get the paths of the steps inside of a step that have problems, without duplicates. If no step is
 * specified, this includes all steps.
 */
std::vector<ThunderAutoModeStepPath> GetStepsWithProblemsInside(
    std::span<const AutoModeProblem> problems,
    const std::optional<ThunderAutoModeStepPath>& stepPath);

/**
 * A way to fix a trajectory that doesn't start where the previous one ends.
 */
enum class AutoModeProblemFix {
  // Move the start of the trajectory to the end of the previous one.
  MOVE_START,

  // Move the end of the previous trajectory to the start of this one.
  MOVE_PREVIOUS_END,
};

struct AutoModeProblemFixResult {
  ThunderAutoProjectState state;

  // Whether the point that has to be moved is locked. The fix shouldn't be used in that case.
  bool isPointLocked = false;

  // Other trajectories that were changed, because they are linked.
  std::vector<std::string> otherChangedTrajectories;

  // Other auto modes that have more problems than before.
  std::vector<std::string> autoModesWithNewProblems;
};

/**
 * Try to fix a problem in the current auto mode.
 *
 * @return the result, or std::nullopt if this can't be fixed that way without causing another problem in the
 * same auto mode.
 */
std::optional<AutoModeProblemFixResult> TryFixAutoModeProblem(const ThunderAutoProjectState& state,
                                                              const AutoModeProblem& problem,
                                                              AutoModeProblemFix fix);
