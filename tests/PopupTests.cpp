#include "FakePlatform.hpp"
#include "ImGuiTestFixture.hpp"

#include <ThunderAuto/DocumentEditManager.hpp>
#include <ThunderAuto/Popups/LinkTrajectoryPointPopup.hpp>
#include <ThunderAuto/Popups/NewActionPopup.hpp>
#include <ThunderAuto/Popups/NewFieldPopup.hpp>
#include <catch2/catch_test_macros.hpp>
#include <fstream>

/**
 * Presents a single popup, without the rest of the app.
 */
class PopupTestFixture : public ImGuiTestFixture {
  HistoryManager m_history;

 protected:
  DocumentEditManager history{m_history};

  void openProjectState(const ThunderAutoProjectState& state) { m_history.reset(state); }

  bool canUndo() {
    const ThunderAutoProjectState state = history.currentState();
    history.undo();
    const bool didChange = !(history.currentState() == state);
    history.redo();
    return didChange;
  }

  void open(Popup& popup) {
    m_isOpen = true;
    setPresentFunc([this, &popup]() {
      if (m_isOpen) {
        ImGui::OpenPopup(popup.name());
        popup.present(&m_isOpen);
      }
    });
  }

  bool isOpen() const { return m_isOpen; }

 private:
  bool m_isOpen = false;
};

//
// New action
//

class NewActionPopupTestFixture : public PopupTestFixture {
 protected:
  NewActionPopup popup{history};

  NewActionPopupTestFixture() {
    ThunderAutoProjectState state;
    state.addAction("A", ThunderAutoAction(ThunderAutoActionType::COMMAND));
    state.addAction("Group", ThunderAutoAction(ThunderAutoActionType::SEQUENTIAL_ACTION_GROUP, {"A"}));
    openProjectState(state);
  }

  void typeName(const std::string& name) { type({"New Action", {"Action Name", "##Action Name"}}, name); }

  std::vector<std::string> groupActions() const {
    return history.currentState().getAction("Group").actionGroup();
  }
};

using Actions = std::vector<std::string>;

TEST_CASE_METHOD(NewActionPopupTestFixture, "NewActionPopup.CreatesAction", "[NewActionPopup]") {
  popup.prepareForOpen();
  open(popup);
  typeName("B");
  click({"New Action", {"Create"}});

  CHECK_FALSE(isOpen());
  CHECK(history.currentState().actions.contains("B"));
  CHECK(groupActions() == Actions{"A"});
}

TEST_CASE_METHOD(NewActionPopupTestFixture, "NewActionPopup.AddsActionToGroup", "[NewActionPopup]") {
  popup.prepareForOpen("Group");
  open(popup);
  typeName("B");
  click({"New Action", {"Create"}});

  CHECK_FALSE(isOpen());
  CHECK(history.currentState().actions.contains("B"));
  CHECK(groupActions() == Actions{"A", "B"});

  // Creating the action and adding it to the group is a single undo step.
  history.undo();
  CHECK_FALSE(history.currentState().actions.contains("B"));
  CHECK(groupActions() == Actions{"A"});
}

TEST_CASE_METHOD(NewActionPopupTestFixture, "NewActionPopup.CancelDoesNotChangeGroup", "[NewActionPopup]") {
  SECTION("First time") {}

  SECTION("After creating another action") {
    popup.prepareForOpen();
    open(popup);
    typeName("B");
    click({"New Action", {"Create"}});
    REQUIRE(history.currentState().actions.contains("B"));
  }

  const ThunderAutoProjectState state = history.currentState();

  popup.prepareForOpen("Group");
  open(popup);
  typeName("C");
  click({"New Action", {"Cancel"}});

  CHECK_FALSE(isOpen());
  CHECK(history.currentState() == state);
}

TEST_CASE_METHOD(NewActionPopupTestFixture, "NewActionPopup.CannotCreateCycle", "[NewActionPopup]") {
  const auto createGroupWithAction = [&](const std::string& actionName) {
    open(popup);
    typeName("B");
    click({"New Action", {"Type", "##Action Type"}});
    click({"##Combo_00", {ThunderAutoActionTypeToString(ThunderAutoActionType::CONCURRENT_ACTION_GROUP)}});
    click({"##Action Group", {actionName}});
    click({"New Action", {"Create"}});
  };

  SECTION("Adding to the same group") {
    popup.prepareForOpen("Group");
    createGroupWithAction("Group");
    CHECK(isOpen());
    CHECK_FALSE(history.currentState().actions.contains("B"));
  }

  SECTION("Adding to a different group") {
    popup.prepareForOpen("Group");
    createGroupWithAction("A");
    CHECK_FALSE(isOpen());
    CHECK(groupActions() == Actions{"A", "B"});
  }

  SECTION("Not adding to a group") {
    popup.prepareForOpen();
    createGroupWithAction("Group");
    CHECK_FALSE(isOpen());
    CHECK(history.currentState().getAction("B").actionGroup() == Actions{"Group"});
  }
}

TEST_CASE_METHOD(NewActionPopupTestFixture, "NewActionPopup.HandlesUndoWhileOpen", "[NewActionPopup]") {
  // Add another group and then undo that while the popup is going to use it.
  ThunderAutoProjectState state = history.currentState();
  state.addAction("Group2", ThunderAutoAction(ThunderAutoActionType::SEQUENTIAL_ACTION_GROUP, {"A"}));
  history.addState(state);

  popup.prepareForOpen("Group2");
  open(popup);
  click({"New Action", {"Type", "##Action Type"}});
  click({"##Combo_00", {ThunderAutoActionTypeToString(ThunderAutoActionType::CONCURRENT_ACTION_GROUP)}});
  click({"##Action Group", {"Group2"}});
  history.undo();
  typeName("B");
  click({"New Action", {"Create"}});

  CHECK_FALSE(isOpen());
  CHECK(history.currentState().getAction("B").actionGroup().empty());
}

//
// Link waypoint
//

class LinkTrajectoryPointPopupTestFixture : public PopupTestFixture {
 protected:
  LinkTrajectoryPointPopup popup{history};

  LinkTrajectoryPointPopupTestFixture() {
    using Waypoint = ThunderAutoTrajectorySkeletonWaypoint;
    const Waypoint::HeadingWeights weights(1.0, 1.0);

    Waypoint start(Point2d(1_m, 1_m), CanonicalAngle(0_deg), weights);
    start.setLinkName("Link 1");
    Waypoint end(Point2d(5_m, 1_m), CanonicalAngle(0_deg), weights);
    end.setLinkName("Link 2");

    ThunderAutoTrajectorySkeleton trajectory;
    trajectory.appendPoint(start);
    trajectory.appendPoint(end);

    ThunderAutoProjectState state;
    state.waypointLinks = {"Link 1", "Link 2"};
    state.trajectories["Trajectory"] = trajectory;
    state.editorState.view = ThunderAutoEditorState::View::TRAJECTORY;
    state.editorState.trajectoryEditorState.currentTrajectoryName = "Trajectory";
    state.editorState.trajectoryEditorState.trajectorySelection =
        ThunderAutoTrajectoryEditorState::TrajectorySelection::WAYPOINT;
    state.editorState.trajectoryEditorState.selectionIndex = 0;
    openProjectState(state);

    popup.prepareForOpen();
    open(popup);
  }

  void selectLink(const std::string& link) {
    click({"Link Trajectory Point", {"Link", "##link"}});
    click({"##Combo_00", {link}});
  }

  const ThunderAutoTrajectorySkeletonWaypoint& waypoint() const {
    return history.currentState().currentTrajectorySelectedWaypoint();
  }
};

TEST_CASE_METHOD(LinkTrajectoryPointPopupTestFixture,
                 "LinkTrajectoryPointPopup.NoneRemovesLink",
                 "[LinkTrajectoryPointPopup]") {
  selectLink("<none>");
  REQUIRE_NOTHROW(click({"Link Trajectory Point", {"Confirm"}}));

  CHECK_FALSE(isOpen());
  CHECK_FALSE(waypoint().isLinked());
  CHECK(waypoint().position() == Point2d(1_m, 1_m));

  history.undo();
  CHECK(waypoint().linkName() == "Link 1");
}

TEST_CASE_METHOD(LinkTrajectoryPointPopupTestFixture,
                 "LinkTrajectoryPointPopup.ChangesLink",
                 "[LinkTrajectoryPointPopup]") {
  selectLink("Link 2");
  click({"Link Trajectory Point", {"Confirm"}});

  // The waypoint moves to where the other waypoints with that link are.
  CHECK_FALSE(isOpen());
  CHECK(waypoint().linkName() == "Link 2");
  CHECK(waypoint().position() == Point2d(5_m, 1_m));
}

TEST_CASE_METHOD(LinkTrajectoryPointPopupTestFixture,
                 "LinkTrajectoryPointPopup.CancelKeepsLink",
                 "[LinkTrajectoryPointPopup]") {
  selectLink("<none>");
  click({"Link Trajectory Point", {"Cancel"}});

  CHECK_FALSE(isOpen());
  CHECK(waypoint().linkName() == "Link 1");
  CHECK_FALSE(canUndo());
}

//
// New field
//

TEST_CASE_METHOD(PopupTestFixture, "NewFieldPopup.ShowsErrorForInvalidImage", "[NewFieldPopup]") {
  const std::filesystem::path imagePath = GetTestOutputPath() / "NewFieldPopup.ppm";
  std::filesystem::remove(imagePath);

  NewFieldPopup popup;
  open(popup);
  type({"New Field", {"Field Image", "##Field Image Path"}}, imagePath.string());

  // The image doesn't exist, so the button is disabled.
  REQUIRE_NOTHROW(click({"New Field", {"Continue"}}));

  // Still on the same page after trying to use something that isn't an image.
  std::ofstream(imagePath) << "This is not an image";
  REQUIRE_NOTHROW(click({"New Field", {"Continue"}}));

  // Fixing the image is enough to be able to continue.
  std::ofstream(imagePath) << "P6 1 1 255\nRGB";
  click({"New Field", {"Continue"}});
  click({"New Field", {"Done"}});
  CHECK(popup.result() == NewFieldPopup::Result::CREATE);
  CHECK(popup.field().customImagePath() == imagePath);
}
