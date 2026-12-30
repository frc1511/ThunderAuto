#include <ThunderAuto/AutoModeProblems.hpp>
#include <ThunderAuto/Popups/AddAutoModeStepPopup.hpp>
#include <catch2/catch_test_macros.hpp>
#include <random>

using StepList = ThunderAutoMode::StepDirectory;

static ThunderAutoTrajectorySkeleton MakeTrajectory(double startX,
                                                    double endX,
                                                    CanonicalAngle startRotation = 0_deg,
                                                    CanonicalAngle endRotation = 0_deg) {
  using Waypoint = ThunderAutoTrajectorySkeletonWaypoint;
  const Waypoint::HeadingWeights weights(1.0, 1.0);
  return ThunderAutoTrajectorySkeleton({Waypoint(Point2d(wpi::units::meter_t(startX), 2_m), 0_deg, weights),
                                        Waypoint(Point2d(wpi::units::meter_t(endX), 2_m), 0_deg, weights)},
                                       startRotation, endRotation);
}

static void AddTrajectoryStep(StepList& steps, const std::string& name) {
  steps.push_back(MakeAutoModeStep(ThunderAutoModeStepType::TRAJECTORY, name));
}

static void AddActionStep(StepList& steps, const std::string& name) {
  steps.push_back(MakeAutoModeStep(ThunderAutoModeStepType::ACTION, name));
}

static ThunderAutoModeBoolBranchStep& AddBoolBranchStep(StepList& steps, const std::string& name) {
  steps.push_back(MakeAutoModeStep(ThunderAutoModeStepType::BRANCH_BOOL, name));
  return static_cast<ThunderAutoModeBoolBranchStep&>(*steps.back());
}

static ThunderAutoModeSwitchBranchStep& AddSwitchBranchStep(StepList& steps, const std::string& name) {
  steps.push_back(MakeAutoModeStep(ThunderAutoModeStepType::BRANCH_SWITCH, name));
  return static_cast<ThunderAutoModeSwitchBranchStep&>(*steps.back());
}

/**
 * The names of trajectories are where they start and end, in meters.
 */
static ThunderAutoProjectState MakeState() {
  ThunderAutoProjectState state;
  for (const auto& [name, start, end] :
       {std::tuple{"1-2", 1, 2}, {"2-3", 2, 3}, {"3-4", 3, 4}, {"5-6", 5, 6}, {"5-3", 5, 3}}) {
    state.trajectories[name] = MakeTrajectory(start, end);
  }
  state.addAction("Action", ThunderAutoAction(ThunderAutoActionType::COMMAND));
  state.autoModes["Auto"];
  state.editorState.view = ThunderAutoEditorState::View::AUTO_MODE;
  state.editorState.autoModeEditorState.currentAutoModeName = "Auto";
  return state;
}

static std::vector<std::string> DescribeProblems(const ThunderAutoProjectState& state) {
  std::vector<std::string> descriptions;
  for (const AutoModeProblem& problem : FindAutoModeProblems(state.currentAutoMode(), state.trajectories)) {
    descriptions.push_back(ThunderAutoModeStepPathToString(problem.stepPath) + ": " + problem.message());
  }
  return descriptions;
}

static AutoModeProblem GetOnlyProblem(const ThunderAutoProjectState& state) {
  const std::vector<AutoModeProblem> problems =
      FindAutoModeProblems(state.currentAutoMode(), state.trajectories);
  REQUIRE(problems.size() == 1);
  return problems.front();
}

static std::string StepPathString(size_t stepIndex) {
  return ThunderAutoModeStepPathToString(ThunderAutoModeStepPath(stepIndex));
}

TEST_CASE("AutoModeProblems.ExplainsMismatch", "[AutoModeProblems]") {
  ThunderAutoProjectState state = MakeState();
  StepList& steps = state.currentAutoMode().steps;
  AddTrajectoryStep(steps, "1-2");
  AddActionStep(steps, "Action");
  AddTrajectoryStep(steps, "Next");

  auto message = [&](const ThunderAutoTrajectorySkeleton& next) {
    state.trajectories["Next"] = next;
    const AutoModeProblem problem = GetOnlyProblem(state);
    CHECK(problem.stepPath == ThunderAutoModeStepPath(2));
    CHECK(problem.isAutoModeBlocked());
    return problem.message();
  };

  CHECK(message(MakeTrajectory(3.25, 4)) == "Starts 1.25 m away from where \"1-2\" ends.");
  CHECK(message(MakeTrajectory(2, 4, -45_deg)) == "Starts where \"1-2\" ends, but rotated by 45°.");
  CHECK(message(MakeTrajectory(1.5, 4, 90_deg)) ==
        "Starts 0.50 m away from where \"1-2\" ends, and rotated by 90°.");

  state.trajectories["Next"] = MakeTrajectory(2, 4);
  CHECK(DescribeProblems(state).empty());
}

TEST_CASE("AutoModeProblems.OnlyBlamesStepsWithProblems", "[AutoModeProblems]") {
  ThunderAutoProjectState state = MakeState();
  StepList& steps = state.currentAutoMode().steps;

  SECTION("Steps after a mismatch") {
    AddTrajectoryStep(steps, "1-2");
    AddTrajectoryStep(steps, "5-3");
    AddActionStep(steps, "Action");
    AddTrajectoryStep(steps, "3-4");
    CHECK(DescribeProblems(state) ==
          std::vector{StepPathString(1) + ": Starts 3.00 m away from where \"1-2\" ends."});
  }
  SECTION("Steps after a missing trajectory") {
    AddTrajectoryStep(steps, "1-2");
    AddTrajectoryStep(steps, "");
    AddTrajectoryStep(steps, "5-3");
    CHECK(DescribeProblems(state) == std::vector{StepPathString(1) + ": No trajectory is selected."});
    CHECK(GetOnlyProblem(state).isAutoModeBlocked());
  }
  SECTION("Steps that don't run trajectories") {
    AddActionStep(steps, "");
    AddBoolBranchStep(steps, "");
    CHECK(DescribeProblems(state) == std::vector{StepPathString(0) + ": No action is selected.",
                                                 StepPathString(1) + ": The condition doesn't have a name."});
    for (const auto& problem : FindAutoModeProblems(state.currentAutoMode(), state.trajectories)) {
      CHECK_FALSE(problem.isAutoModeBlocked());
    }
  }
}

TEST_CASE("AutoModeProblems.ChecksEveryBranch", "[AutoModeProblems]") {
  ThunderAutoProjectState state = MakeState();
  StepList& steps = state.currentAutoMode().steps;
  AddTrajectoryStep(steps, "1-2");

  SECTION("Before a branch") {
    ThunderAutoModeSwitchBranchStep& branchStep = AddSwitchBranchStep(steps, "Switch");
    AddTrajectoryStep(branchStep.caseBranches[4], "5-3");
    AddTrajectoryStep(branchStep.defaultBranch, "2-3");
    AddTrajectoryStep(steps, "3-4");

    const AutoModeProblem problem = GetOnlyProblem(state);
    const ThunderAutoModeStepPath branchStepPath(1);
    CHECK(problem.stepPath == ThunderAutoModeStepPath(branchStepPath.switchBranchCase(4), 0));
    CHECK(problem.previousTrajectoryName == "1-2");

    const std::vector<AutoModeProblem> problems{problem};
    CHECK(GetStepsWithProblemsInside(problems, std::nullopt).size() == 1);
    CHECK(GetStepsWithProblemsInside(problems, branchStepPath).size() == 1);
    CHECK(GetStepsWithProblemsInside(problems, ThunderAutoModeStepPath(0)).empty());
    CHECK(GetStepsWithProblemsInside(problems, problem.stepPath).empty());
  }
  SECTION("After a branch") {
    ThunderAutoModeBoolBranchStep& branchStep = AddBoolBranchStep(steps, "Bool");
    AddTrajectoryStep(branchStep.trueBranch, "2-3");
    AddTrajectoryStep(steps, "3-4");

    // Nothing runs in the other branch, so the robot stays where it was.
    const AutoModeProblem problem = GetOnlyProblem(state);
    CHECK(problem.stepPath == ThunderAutoModeStepPath(2));
    CHECK(problem.previousTrajectoryName == "1-2");
  }
}

TEST_CASE("AutoModeProblems.FixesMismatch", "[AutoModeProblems]") {
  using enum AutoModeProblemFix;

  ThunderAutoProjectState state = MakeState();
  state.trajectories["5-6"] = MakeTrajectory(5, 6, 30_deg, 60_deg);
  StepList& steps = state.currentAutoMode().steps;
  AddTrajectoryStep(steps, "1-2");
  AddTrajectoryStep(steps, "5-6");

  SECTION("By moving the start") {
    const auto result = TryFixAutoModeProblem(state, GetOnlyProblem(state), MOVE_START);
    REQUIRE(result);
    CHECK(DescribeProblems(result->state).empty());
    CHECK_FALSE(result->isPointLocked);
    CHECK(result->otherChangedTrajectories.empty());
    CHECK(result->autoModesWithNewProblems.empty());

    const ThunderAutoTrajectorySkeleton& trajectory = result->state.trajectories.at("5-6");
    CHECK(trajectory.front().position() == Point2d(2_m, 2_m));
    CHECK(trajectory.startRotation() == CanonicalAngle(0_deg));
    CHECK(trajectory.back() == state.trajectories.at("5-6").back());
    CHECK(trajectory.endRotation() == CanonicalAngle(60_deg));

    CHECK(result->state.trajectories.at("1-2") == state.trajectories.at("1-2"));
    CHECK(result->state.editorState == state.editorState);
  }
  SECTION("By moving the end of the previous trajectory") {
    const auto result = TryFixAutoModeProblem(state, GetOnlyProblem(state), MOVE_PREVIOUS_END);
    REQUIRE(result);
    CHECK(DescribeProblems(result->state).empty());

    const ThunderAutoTrajectorySkeleton& trajectory = result->state.trajectories.at("1-2");
    CHECK(trajectory.back().position() == Point2d(5_m, 2_m));
    CHECK(trajectory.endRotation() == CanonicalAngle(30_deg));
    CHECK(trajectory.front() == state.trajectories.at("1-2").front());
    CHECK(result->state.trajectories.at("5-6") == state.trajectories.at("5-6"));
  }
  SECTION("With links") {
    state.trajectories["5-3"].setStartRotation(30_deg);
    for (const char* name : {"5-6", "5-3"}) {
      state.trajectories[name].setStartBehaviorLinkName("Link");
    }
    state.trajectoryEndBehaviorLinks.insert("Link");
    AddTrajectoryStep(state.autoModes["Other"].steps, "Before 5");
    AddTrajectoryStep(state.autoModes["Other"].steps, "5-3");
    state.trajectories["Before 5"] = MakeTrajectory(4, 5, 0_deg, 30_deg);
    REQUIRE(FindAutoModeProblems(state.autoModes["Other"], state.trajectories).empty());

    const auto result = TryFixAutoModeProblem(state, GetOnlyProblem(state), MOVE_START);
    REQUIRE(result);
    CHECK(result->otherChangedTrajectories == std::vector<std::string>{"5-3"});
    CHECK(result->autoModesWithNewProblems == std::vector<std::string>{"Other"});

    const ThunderAutoTrajectorySkeleton& linkedTrajectory = result->state.trajectories.at("5-3");
    CHECK(linkedTrajectory.front().position() == Point2d(2_m, 2_m));
    CHECK(linkedTrajectory.startRotation() == CanonicalAngle(0_deg));
  }
  SECTION("With a locked point") {
    state.trajectories["5-6"].front().setEditorLocked(true);
    const AutoModeProblem problem = GetOnlyProblem(state);
    CHECK(TryFixAutoModeProblem(state, problem, MOVE_START)->isPointLocked);
    CHECK_FALSE(TryFixAutoModeProblem(state, problem, MOVE_PREVIOUS_END)->isPointLocked);
  }
  SECTION("Not if it causes another problem") {
    // The end of "1-2" is already used by another step.
    AddTrajectoryStep(steps, "1-2");
    state.trajectories["6-1"] = MakeTrajectory(6, 1, 60_deg, 0_deg);
    steps.insert(std::next(steps.begin(), 2), MakeAutoModeStep(ThunderAutoModeStepType::TRAJECTORY, "6-1"));
    AddTrajectoryStep(steps, "2-3");

    const AutoModeProblem problem = GetOnlyProblem(state);
    CHECK(TryFixAutoModeProblem(state, problem, MOVE_START));
    CHECK_FALSE(TryFixAutoModeProblem(state, problem, MOVE_PREVIOUS_END));
  }
  SECTION("Not if it's the same trajectory") {
    steps.pop_back();
    AddTrajectoryStep(steps, "1-2");
    const AutoModeProblem problem = GetOnlyProblem(state);
    CHECK(problem.message() == "Runs twice in a row, but doesn't end where it starts.");
    CHECK_FALSE(TryFixAutoModeProblem(state, problem, MOVE_START));
    CHECK_FALSE(TryFixAutoModeProblem(state, problem, MOVE_PREVIOUS_END));
  }
}

// ThunderLib decides whether the robot runs an auto mode, so there has to be an explanation if it doesn't.
TEST_CASE("AutoModeProblems.AgreesWithThunderLib", "[AutoModeProblems]") {
  ThunderAutoProjectState state = MakeState();
  state.trajectories.clear();
  std::vector<std::string> names{""};
  for (int start = 0; start < 2; start++) {
    for (int end = 0; end < 2; end++) {
      names.push_back(std::to_string(start) + "-" + std::to_string(end));
      state.trajectories[names.back()] = MakeTrajectory(start, end + 0.001);
    }
  }

  std::mt19937 random(1511);
  auto pick = [&](int count) { return static_cast<int>(random() % count); };

  std::function<void(StepList&, int)> addSteps = [&](StepList& steps, int depth) {
    for (int count = pick(4); count > 0; count--) {
      const int type = pick(depth < 2 ? 8 : 6);
      if (type < 5) {
        AddTrajectoryStep(steps, names[pick(20) == 0 ? 0 : 1 + pick(4)]);
      } else if (type == 5) {
        AddActionStep(steps, "Action");
      } else if (type == 6) {
        ThunderAutoModeBoolBranchStep& branchStep = AddBoolBranchStep(steps, "Bool");
        addSteps(branchStep.trueBranch, depth + 1);
        addSteps(branchStep.elseBranch, depth + 1);
      } else {
        ThunderAutoModeSwitchBranchStep& branchStep = AddSwitchBranchStep(steps, "Switch");
        for (int caseValue = pick(3); caseValue > 0; caseValue--) {
          addSteps(branchStep.caseBranches[caseValue], depth + 1);
        }
        addSteps(branchStep.defaultBranch, depth + 1);
      }
    }
  };

  size_t numRunnable = 0, numBlocked = 0, numUnexplained = 0, numExtra = 0;
  for (int i = 0; i < 20000; i++) {
    ThunderAutoMode autoMode;
    addSteps(autoMode.steps, 0);

    const bool isBlocked = static_cast<bool>(autoMode.getTrajectoryBehavior(state.trajectories).errorInfo);
    const bool isExplained = std::ranges::any_of(FindAutoModeProblems(autoMode, state.trajectories),
                                                 &AutoModeProblem::isAutoModeBlocked);
    (isBlocked ? numBlocked : numRunnable)++;
    numUnexplained += isBlocked && !isExplained;
    numExtra += !isBlocked && isExplained;
  }
  CHECK(numRunnable > 1000);
  CHECK(numBlocked > 1000);
  CHECK(numUnexplained == 0);

  // ThunderLib misses some rare problems after a switch branch that is the first step.
  CHECK(numExtra < 10);
}
