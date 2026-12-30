#include "FakePlatform.hpp"
#include "ImGuiTestFixture.hpp"

#include <ThunderAuto/App.hpp>
#include <ThunderAuto/TrajectoryHelper.hpp>
#include <IconsLucide.h>
#include <catch2/catch_test_macros.hpp>
#include <fstream>

/**
 * Runs the whole app with a project that has action "A" and action group "Group", which contains "A".
 */
class AppTestFixture : public ImGuiTestFixture {
 protected:
  App app;

  std::filesystem::path projectPath;

  AppTestFixture() {
    static int projectNumber = 0;
    projectPath = GetTestOutputPath() / ("Project" + std::to_string(projectNumber++)) / "Project.thunderauto";

    // Mostly the same as in main.cpp
    setPresentFunc([this]() {
      const ImGuiViewport* viewport = ImGui::GetMainViewport();
      ImGui::SetNextWindowPos(viewport->WorkPos);
      ImGui::SetNextWindowSize(viewport->WorkSize);
      ImGui::Begin("ThunderAuto", nullptr,
                   ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                       ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus);
      app.setupDockspace(ImGui::GetID("DockSpace"));
      app.present();
      ImGui::End();
    });
  }

  void openProject(bool autoSave = false,
                   const ThunderAutoFieldImage& fieldImage =
                       ThunderAutoFieldImage(ThunderAutoBuiltinFieldImage::FIELD_2026)) {
    ThunderAutoProjectSettings settings;
    settings.setProjectPath(projectPath);
    settings.fieldImage = fieldImage;
    settings.autoSave = autoSave;

    ThunderAutoProjectState state;
    state.trajectories["Trajectory"] = kDefaultNewTrajectory;
    state.editorState.view = ThunderAutoEditorState::View::TRAJECTORY;
    state.editorState.trajectoryEditorState.currentTrajectoryName = "Trajectory";
    state.addAction("A", ThunderAutoAction(ThunderAutoActionType::COMMAND));
    state.addAction("Group", ThunderAutoAction(ThunderAutoActionType::SEQUENTIAL_ACTION_GROUP, {"A"}));

    std::filesystem::create_directories(projectPath.parent_path());
    SaveThunderAutoProject(settings, state);

    app.openFromPath(projectPath);
    runFrames(3);
  }

  void clickFileMenuItem(const std::string& label) {
    click({"##MainMenuBar", {"##MenuBar", "File"}});
    click({"##Menu_00", {label}});
  }

  void createAction(const std::string& name) {
    click({"Actions", {"+ New Action"}});
    type({"New Action", {"Action Name", "##Action Name"}}, name);
    click({"New Action", {"Create"}});
    REQUIRE_FALSE(isWindowOpen("New Action"));
  }

  // Makes saving fail, because the directory that the project should be saved in is gone.
  void moveProjectDirectoryAway() {
    std::filesystem::rename(projectPath.parent_path(), projectPath.parent_path().string() + "_moved");
  }

  void moveProjectDirectoryBack() {
    std::filesystem::rename(projectPath.parent_path().string() + "_moved", projectPath.parent_path());
  }

  ThunderAutoProjectState loadState() const { return LoadThunderAutoProject(projectPath)->state(); }
};

TEST_CASE_METHOD(AppTestFixture, "App.ClosesWithoutChanges", "[App]") {
  openProject();
  app.close();
  runFrames();
  CHECK_FALSE(app.isRunning());
}

TEST_CASE_METHOD(AppTestFixture, "App.SavesChangesBeforeClosing", "[App]") {
  openProject();
  createAction("B");

  app.close();
  click({"Save Changes?", {"Yes"}});

  CHECK_FALSE(app.isRunning());
  CHECK(loadState().actions.contains("B"));
}

TEST_CASE_METHOD(AppTestFixture, "App.StaysOpenIfSavingBeforeClosingFails", "[App]") {
  openProject();
  createAction("B");
  moveProjectDirectoryAway();

  app.close();
  click({"Save Changes?", {"Yes"}});

  CHECK(app.isRunning());
  CHECK(isWindowOpen("Project Save Error"));
  click({"Project Save Error", {"Close"}});
  CHECK_FALSE(isWindowOpen("Project Save Error"));

  // The project is still open with all of its changes, so trying again works.
  moveProjectDirectoryBack();
  app.close();
  click({"Save Changes?", {"Yes"}});

  CHECK_FALSE(app.isRunning());
  CHECK(loadState().actions.contains("B"));
}

TEST_CASE_METHOD(AppTestFixture, "App.AutoSaves", "[App]") {
  openProject(true);
  createAction("B");
  runFrames(2);
  CHECK(loadState().actions.contains("B"));
}

TEST_CASE_METHOD(AppTestFixture, "App.FailedAutoSaveDoesNotBlockApp", "[App]") {
  openProject(true);
  moveProjectDirectoryAway();
  createAction("B");
  runFrames(3);

  // The error has to stay closed, so that it's possible to do something about it.
  REQUIRE(isWindowOpen("Project Save Error"));
  click({"Project Save Error", {"Close"}});
  runFrames(5);
  CHECK_FALSE(isWindowOpen("Project Save Error"));

  // Closing the app asks what to do instead of losing the changes.
  app.close();
  runFrames(3);
  CHECK(app.isRunning());
  moveProjectDirectoryBack();
  click({"Save Changes?", {"Yes"}});
  CHECK_FALSE(app.isRunning());
  CHECK(loadState().actions.contains("B"));
}

TEST_CASE_METHOD(AppTestFixture, "App.AddsNewActionToGroup", "[App]") {
  openProject();

  // Expand the group, then choose "+ New Action" from the list of actions to add.
  click({"Actions", {"Group"}});
  click({"Actions", {"Group", "Actions", "+ Add Action"}});
  click({"##Popup", {"##Group Add Action Combo"}});
  click({"##Combo_", {"+ New Action"}});
  REQUIRE(isWindowOpen("New Action"));

  SECTION("Create") {
    type({"New Action", {"Action Name", "##Action Name"}}, "B");
    click({"New Action", {"Create"}});

    app.close();
    click({"Save Changes?", {"Yes"}});
    CHECK(loadState().getAction("Group").actionGroup() == std::vector<std::string>{"A", "B"});
  }

  SECTION("Cancel") {
    click({"New Action", {"Cancel"}});

    // Nothing changed, so the app doesn't ask to save.
    app.close();
    runFrames(2);
    CHECK_FALSE(app.isRunning());
  }
}

TEST_CASE_METHOD(AppTestFixture, "App.OpensProjectWithoutFieldImage", "[App]") {
  const std::filesystem::path imagePath = projectPath.parent_path() / "field.png";
  const ThunderAutoFieldImage fieldImage(imagePath, Vec2(0.1, 0.1), Vec2(0.9, 0.9), Measurement2d(16_m, 8_m));

  SECTION("Missing") {}
  SECTION("Damaged") {
    std::filesystem::create_directories(imagePath.parent_path());
    std::ofstream(imagePath) << "This is not an image";
  }

  REQUIRE_NOTHROW(openProject(false, fieldImage));
  CHECK_FALSE(isWindowOpen("Project Open Error"));
  REQUIRE(isWindowOpen("Editor"));

  // Editing and saving still works, and doesn't forget about the image.
  createAction("B");
  app.close();
  click({"Save Changes?", {"Yes"}});
  CHECK_FALSE(app.isRunning());

  const auto project = LoadThunderAutoProject(projectPath);
  CHECK(project->state().actions.contains("B"));
  CHECK(project->settings().fieldImage == fieldImage);
}

TEST_CASE_METHOD(AppTestFixture, "App.RemembersAutoCSVExport", "[App]") {
  const std::string menuItem = ICON_LC_FILE_SPREADSHEET "  Auto CSV Export";
  auto isEnabled = [this]() { return LoadThunderAutoProject(projectPath)->settings().autoCSVExport; };

  openProject();
  clickFileMenuItem(menuItem);
  click({"CSV Export", {"Ok"}});
  clickFileMenuItem(ICON_LC_SAVE "  Save");
  REQUIRE(isEnabled());

  app.openFromPath(projectPath);
  runFrames(3);
  clickFileMenuItem(menuItem);

  app.close();
  click({"Save Changes?", {"Yes"}});
  CHECK_FALSE(isEnabled());
}
