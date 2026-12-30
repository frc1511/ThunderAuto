#include "ImGuiTestFixture.hpp"

#include <ThunderAuto/AutoModeProblems.hpp>
#include <ThunderAuto/DocumentEditManager.hpp>
#include <ThunderAuto/Pages/ActionsPage.hpp>
#include <ThunderAuto/Pages/EditorPage.hpp>
#include <ThunderAuto/Pages/PropertiesPage.hpp>
#include <ThunderAuto/Pages/TrajectoryManagerPage.hpp>
#include <ThunderAuto/TrajectoryHelper.hpp>
#include <ThunderAuto/UISizes.hpp>
#include <IconsLucide.h>
#include <imgui_internal.h>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <set>

using Catch::Matchers::WithinAbs;

/**
 * Presents a single page, without the rest of the app.
 */
class PageTestFixture : public ImGuiTestFixture {
  HistoryManager m_history;

 protected:
  DocumentEditManager history{m_history};
  ThunderAutoProjectSettings settings;

  PageTestFixture() {
    settings.fieldImage = ThunderAutoFieldImage(ThunderAutoBuiltinFieldImage::FIELD_2026);
    settings.robotSize = Measurement2d(1_m, 1_m);

    // Pages are docked in the app, so dragging something inside of them never moves the window.
    ImGui::GetIO().ConfigWindowsMoveFromTitleBarOnly = true;
  }

  bool isUnsaved() const { return m_history.isUnsaved(); }

  void open(Page& page, const ThunderAutoProjectState& state) {
    m_history.reset(state);
    setPresentFunc([&page]() {
      bool isRunning = true;
      page.present(&isRunning);
    });
  }
};

TEST_CASE_METHOD(PageTestFixture, "ActionsPage.DeletesExpandedGroup", "[ActionsPage]") {
  ThunderAutoProjectState state;
  state.addAction("A", ThunderAutoAction(ThunderAutoActionType::COMMAND));
  state.addAction("Group", ThunderAutoAction(ThunderAutoActionType::SEQUENTIAL_ACTION_GROUP, {"A"}));
  state.addAction("B", ThunderAutoAction(ThunderAutoActionType::COMMAND));

  ActionsPage page(history);
  open(page, state);

  click({"Actions List", {"Group", "###Action"}});
  click({"Actions List", {"Group", "###Action"}}, ImGuiMouseButton_Right);
  click({"##Popup", {ICON_LC_TRASH "  Delete"}});

  CHECK(history.currentState().actionsOrder == std::vector<std::string>{"A", "B"});
  CHECK_FALSE(history.currentState().actions.contains("Group"));

  history.undo();
  CHECK(history.currentState() == state);
}

// Commands "A", "B", "C", and "D", and a group that contains "A" and "B".
static ThunderAutoProjectState MakeActionsState() {
  ThunderAutoProjectState state;
  for (const char* name : {"A", "B", "C", "D"}) {
    state.addAction(name, ThunderAutoAction(ThunderAutoActionType::COMMAND));
  }
  state.addAction("Group", ThunderAutoAction(ThunderAutoActionType::SEQUENTIAL_ACTION_GROUP, {"A", "B"}));
  return state;
}

TEST_CASE_METHOD(PageTestFixture, "ActionsPage.AddsAndRemovesGroupActions", "[ActionsPage]") {
  const ThunderAutoProjectState state = MakeActionsState();
  ActionsPage page(history);
  open(page, state);

  auto groupActions = [&]() { return history.currentState().getAction("Group").actionGroup(); };

  // The group expands to show what was added.
  click({"Actions List", {"Group", ICON_LC_PLUS}});
  click({"##Popup", {"C", "###Add"}});
  CHECK(groupActions() == std::vector<std::string>{"A", "B", "C"});

  // Actions that are already in the group can't be added again, and neither can the group itself.
  click({"Actions List", {"Group", "###Action", ICON_LC_PLUS}});
  click({"##Popup", {"A", "###Add"}});
  click({"##Popup", {"Group", "###Add"}});
  CHECK(groupActions() == std::vector<std::string>{"A", "B", "C"});
  click({"##Popup", {"D", "###Add"}});
  CHECK(groupActions() == std::vector<std::string>{"A", "B", "C", "D"});

  click({"Actions List", {"Group", "###Action", "B", "###Group Action", ICON_LC_X}});
  CHECK(groupActions() == std::vector<std::string>{"A", "C", "D"});
  CHECK(history.currentState().actions.contains("B"));

  history.undo();
  history.undo();
  history.undo();
  CHECK(history.currentState() == state);
}

TEST_CASE_METHOD(PageTestFixture, "ActionsPage.DropsActions", "[ActionsPage]") {
  using Names = std::vector<std::string>;

  ThunderAutoProjectState state = MakeActionsState();
  state.addAction("Outer", ThunderAutoAction(ThunderAutoActionType::CONCURRENT_ACTION_GROUP, {"Group"}));
  ActionsPage page(history);
  open(page, state);

  auto order = [&]() { return history.currentState().actionsOrder; };
  auto groupActions = [&]() { return history.currentState().getAction("Group").actionGroup(); };
  auto action = [](const std::string& name) { return ItemPath{"Actions List", {name, "###Action"}}; };
  auto groupAction = [](const std::string& name) {
    return ItemPath{"Actions List", {"Group", "###Action", name, "###Group Action"}};
  };

  SECTION("Before another action") {
    drag(action("C"), action("A"), 0.1f);
    CHECK(order() == Names{"C", "A", "B", "D", "Group", "Outer"});
  }
  SECTION("After another action") {
    drag(action("A"), action("C"), 0.9f);
    CHECK(order() == Names{"B", "C", "A", "D", "Group", "Outer"});
  }
  SECTION("Where it already is") {
    drag(action("A"), action("B"), 0.1f);
    CHECK(history.currentState() == state);
    CHECK_FALSE(isUnsaved());
  }
  SECTION("Before a group") {
    drag(action("A"), action("Group"), 0.1f);
    CHECK(order() == Names{"B", "C", "D", "A", "Group", "Outer"});
    CHECK(groupActions() == Names{"A", "B"});
  }
  SECTION("Below the last action") {
    const ItemBounds bounds = findItem(action("Outer"));
    drag(action("A"), ImVec2(bounds.x, bounds.maxY + 5.f));
    CHECK(order() == Names{"B", "C", "D", "Group", "Outer", "A"});
  }
  SECTION("Into a group") {
    drag(action("C"), action("Group"));
    CHECK(groupActions() == Names{"A", "B", "C"});
    CHECK(order() == state.actionsOrder);
  }
  SECTION("Between the actions of a group") {
    click(action("Group"));
    drag(action("C"), groupAction("B"), 0.1f);
    CHECK(groupActions() == Names{"A", "C", "B"});

    // Actions in a group can be moved in the same way.
    drag(groupAction("A"), groupAction("B"), 0.9f);
    CHECK(groupActions() == Names{"C", "B", "A"});
    drag(groupAction("A"), groupAction("C"), 0.1f);
    CHECK(groupActions() == Names{"A", "C", "B"});
    CHECK(order() == state.actionsOrder);
  }
  SECTION("Into a group that would contain itself") {
    ActionsPage::Event event = ActionsPage::Event::NONE;
    setPresentFunc([&]() {
      bool isRunning = true;
      page.present(&isRunning);
      if (page.lastPresentEvent() != ActionsPage::Event::NONE) {
        event = page.lastPresentEvent();
      }
    });
    drag(action("Outer"), action("Group"));
    CHECK(event == ActionsPage::Event::INVALID_OPERATION_RECURSIVE_ACTION);
    CHECK(history.currentState() == state);
    CHECK_FALSE(isUnsaved());
  }
}

TEST_CASE_METHOD(PageTestFixture, "ActionsPage.ChangesType", "[ActionsPage]") {
  ActionsPage page(history);
  open(page, MakeActionsState());

  auto changeType = [&](const ItemPath& menuButton, ThunderAutoActionType type) {
    click(menuButton);
    click({"##Popup", {ICON_LC_PAPERCLIP "  Type"}});
    click({"##Menu_", {ThunderAutoActionTypeToString(type)}});
  };

  // Groups keep their actions if they stay a group.
  changeType({"Actions List", {"Group", ICON_LC_ELLIPSIS_VERTICAL}},
             ThunderAutoActionType::CONCURRENT_ACTION_GROUP);
  CHECK(history.currentState().getAction("Group") ==
        ThunderAutoAction(ThunderAutoActionType::CONCURRENT_ACTION_GROUP, {"A", "B"}));

  // A new group expands, so that actions can be dropped into it.
  changeType({"Actions List", {"C", "###Action", ICON_LC_ELLIPSIS_VERTICAL}},
             ThunderAutoActionType::SEQUENTIAL_ACTION_GROUP);
  CHECK(history.currentState().getAction("C") ==
        ThunderAutoAction(ThunderAutoActionType::SEQUENTIAL_ACTION_GROUP));
  const ItemBounds bounds = findItem({"Actions List", {"C", "###Action"}});
  drag({"Actions List", {"D", "###Action"}}, ImVec2(bounds.x + 20.f, bounds.maxY + 10.f));
  CHECK(history.currentState().getAction("C").actionGroup() == std::vector<std::string>{"D"});
}

using TrajectorySelection = ThunderAutoTrajectoryEditorState::TrajectorySelection;

// A trajectory with four points, with rotations and actions between them.
static ThunderAutoProjectState MakeTrajectoryState() {
  ThunderAutoProjectState state;
  state.addAction("A", ThunderAutoAction(ThunderAutoActionType::COMMAND));
  state.addAction("B", ThunderAutoAction(ThunderAutoActionType::COMMAND));

  ThunderAutoTrajectorySkeleton& trajectory = state.trajectories["Trajectory"] =
      ThunderAutoTrajectorySkeleton({{Point2d(1_m, 1_m), 0_deg, {}},
                                     {Point2d(2_m, 2_m), 0_deg, {}},
                                     {Point2d(3_m, 2_m), 0_deg, {}},
                                     {Point2d(4_m, 1_m), 0_deg, {}}},
                                    30_deg, 120_deg);
  trajectory.rotations().add(0.5, ThunderAutoTrajectoryRotation(45_deg));
  trajectory.actions().add(1.5, ThunderAutoTrajectoryAction("A"));

  state.editorState.view = ThunderAutoEditorState::View::TRAJECTORY;
  state.editorState.trajectoryEditorState.currentTrajectoryName = "Trajectory";
  return state;
}

TEST_CASE("PropertiesPage.ListsTrajectoryItems", "[PropertiesPage]") {
  using enum PropertiesPage::TrajectoryItemType;

  ThunderAutoProjectState state = MakeTrajectoryState();
  ThunderAutoTrajectorySkeleton& trajectory = state.currentTrajectory();

  // How the items are displayed: position, text, name of the point, and link.
  auto items = [&](PropertiesPage::TrajectoryItemType type) {
    std::vector<std::string> result;
    for (const auto& item : PropertiesPage::GetTrajectoryItems(trajectory, type)) {
      result.push_back(
          fmt::format("{:.1f}|{}|{}|{}", item.position, item.text, item.pointName, item.linkName));
    }
    return result;
  };
  using Items = std::vector<std::string>;

  CHECK(items(ROTATIONS) == Items{"0.0|30°|Start|", "0.5|45°||", "3.0|120°|End|"});
  CHECK(items(ACTIONS) == Items{"1.5|A||"});

  trajectory.getPoint(1).setMaxVelocityOverride(0_mps);
  trajectory.getPoint(1).setStopRotation(60_deg);
  trajectory.getPoint(1).setStopAction("B");
  trajectory.setEndAction("A");
  trajectory.setStartBehaviorLinkName("Link");

  CHECK(items(POINTS) == Items{"0.0|1.00 m, 1.00 m|Start|Link", "1.0|2.00 m, 2.00 m|Stop|",
                               "2.0|3.00 m, 2.00 m||", "3.0|4.00 m, 1.00 m|End|"});
  CHECK(items(ROTATIONS) == Items{"0.0|30°|Start|Link", "0.5|45°||", "1.0|60°|Stop|", "3.0|120°|End|"});
  CHECK(items(ACTIONS) == Items{"1.0|B|Stop|", "1.5|A||", "3.0|A|End|"});
}

TEST_CASE_METHOD(PageTestFixture, "PropertiesPage.ShowsSelectedTrajectoryItem", "[PropertiesPage]") {
  ImGui::GetStyle().UserSizes[UISIZE_PROPERTIES_PAGE_START_HEIGHT] = 700.f;

  EditorPage editorPage(history);
  PropertiesPage page(history, editorPage);
  page.setup(settings);
  open(page, MakeTrajectoryState());

  auto select = [&](TrajectorySelection selection, size_t index) {
    ThunderAutoProjectState state = history.currentState();
    state.editorState.trajectoryEditorState.trajectorySelection = selection;
    state.editorState.trajectoryEditorState.selectionIndex = index;
    history.addState(state, false);
    runFrames(3);
  };
  auto isSelected = [&](TrajectorySelection selection, size_t index) {
    const ThunderAutoTrajectoryEditorState& editorState =
        history.currentState().editorState.trajectoryEditorState;
    return editorState.trajectorySelection == selection && editorState.selectionIndex == index;
  };

  // Selecting something in the editor switches to the list that it's in. The end is the last rotation.
  select(TrajectorySelection::ROTATION, 0);
  click({"Trajectory Items Child Window", {2, "##Item"}});
  CHECK(isSelected(TrajectorySelection::WAYPOINT, 3));

  // The start is also in the list of rotations, so the list stays the same.
  select(TrajectorySelection::WAYPOINT, 0);
  click({"Trajectory Items Child Window", {1, "##Item"}});
  CHECK(isSelected(TrajectorySelection::ROTATION, 0));

  // Other points aren't.
  select(TrajectorySelection::WAYPOINT, 1);
  click({"Trajectory Items Child Window", {2, "##Item"}});
  CHECK(isSelected(TrajectorySelection::WAYPOINT, 2));

  select(TrajectorySelection::ACTION, 0);
  click({"Properties", {"Trajectory Items List", "TrajectoryItems", "Points"}});
  click({"Trajectory Items Child Window", {1, "##Item"}});
  CHECK(isSelected(TrajectorySelection::WAYPOINT, 1));
}

TEST_CASE_METHOD(PageTestFixture, "PropertiesPage.HandlesStoppingAtPoint", "[PropertiesPage]") {
  ThunderAutoProjectState state = MakeTrajectoryState();
  state.editorState.trajectoryEditorState.trajectorySelection = TrajectorySelection::WAYPOINT;
  state.editorState.trajectoryEditorState.selectionIndex = 1;

  ImGui::GetStyle().UserSizes[UISIZE_PROPERTIES_PAGE_START_HEIGHT] = 700.f;

  EditorPage editorPage(history);
  PropertiesPage page(history, editorPage);
  page.setup(settings);
  open(page, state);

  const ItemPath stopCheckbox{"Properties",
                              {"Selected Trajectory Item Properties", "Stop Here", "##Stop Here"}};
  auto point = [&]() { return history.currentState().currentTrajectory().getPoint(1); };

  click(stopCheckbox);
  CHECK(point().isStopped());

  click({"Properties", {"Selected Trajectory Item Properties", "Stop Action", "##Stop Action Name"}});
  click({"##Combo_", {"B"}});
  CHECK(point().stopAction() == "B");

  // Nothing is left over from stopping.
  click(stopCheckbox);
  CHECK_FALSE(point().isStopped());
  CHECK_FALSE(point().hasMaxVelocityOverride());
  CHECK(point().stopAction().empty());

  // Reducing the velocity as far as possible doesn't stop.
  click(
      {"Properties", {"Selected Trajectory Item Properties", "Velocity Override", "##Do Velocity Override"}});
  REQUIRE(point().hasMaxVelocityOverride());
  const ItemPath slider{"Properties",
                        {"Selected Trajectory Item Properties", "Velocity Override", "##Velocity Override"}};
  const ItemBounds bounds = findItem(slider);
  drag(slider, ImVec2(bounds.x - 1000.f, bounds.minY + 2.f));
  CHECK_FALSE(point().isStopped());
  CHECK_THAT(point().maxVelocityOverride().value().value(), WithinAbs(0.01, 1e-6));
}

TEST_CASE_METHOD(PageTestFixture, "PropertiesPage.HandlesStartAndEndProperties", "[PropertiesPage]") {
  ImGui::GetStyle().UserSizes[UISIZE_PROPERTIES_PAGE_START_HEIGHT] = 700.f;

  EditorPage editorPage(history);
  PropertiesPage page(history, editorPage);
  page.setup(settings);
  open(page, MakeTrajectoryState());

  std::vector<PropertiesPage::Event> events;
  setPresentFunc([&]() {
    bool isRunning = true;
    page.present(&isRunning);
    if (page.lastPresentEvent() != PropertiesPage::Event::NONE) {
      events.push_back(page.lastPresentEvent());
    }
  });

  auto clickCell = [&](const std::string& row, const std::string& column, const std::string& label) {
    click({"Properties", {"Trajectory Other Properties", "Start and End", row, column, label}});
  };

  clickCell("Action", "Start", "##Action");
  click({"##Combo_", {"A"}});
  clickCell("Action", "End", "##Action");
  click({"##Combo_", {"B"}});
  CHECK(history.currentState().currentTrajectory().startAction() == "A");
  CHECK(history.currentState().currentTrajectory().endAction() == "B");

  clickCell("Action", "End", "##Action");
  click({"##Combo_", {"<none>"}});
  CHECK(history.currentState().currentTrajectory().endAction().empty());

  clickCell("Link", "Start", "###Link");
  clickCell("Link", "End", "###Link");
  CHECK(events == std::vector<PropertiesPage::Event>{PropertiesPage::Event::TRAJECTORY_START_BEHAVIOR_LINK,
                                                     PropertiesPage::Event::TRAJECTORY_END_BEHAVIOR_LINK});
}

TEST_CASE_METHOD(PageTestFixture, "PropertiesPage.ListsStartAndEndRotation", "[PropertiesPage]") {
  ThunderAutoProjectState state;
  ThunderAutoTrajectorySkeleton& trajectory = state.trajectories["Trajectory"] = kDefaultNewTrajectory;
  trajectory.setStartRotation(30_deg);
  trajectory.setEndRotation(120_deg);
  state.editorState.view = ThunderAutoEditorState::View::TRAJECTORY;
  state.editorState.trajectoryEditorState.currentTrajectoryName = "Trajectory";

  EditorPage editorPage(history);
  PropertiesPage page(history, editorPage);
  page.setup(settings);
  open(page, state);

  click({"Properties", {"Trajectory Items List", "TrajectoryItems", "Rotations"}});

  auto selectedIndex = [this]() {
    return history.currentState().editorState.trajectoryEditorState.selectionIndex;
  };
  click({"Trajectory Items Child Window", {1, "##Item"}});
  CHECK(selectedIndex() == 1);
  click({"Trajectory Items Child Window", {0, "##Item"}});
  CHECK(selectedIndex() == 0);
}

TEST_CASE_METHOD(PageTestFixture, "EditorPage.UpdatesLinkedRotationAfterDragging", "[EditorPage]") {
  ThunderAutoTrajectorySkeleton trajectory({{Point2d(4_m, 4_m), 0_deg, {}}, {Point2d(8_m, 4_m), 0_deg, {}}},
                                           90_deg, -90_deg);
  ThunderAutoTrajectorySkeleton previousTrajectory(
      {{Point2d(1_m, 4_m), 0_deg, {}}, {Point2d(4_m, 4_m), 0_deg, {}}}, 0_deg, 90_deg);
  trajectory.setStartBehaviorLinkName("Link");
  previousTrajectory.setEndBehaviorLinkName("Link");

  ThunderAutoProjectState state;
  state.trajectories["Trajectory"] = trajectory;
  state.trajectories["Previous"] = previousTrajectory;
  state.editorState.view = ThunderAutoEditorState::View::TRAJECTORY;
  state.editorState.trajectoryEditorState.currentTrajectoryName = "Trajectory";

  ImGui::GetStyle().UserSizes[UISIZE_EDITOR_PAGE_START_WIDTH] = 1000.f;
  ImGui::GetStyle().UserSizes[UISIZE_EDITOR_PAGE_START_HEIGHT] = 500.f;

  EditorPage page(history);
  page.setupField(settings);
  page.trajectoryEditorOptions.showTangents = false;
  open(page, state);

  // The start rotation points up, so its handle is the first thing in the editor that can be dragged.
  REQUIRE(
      moveMouseOverWindowUntil("Editor", []() { return ImGui::GetMouseCursor() == ImGuiMouseCursor_Hand; }));

  ImGuiIO& io = ImGui::GetIO();
  const ImVec2 handlePosition = io.MousePos;
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  runFrames(2);
  io.AddMousePosEvent(handlePosition.x + 60.f, handlePosition.y);
  runFrames(2);

  SECTION("Inside of the editor") {}
  SECTION("Outside of the editor") {
    io.AddMousePosEvent(io.DisplaySize.x - 10.f, io.DisplaySize.y - 10.f);
    runFrames(2);
  }
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  runFrames(2);

  const ThunderAutoProjectState newState = history.currentState();
  const double newRotation = newState.trajectories.at("Trajectory").startRotation().degrees().value();
  CHECK(newRotation > 0.0);
  CHECK(newRotation < 80.0);
  CHECK_THAT(newState.trajectories.at("Previous").endRotation().degrees().value(),
             WithinAbs(newRotation, 1e-6));

  // It's a single change.
  history.undo();
  CHECK(history.currentState().trajectories == state.trajectories);
}

/**
 * Presents the Properties and Trajectories pages with an auto mode:
 *
 *   Action "A"
 *   Trajectory "First"
 *   Action "B"
 *   Switch condition "Switch"
 *     CASE 1: Action "C"
 *     DEFAULT: empty
 *
 * Trajectory "Next" starts where "First" ends, and "Another" doesn't.
 */
class AutoModeStepsTestFixture : public PageTestFixture {
  EditorPage m_editorPage{history};
  PropertiesPage m_propertiesPage{history, m_editorPage};
  TrajectoryManagerPage m_trajectoriesPage{history, m_editorPage};

  template <typename Step>
  static std::unique_ptr<Step> makeStep(const std::string& name) {
    return std::unique_ptr<Step>(static_cast<Step*>(MakeAutoModeStep(Step().type(), name).release()));
  }

 protected:
  static constexpr const char* kStepList = "Auto Mode Steps Child Window";

  AutoModeStepsTestFixture() {
    ThunderAutoProjectState state;

    auto makeTrajectory = [](double startX, double endX) {
      using Waypoint = ThunderAutoTrajectorySkeletonWaypoint;
      const Waypoint::HeadingWeights weights(1.0, 1.0);
      return ThunderAutoTrajectorySkeleton(
          {Waypoint(Point2d(wpi::units::meter_t(startX), 2_m), 0_deg, weights),
           Waypoint(Point2d(wpi::units::meter_t(endX), 2_m), 0_deg, weights)},
          0_deg, 0_deg);
    };
    state.trajectories["Another"] = makeTrajectory(5, 6);
    state.trajectories["First"] = makeTrajectory(1, 2);
    state.trajectories["Next"] = makeTrajectory(2, 3);
    for (const char* action : {"A", "B", "C"}) {
      state.addAction(action, ThunderAutoAction(ThunderAutoActionType::COMMAND));
    }

    auto switchStep = makeStep<ThunderAutoModeSwitchBranchStep>("Switch");
    switchStep->caseBranches[1].push_back(makeStep<ThunderAutoModeActionStep>("C"));

    auto& steps = state.autoModes["Auto"].steps;
    steps.push_back(makeStep<ThunderAutoModeActionStep>("A"));
    steps.push_back(makeStep<ThunderAutoModeTrajectoryStep>("First"));
    steps.push_back(makeStep<ThunderAutoModeActionStep>("B"));
    steps.push_back(std::move(switchStep));

    state.editorState.view = ThunderAutoEditorState::View::AUTO_MODE;
    state.editorState.autoModeEditorState.currentAutoModeName = "Auto";

    m_editorPage.setupField(settings);
    m_propertiesPage.setup(settings);

    ImGuiStyle& style = ImGui::GetStyle();
    style.UserSizes[UISIZE_PROPERTIES_PAGE_START_WIDTH] = 400.f;
    style.UserSizes[UISIZE_PROPERTIES_PAGE_START_HEIGHT] = 1000.f;

    open(m_propertiesPage, state);
    setPresentFunc([this]() {
      bool isRunning = true;
      ImGui::SetNextWindowPos(ImVec2(0.f, 0.f));
      m_propertiesPage.present(&isRunning);
      ImGui::SetNextWindowPos(ImVec2(500.f, 0.f));
      m_trajectoriesPage.present(&isRunning);
    });
  }

  static std::string describe(const ThunderAutoMode::StepDirectory& steps) {
    std::string result;
    for (const auto& step : steps) {
      result += (result.empty() ? "" : ", ") + GetAutoModeStepItemName(*step);
      if (step->type() == ThunderAutoModeStepType::BRANCH_BOOL) {
        const auto& branchStep = static_cast<const ThunderAutoModeBoolBranchStep&>(*step);
        result += "{" + describe(branchStep.trueBranch) + " | " + describe(branchStep.elseBranch) + "}";
      } else if (step->type() == ThunderAutoModeStepType::BRANCH_SWITCH) {
        const auto& branchStep = static_cast<const ThunderAutoModeSwitchBranchStep&>(*step);
        result += "{";
        for (const auto& [caseValue, caseBranch] : branchStep.caseBranches) {
          result += std::to_string(caseValue) + ": " + describe(caseBranch) + " | ";
        }
        result += describe(branchStep.defaultBranch) + "}";
      }
    }
    return result;
  }

  std::string steps() { return describe(currentSteps()); }

  std::string selectedStep() {
    ThunderAutoProjectState state = history.currentState();
    const auto& path = state.editorState.autoModeEditorState.selectedStepPath;
    return path ? GetAutoModeStepItemName(state.currentAutoMode().getStepAtPath(*path)) : "";
  }

  ItemPath stepPath(size_t index) {
    const auto step = std::next(currentSteps().begin(), index)->get();
    return {kStepList, {step->getID(), stepLabel(*step)}};
  }

  ItemPath branchPath(const std::string& label) {
    ItemPath path = stepPath(3);
    path.ids.push_back(label);
    return path;
  }

  ItemPath stepInCase1Path() {
    ItemPath path = branchPath("CASE 1");
    const auto& switchStep = static_cast<const ThunderAutoModeSwitchBranchStep&>(*currentSteps().back());
    const ThunderAutoModeStep& step = *switchStep.caseBranches.at(1).front();
    path.ids.push_back(step.getID());
    path.ids.push_back(stepLabel(step));
    return path;
  }

  void openAddStepMenu() {
    click({"Properties", {"+ Add Step"}});
    REQUIRE(ImGui::GetCurrentContext()->OpenPopupStack.Size == 1);
  }

 private:
  ThunderAutoProjectState m_state;

  const ThunderAutoMode::StepDirectory& currentSteps() {
    m_state = history.currentState();
    return m_state.currentAutoMode().steps;
  }

  static std::string stepLabel(const ThunderAutoModeStep& step) {
    return std::string(GetAutoModeStepIcon(step.type())) + "  " + GetAutoModeStepItemName(step);
  }
};

TEST_CASE_METHOD(AutoModeStepsTestFixture, "PropertiesPage.DropsStepBeforeOrAfter", "[PropertiesPage]") {
  REQUIRE(steps() == "A, First, B, Switch{1: C | }");

  drag(stepPath(0), stepPath(2), 0.25f);
  CHECK(steps() == "First, A, B, Switch{1: C | }");
  CHECK(selectedStep() == "A");

  drag(stepPath(1), stepPath(2), 0.75f);
  CHECK(steps() == "First, B, A, Switch{1: C | }");
  CHECK(selectedStep() == "A");

  drag(stepPath(2), stepPath(0), 0.25f);
  CHECK(steps() == "A, First, B, Switch{1: C | }");
  CHECK(selectedStep() == "A");

  // Dropping a step back where it was isn't an edit, so undo still goes back to the previous edit.
  drag(stepPath(0), stepPath(1), 0.25f);
  CHECK(steps() == "A, First, B, Switch{1: C | }");
  history.undo();
  CHECK(steps() == "First, B, A, Switch{1: C | }");
}

TEST_CASE_METHOD(AutoModeStepsTestFixture, "PropertiesPage.DropsStepInBranches", "[PropertiesPage]") {
  // On an empty branch, and one that already has a step.
  drag(stepPath(0), branchPath("DEFAULT"));
  CHECK(steps() == "First, B, Switch{1: C | A}");
  history.undo();

  drag(stepPath(0), branchPath("CASE 1"));
  CHECK(steps() == "First, B, Switch{1: C, A | }");
  history.undo();

  // Next to a step in a branch
  drag(stepPath(0), stepInCase1Path(), 0.25f);
  CHECK(steps() == "First, B, Switch{1: A, C | }");
  history.undo();

  // Out of a branch, below everything
  const ItemBounds lastRow = findItem(branchPath("DEFAULT"));
  drag(stepInCase1Path(), ImVec2(lastRow.x, lastRow.maxY + 100.f));
  CHECK(steps() == "A, First, B, Switch{1:  | }, C");
  CHECK(selectedStep() == "C");
  history.undo();

  // A branch can't be moved into itself.
  drag(stepPath(3), branchPath("CASE 1"));
  drag(stepPath(3), stepInCase1Path());
  CHECK(steps() == "A, First, B, Switch{1: C | }");
}

TEST_CASE_METHOD(AutoModeStepsTestFixture,
                 "PropertiesPage.InsertsTrajectoryAnywhereInStepList",
                 "[PropertiesPage]") {
  const std::vector<std::string> expectedSteps = {
      "Next, A, First, B, Switch{1: C | }", "A, Next, First, B, Switch{1: C | }",
      "A, First, Next, B, Switch{1: C | }", "A, First, B, Next, Switch{1: C | }"};

  const ItemBounds firstStep = findItem(stepPath(0));
  const float endY = findItem(stepPath(3)).maxY;

  // Every position has to insert the trajectory, in the same order as the steps on the screen.
  size_t expectedIndex = 0;
  for (float y = firstStep.minY; y <= endY; y += 1.f) {
    INFO("y: " << y - firstStep.minY);
    drag({"Trajectories", {"Next"}}, ImVec2(firstStep.x, y));
    const std::string newSteps = steps();
    if (newSteps != expectedSteps[expectedIndex]) {
      expectedIndex++;
    }
    REQUIRE(expectedIndex < expectedSteps.size());
    REQUIRE(newSteps == expectedSteps[expectedIndex]);
    CHECK(selectedStep() == "Next");
    history.undo();
  }
  CHECK(expectedIndex == expectedSteps.size() - 1);
}

TEST_CASE_METHOD(AutoModeStepsTestFixture, "PropertiesPage.AddsStepAfterSelected", "[PropertiesPage]") {
  // Without a selected step, steps are added to the end.
  openAddStepMenu();
  typeIntoFocused("a");
  pressKey(ImGuiKey_Enter);
  CHECK(steps() == "A, First, B, Switch{1: C | }, Another");
  history.undo();

  // "Next" is listed before "Another", because it starts where the robot is.
  click(stepPath(2));
  openAddStepMenu();
  typeIntoFocused("n");
  pressKey(ImGuiKey_Enter);
  CHECK(steps() == "A, First, B, Next, Switch{1: C | }");
  CHECK(selectedStep() == "Next");

  // Keep adding after the new step.
  openAddStepMenu();
  click({"/Steps", {"Actions", std::string(ICON_LC_PAPERCLIP) + "  C"}});
  CHECK(steps() == "A, First, B, Next, C, Switch{1: C | }");

  // Each of those is a single undo step.
  history.undo();
  history.undo();
  CHECK(steps() == "A, First, B, Switch{1: C | }");
}

TEST_CASE_METHOD(AutoModeStepsTestFixture, "PropertiesPage.AddsNewCondition", "[PropertiesPage]") {
  click(stepPath(0));
  openAddStepMenu();

  // It needs a name.
  click({"/Steps", {"Boolean", "###New Condition"}});
  CHECK(steps() == "A, First, B, Switch{1: C | }");

  // Pressing enter doesn't make a condition, since that could be a misspelled name.
  click({"##Popup", {"##Search"}});
  typeIntoFocused("Has Game Piece");
  pressKey(ImGuiKey_Enter);
  CHECK(steps() == "A, First, B, Switch{1: C | }");

  click({"/Steps", {"Boolean", "###New Condition"}});
  CHECK(steps() == "A, Has Game Piece{ | }, First, B, Switch{1: C | }");
}

TEST_CASE_METHOD(AutoModeStepsTestFixture, "PropertiesPage.AddsStepToBranch", "[PropertiesPage]") {
  click(stepPath(0));

  ItemPath addButton = branchPath("DEFAULT");
  addButton.ids.insert(addButton.ids.end(), {"DEFAULT", ICON_LC_PLUS});
  click(addButton);
  typeIntoFocused("B");
  pressKey(ImGuiKey_Enter);
  CHECK(steps() == "A, First, B, Switch{1: C | B}");
  CHECK(selectedStep() == "B");
}

TEST_CASE_METHOD(AutoModeStepsTestFixture, "PropertiesPage.HandlesUndoWhileAddingStep", "[PropertiesPage]") {
  // Add a case, and then undo that while adding a step to it.
  ThunderAutoProjectState state = history.currentState();
  static_cast<ThunderAutoModeSwitchBranchStep&>(*state.currentAutoMode().steps.back()).caseBranches[2];
  history.addState(state);

  ItemPath addButton = branchPath("CASE 2");
  addButton.ids.insert(addButton.ids.end(), {"CASE 2", ICON_LC_PLUS});
  click(addButton);
  CHECK(ImGui::GetCurrentContext()->OpenPopupStack.Size == 1);

  history.undo();
  runFrames(3);
  CHECK(ImGui::GetCurrentContext()->OpenPopupStack.Size == 0);
  CHECK(steps() == "A, First, B, Switch{1: C | }");
}

TEST_CASE_METHOD(AutoModeStepsTestFixture, "PropertiesPage.AddsAndDeletesCases", "[PropertiesPage]") {
  click(stepPath(3), ImGuiMouseButton_Right);
  click({"##Popup", {ICON_LC_PLUS "  Add Case"}});
  click({"##Menu", {"Add"}});
  CHECK(steps() == "A, First, B, Switch{0:  | 1: C | }");

  // Delete a case that contains the selected step.
  click(stepInCase1Path());
  CHECK(selectedStep() == "C");
  click(branchPath("CASE 1"), ImGuiMouseButton_Right);
  click({"##Popup", {ICON_LC_TRASH "  Delete Case"}});
  runFrames(2);
  CHECK(steps() == "A, First, B, Switch{0:  | }");
  CHECK(selectedStep() == "");
}

/**
 * Presents the Properties page with an auto mode that has a problem inside of a branch:
 *
 *   Trajectory "First"
 *   Boolean condition "Condition"
 *     TRUE: Trajectory "Second", which starts 3 m away from the end of "First"
 *     ELSE: empty
 */
class AutoModeProblemsTestFixture : public PageTestFixture {
  EditorPage m_editorPage{history};
  PropertiesPage m_propertiesPage{history, m_editorPage};

 protected:
  static constexpr const char* kProperties = "Selected Step Properties";

  ThunderAutoProjectState initialState;

  AutoModeProblemsTestFixture() {
    using Waypoint = ThunderAutoTrajectorySkeletonWaypoint;
    const Waypoint::HeadingWeights weights(1.0, 1.0);
    ThunderAutoProjectState& state = initialState;
    state.trajectories["First"] = ThunderAutoTrajectorySkeleton(
        {Waypoint(Point2d(1_m, 2_m), 0_deg, weights), Waypoint(Point2d(2_m, 2_m), 0_deg, weights)}, 0_deg,
        90_deg);
    state.trajectories["Second"] = ThunderAutoTrajectorySkeleton(
        {Waypoint(Point2d(5_m, 2_m), 0_deg, weights), Waypoint(Point2d(6_m, 2_m), 0_deg, weights)}, 0_deg,
        0_deg);

    auto& steps = state.autoModes["Auto"].steps;
    steps.push_back(MakeAutoModeStep(ThunderAutoModeStepType::TRAJECTORY, "First"));
    steps.push_back(MakeAutoModeStep(ThunderAutoModeStepType::BRANCH_BOOL, "Condition"));
    static_cast<ThunderAutoModeBoolBranchStep&>(*steps.back())
        .trueBranch.push_back(MakeAutoModeStep(ThunderAutoModeStepType::TRAJECTORY, "Second"));

    state.editorState.view = ThunderAutoEditorState::View::AUTO_MODE;
    state.editorState.autoModeEditorState.currentAutoModeName = "Auto";

    m_editorPage.setupField(settings);
    m_propertiesPage.setup(settings);

    ImGuiStyle& style = ImGui::GetStyle();
    style.UserSizes[UISIZE_PROPERTIES_PAGE_START_WIDTH] = 400.f;
    style.UserSizes[UISIZE_PROPERTIES_PAGE_START_HEIGHT] = 700.f;
  }

  void open() { PageTestFixture::open(m_propertiesPage, initialState); }

  static ThunderAutoModeStepPath problemStepPath() {
    return ThunderAutoModeStepPath(ThunderAutoModeStepPath(1).boolBranch(true), 0);
  }

  std::optional<ThunderAutoModeStepPath> selectedStepPath() {
    return history.currentState().editorState.autoModeEditorState.selectedStepPath;
  }

  size_t countProblems() {
    const ThunderAutoProjectState state = history.currentState();
    return FindAutoModeProblems(state.currentAutoMode(), state.trajectories).size();
  }
};

TEST_CASE_METHOD(AutoModeProblemsTestFixture, "PropertiesPage.AddsButtonToShowProblem", "[PropertiesPage]") {
  auto& selectedPath = initialState.editorState.autoModeEditorState.selectedStepPath;
  SECTION("Without a selected step") {
    open();
  }
  SECTION("From the branch that contains it") {
    selectedPath = ThunderAutoModeStepPath(1);
    open();
  }
  click({"Properties", {kProperties, "Show Problem"}});
  CHECK(selectedStepPath() == problemStepPath());
}

TEST_CASE_METHOD(AutoModeProblemsTestFixture, "PropertiesPage.AddsButtonsToFixMismatch", "[PropertiesPage]") {
  initialState.editorState.autoModeEditorState.selectedStepPath = problemStepPath();

  SECTION("Move the start") {
    open();
    click({"Properties", {kProperties, 0, "###Move Start"}});
    CHECK(countProblems() == 0);

    const ThunderAutoTrajectorySkeleton second = history.currentState().trajectories.at("Second");
    CHECK(second.front().position() == Point2d(2_m, 2_m));
    CHECK(second.startRotation() == CanonicalAngle(90_deg));
  }
  SECTION("Move the end of the previous trajectory") {
    open();
    click({"Properties", {kProperties, 0, "###Move End"}});
    CHECK(countProblems() == 0);

    const ThunderAutoTrajectorySkeleton first = history.currentState().trajectories.at("First");
    CHECK(first.back().position() == Point2d(5_m, 2_m));
    CHECK(first.endRotation() == CanonicalAngle(0_deg));
  }
  SECTION("Not if the point is locked") {
    initialState.trajectories.at("Second").front().setEditorLocked(true);
    open();
    click({"Properties", {kProperties, 0, "###Move Start"}});
    CHECK(countProblems() == 1);
    CHECK(history.currentState() == initialState);
    return;
  }

  // It's a single change, and the step stays selected.
  CHECK(selectedStepPath() == problemStepPath());
  history.undo();
  CHECK(history.currentState() == initialState);
}

TEST_CASE("EditorPage.NumbersDisplayedTrajectorySteps", "[EditorPage]") {
  auto trajectory = [] { return MakeAutoModeStep(ThunderAutoModeStepType::TRAJECTORY, "Trajectory"); };

  auto boolStep = std::make_unique<ThunderAutoModeBoolBranchStep>();
  boolStep->trueBranch.push_back(trajectory());
  boolStep->trueBranch.push_back(trajectory());
  boolStep->elseBranch.push_back(trajectory());
  ThunderAutoModeBoolBranchStep& boolBranches = *boolStep;

  auto switchStep = std::make_unique<ThunderAutoModeSwitchBranchStep>();
  switchStep->caseBranches[4].push_back(trajectory());
  switchStep->caseBranches[4].push_back(std::move(boolStep));
  ThunderAutoModeSwitchBranchStep& switchBranches = *switchStep;

  ThunderAutoMode autoMode;
  autoMode.steps.push_back(trajectory());
  autoMode.steps.push_back(MakeAutoModeStep(ThunderAutoModeStepType::ACTION, "Action"));
  autoMode.steps.push_back(std::move(switchStep));
  autoMode.steps.push_back(trajectory());

  auto numberedSteps = [&]() {
    std::vector<std::string> steps;
    for (const ThunderAutoModeStepPath& path : EditorPage::GetDisplayedTrajectorySteps(autoMode)) {
      steps.push_back(ThunderAutoModeStepPathToString(path));
    }
    return steps;
  };
  using Steps = std::vector<std::string>;

  CHECK(numberedSteps() == Steps{"/0", "/3"});

  switchBranches.editorDisplayDefaultBranch = false;
  switchBranches.editorDisplayCaseBranch = 4;
  CHECK(numberedSteps() == Steps{"/0", "/2.case4/0", "/2.case4/1.true/0", "/2.case4/1.true/1", "/3"});

  boolBranches.editorDisplayTrueBranch = false;
  CHECK(numberedSteps() == Steps{"/0", "/2.case4/0", "/2.case4/1.false/0", "/3"});
}

/**
 * Presents the Editor page with an auto mode that drives back and forth the same way three times.
 */
class OverlappingTrajectoriesTestFixture : public PageTestFixture {
 protected:
  EditorPage page{history};

  OverlappingTrajectoriesTestFixture() {
    using Waypoint = ThunderAutoTrajectorySkeletonWaypoint;
    const Waypoint::HeadingWeights weights(1.0, 1.0);
    const Point2d start(3_m, 4_m), end(12_m, 4_m);

    ThunderAutoProjectState state;
    state.trajectories["Out"] = ThunderAutoTrajectorySkeleton(
        {Waypoint(start, 0_deg, weights), Waypoint(end, 0_deg, weights)}, 0_deg, 0_deg);
    state.trajectories["Back"] = ThunderAutoTrajectorySkeleton(
        {Waypoint(end, 180_deg, weights), Waypoint(start, 180_deg, weights)}, 0_deg, 0_deg);

    auto& steps = state.autoModes["Auto"].steps;
    for (int i = 0; i < 3; i++) {
      steps.push_back(MakeAutoModeStep(ThunderAutoModeStepType::TRAJECTORY, "Out"));
      steps.push_back(MakeAutoModeStep(ThunderAutoModeStepType::TRAJECTORY, "Back"));
    }

    state.editorState.view = ThunderAutoEditorState::View::AUTO_MODE;
    state.editorState.autoModeEditorState.currentAutoModeName = "Auto";

    ImGuiStyle& style = ImGui::GetStyle();
    style.UserSizes[UISIZE_EDITOR_PAGE_START_WIDTH] = 1000.f;
    style.UserSizes[UISIZE_EDITOR_PAGE_START_HEIGHT] = 700.f;

    page.setupField(settings);
    open(page, state);
  }
};

TEST_CASE_METHOD(OverlappingTrajectoriesTestFixture,
                 "EditorPage.SelectsOverlappingTrajectories",
                 "[EditorPage]") {
  // Click everywhere that a step can be selected.
  std::set<size_t> selectedSteps;
  moveMouseOverWindowUntil("Editor", [&]() {
    if (ImGui::GetMouseCursor() == ImGuiMouseCursor_Hand) {
      ImGuiIO& io = ImGui::GetIO();
      io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
      runFrames();
      io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
      runFrames(40);  // Long enough to not be a double click.

      const auto path = history.currentState().editorState.autoModeEditorState.selectedStepPath;
      REQUIRE(path.has_value());
      selectedSteps.insert(path->stepIndex());
    }
    return false;
  });

  CHECK(selectedSteps == std::set<size_t>{0, 1, 2, 3, 4, 5});
  CHECK(history.currentState().editorState.view == ThunderAutoEditorState::View::AUTO_MODE);
}

TEST_CASE_METHOD(OverlappingTrajectoriesTestFixture, "EditorPage.PlaysStepsInOrder", "[EditorPage]") {
  runFrames(2);
  CHECK_FALSE(page.playingAutoModeStepPath().has_value());

  click({"Editor", {ICON_LC_PLAY}});

  // Until playback starts over
  std::vector<size_t> playedSteps;
  for (int i = 0; i < 10000 && playedSteps.size() < 7; i++) {
    const auto path = page.playingAutoModeStepPath();
    REQUIRE(path.has_value());
    if (playedSteps.empty() || playedSteps.back() != path->stepIndex()) {
      playedSteps.push_back(path->stepIndex());
    }
    runFrames();
  }
  CHECK(playedSteps == std::vector<size_t>{0, 1, 2, 3, 4, 5, 0});
}
