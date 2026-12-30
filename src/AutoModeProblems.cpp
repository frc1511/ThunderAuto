#include <ThunderAuto/AutoModeProblems.hpp>

#include <ThunderAuto/Error.hpp>
#include <ThunderAuto/Popups/AddAutoModeStepPopup.hpp>
#include <ThunderLibCore/Math.hpp>
#include <spdlog/fmt/fmt.h>
#include <algorithm>
#include <cmath>

bool AutoModeProblem::isAutoModeBlocked() const noexcept {
  return type == Type::NOT_CONTINUOUS || stepType == ThunderAutoModeStepType::TRAJECTORY;
}

std::string AutoModeProblem::message() const {
  if (type == Type::NOTHING_SELECTED) {
    switch (stepType) {
      using enum ThunderAutoModeStepType;
      case ACTION:
        return "No action is selected.";
      case TRAJECTORY:
        return "No trajectory is selected.";
      default:
        return "The condition doesn't have a name.";
    }
  }

  if (itemName == previousTrajectoryName) {
    return "Runs twice in a row, but doesn't end where it starts.";
  }

  const double distance = previousEndPose.Translation().Distance(startPose.Translation()).value();
  const double angle = std::abs((startPose.Rotation() - previousEndPose.Rotation()).Degrees().value());

  // These are the same tolerances that are used to find problems.
  const bool isMoved =
      !Pose2dEquals(wpi::math::Pose2d(startPose.Translation(), previousEndPose.Rotation()), previousEndPose);
  const bool isRotated =
      !Pose2dEquals(wpi::math::Pose2d(previousEndPose.Translation(), startPose.Rotation()), previousEndPose);

  if (isMoved && isRotated) {
    return fmt::format("Starts {:.2f} m away from where \"{}\" ends, and rotated by {:.3g}°.", distance,
                       previousTrajectoryName, angle);
  }
  if (isMoved) {
    return fmt::format("Starts {:.2f} m away from where \"{}\" ends.", distance, previousTrajectoryName);
  }
  return fmt::format("Starts where \"{}\" ends, but rotated by {:.3g}°.", previousTrajectoryName, angle);
}

namespace {

struct TrajectoryEnd {
  std::string trajectoryName;
  wpi::math::Pose2d pose;
};

class AutoModeProblemFinder {
  const std::map<std::string, ThunderAutoTrajectorySkeleton>& m_trajectories;

 public:
  std::vector<AutoModeProblem> problems;

  explicit AutoModeProblemFinder(const std::map<std::string, ThunderAutoTrajectorySkeleton>& trajectories)
      : m_trajectories(trajectories) {}

  /**
   * Check a sequence of steps.
   *
   * @param ends Everywhere that the robot might be before the first step. Empty if that's unknown, which is
   * the case until a trajectory runs.
   *
   * @return everywhere that the robot might be after the last step.
   */
  std::vector<TrajectoryEnd> checkSteps(const ThunderAutoModeStepDirectoryPath& directoryPath,
                                        const ThunderAutoMode::StepDirectory& steps,
                                        std::vector<TrajectoryEnd> ends) {
    ThunderAutoModeStepPath stepPath(directoryPath, 0);
    for (const auto& step : steps) {
      ends = checkStep(stepPath, *step, std::move(ends));
      stepPath.setStepIndex(stepPath.stepIndex() + 1);
    }
    return ends;
  }

 private:
  std::vector<TrajectoryEnd> checkStep(const ThunderAutoModeStepPath& stepPath,
                                       const ThunderAutoModeStep& step,
                                       std::vector<TrajectoryEnd> ends) {
    const std::string& itemName = GetAutoModeStepItemName(step);
    if (itemName.empty()) {
      problems.push_back({.type = AutoModeProblem::Type::NOTHING_SELECTED,
                          .stepPath = stepPath,
                          .stepType = step.type(),
                          .itemName = itemName});
    }

    std::vector<TrajectoryEnd> newEnds;
    auto checkBranch = [&](const ThunderAutoModeStepDirectoryPath& path,
                           const ThunderAutoMode::StepDirectory& steps) {
      for (TrajectoryEnd& end : checkSteps(path, steps, ends)) {
        addEnd(newEnds, std::move(end));
      }
    };

    switch (step.type()) {
      using enum ThunderAutoModeStepType;
      case ACTION:
        return ends;
      case TRAJECTORY:
        return checkTrajectory(stepPath, itemName, ends);
      case BRANCH_BOOL: {
        const auto& branchStep = static_cast<const ThunderAutoModeBoolBranchStep&>(step);
        checkBranch(stepPath.boolBranch(true), branchStep.trueBranch);
        checkBranch(stepPath.boolBranch(false), branchStep.elseBranch);
        return newEnds;
      }
      case BRANCH_SWITCH: {
        const auto& branchStep = static_cast<const ThunderAutoModeSwitchBranchStep&>(step);
        for (const auto& [caseValue, caseBranch] : branchStep.caseBranches) {
          checkBranch(stepPath.switchBranchCase(caseValue), caseBranch);
        }
        checkBranch(stepPath.switchBranchDefault(), branchStep.defaultBranch);
        return newEnds;
      }
      default:
        ThunderAutoUnreachable("Invalid auto mode step type");
    }
  }

  std::vector<TrajectoryEnd> checkTrajectory(const ThunderAutoModeStepPath& stepPath,
                                             const std::string& trajectoryName,
                                             const std::vector<TrajectoryEnd>& previousEnds) {
    const auto trajectoryIt = m_trajectories.find(trajectoryName);
    if (trajectoryIt == m_trajectories.end()) {
      // The robot could end up anywhere, so there's nothing to compare the next trajectory with.
      return {};
    }

    const ThunderAutoTrajectoryBehavior behavior = trajectoryIt->second.getBehavior();

    for (const TrajectoryEnd& previousEnd : previousEnds) {
      if (!Pose2dEquals(previousEnd.pose, behavior.startPose)) {
        problems.push_back({.type = AutoModeProblem::Type::NOT_CONTINUOUS,
                            .stepPath = stepPath,
                            .stepType = ThunderAutoModeStepType::TRAJECTORY,
                            .itemName = trajectoryName,
                            .previousTrajectoryName = previousEnd.trajectoryName,
                            .previousEndPose = previousEnd.pose,
                            .startPose = behavior.startPose});
      }
    }
    return {{trajectoryName, behavior.endPose}};
  }

  static void addEnd(std::vector<TrajectoryEnd>& ends, TrajectoryEnd end) {
    // The same trajectory can be used in multiple branches.
    if (std::ranges::find(ends, end.trajectoryName, &TrajectoryEnd::trajectoryName) == ends.end()) {
      ends.push_back(std::move(end));
    }
  }
};

}  // namespace

std::vector<AutoModeProblem> FindAutoModeProblems(
    const ThunderAutoMode& autoMode,
    const std::map<std::string, ThunderAutoTrajectorySkeleton>& trajectories) {
  AutoModeProblemFinder finder(trajectories);
  finder.checkSteps(ThunderAutoModeStepDirectoryPath(), autoMode.steps, {});
  return std::move(finder.problems);
}

std::vector<ThunderAutoModeStepPath> GetStepsWithProblemsInside(
    std::span<const AutoModeProblem> problems,
    const std::optional<ThunderAutoModeStepPath>& stepPath) {
  std::vector<ThunderAutoModeStepPath> stepPaths;
  for (const AutoModeProblem& problem : problems) {
    const bool isInside = !stepPath || problem.stepPath.hasParentPath(*stepPath);
    if (isInside && std::ranges::find(stepPaths, problem.stepPath) == stepPaths.end()) {
      stepPaths.push_back(problem.stepPath);
    }
  }
  return stepPaths;
}

/**
 * Move the start or end of a trajectory, and everything that's linked to it.
 */
static void MoveTrajectoryEnd(ThunderAutoProjectState& state,
                              const std::string& trajectoryName,
                              bool isStart,
                              const wpi::math::Pose2d& pose) {
  ThunderAutoTrajectorySkeleton& skeleton = state.trajectories.at(trajectoryName);
  const Point2d position(pose.X(), pose.Y());
  if (isStart) {
    skeleton.front().setPosition(position);
    skeleton.setStartRotation(pose.Rotation());
  } else {
    skeleton.back().setPosition(position);
    skeleton.setEndRotation(pose.Rotation());
  }

  // Linked points are updated from the selected point, so select it for a moment.
  const ThunderAutoEditorState editorState = state.editorState;

  state.editorState.view = ThunderAutoEditorState::View::TRAJECTORY;
  ThunderAutoTrajectoryEditorState& trajectoryEditorState = state.editorState.trajectoryEditorState;
  trajectoryEditorState.currentTrajectoryName = trajectoryName;
  trajectoryEditorState.trajectorySelection = ThunderAutoTrajectoryEditorState::TrajectorySelection::WAYPOINT;
  trajectoryEditorState.selectionIndex = isStart ? 0 : skeleton.numPoints() - 1;

  state.trajectoryUpdateAllLinkedWaypointPositionsFromSelectedWaypoint();
  state.trajectoryUpdateAllLinkedTrajectoryEndBehaviorsFromCurrentTrajectoryEndBehavior(isStart, !isStart);

  state.editorState = editorState;
}

std::optional<AutoModeProblemFixResult> TryFixAutoModeProblem(const ThunderAutoProjectState& state,
                                                              const AutoModeProblem& problem,
                                                              AutoModeProblemFix fix) {
  // The start could be moved to the end of the same trajectory, but that's never what anyone wants.
  if (problem.type != AutoModeProblem::Type::NOT_CONTINUOUS ||
      problem.itemName == problem.previousTrajectoryName) {
    return std::nullopt;
  }

  const bool isStart = (fix == AutoModeProblemFix::MOVE_START);
  const std::string& trajectoryName = isStart ? problem.itemName : problem.previousTrajectoryName;
  const ThunderAutoTrajectorySkeleton& skeleton = state.trajectories.at(trajectoryName);

  AutoModeProblemFixResult result{.state = state};
  result.isPointLocked = (isStart ? skeleton.front() : skeleton.back()).isEditorLocked();
  MoveTrajectoryEnd(result.state, trajectoryName, isStart,
                    isStart ? problem.previousEndPose : problem.startPose);

  auto countProblems = [](const ThunderAutoProjectState& state, const std::string& autoModeName) {
    return FindAutoModeProblems(state.autoModes.at(autoModeName), state.trajectories).size();
  };

  const std::string& currentAutoModeName = state.editorState.autoModeEditorState.currentAutoModeName;
  for (const auto& [autoModeName, autoMode] : state.autoModes) {
    const size_t oldCount = countProblems(state, autoModeName);
    const size_t newCount = countProblems(result.state, autoModeName);
    if (autoModeName == currentAutoModeName) {
      if (newCount >= oldCount) {
        return std::nullopt;
      }
    } else if (newCount > oldCount) {
      result.autoModesWithNewProblems.push_back(autoModeName);
    }
  }

  for (const auto& [name, otherSkeleton] : state.trajectories) {
    if (name != trajectoryName && !(otherSkeleton == result.state.trajectories.at(name))) {
      result.otherChangedTrajectories.push_back(name);
    }
  }
  return result;
}
