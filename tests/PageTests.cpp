#include "ImGuiTestFixture.hpp"

#include <ThunderAuto/DocumentEditManager.hpp>
#include <ThunderAuto/Pages/ActionsPage.hpp>
#include <ThunderAuto/Pages/EditorPage.hpp>
#include <ThunderAuto/Pages/PropertiesPage.hpp>
#include <ThunderAuto/TrajectoryHelper.hpp>
#include <ThunderAuto/UISizes.hpp>
#include <IconsLucide.h>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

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

  click({"Actions", {"Group"}});
  click({"Actions", {"Group"}}, ImGuiMouseButton_Right);
  click({"##Popup", {ICON_LC_TRASH "  Delete"}});

  CHECK(history.currentState().actionsOrder == std::vector<std::string>{"A", "B"});
  CHECK_FALSE(history.currentState().actions.contains("Group"));

  history.undo();
  CHECK(history.currentState() == state);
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
  // The rotation is part of the name.
  click({"Trajectory Items Child Window", {1, "1.00:    120 deg"}});
  CHECK(selectedIndex() == 1);
  click({"Trajectory Items Child Window", {0, "0.00:    30 deg"}});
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
