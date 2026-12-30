#pragma once

#include <ThunderAuto/AutoModeProblems.hpp>
#include <ThunderAuto/DocumentEditManager.hpp>
#include <ThunderAuto/Pages/Page.hpp>
#include <ThunderAuto/Pages/EditorPage.hpp>
#include <ThunderAuto/Popups/AddAutoModeStepPopup.hpp>
#include <ThunderLibCore/Auto/ThunderAutoProject.hpp>
#include <imgui_internal.h>

using namespace thunder::core;

class App;

class PropertiesPage : public Page {
 public:
  // What's shown in the list of trajectory items.
  enum class TrajectoryItemType {
    POINTS,
    ROTATIONS,
    ACTIONS,
  };

  // Something that's part of a trajectory, and how it's shown in the list.
  struct TrajectoryItem {
    ThunderAutoTrajectoryEditorState::TrajectorySelection selection;
    size_t selectionIndex;
    double position;
    std::string text;
    std::string pointName = "";  // Start, Stop, or End
    std::string linkName = "";
    bool isLocked = false;
  };

  /**
   * Get everything that's in one of the lists, sorted by position.
   */
  static std::vector<TrajectoryItem> GetTrajectoryItems(const ThunderAutoTrajectorySkeleton& skeleton,
                                                        TrajectoryItemType type);

 private:
  DocumentEditManager& m_history;

  EditorPage& m_editorPage;

  const ThunderAutoProjectSettings* m_settings = nullptr;

  AddAutoModeStepPopup m_addAutoModeStepPopup;

  // Edits the current auto mode, and returns whether anything was changed.
  using AutoModeEdit = std::function<bool(ThunderAutoProjectState&)>;

  // The steps can't be changed while they are being drawn, so changes are made afterwards.
  AutoModeEdit m_pendingAutoModeEdit;

  // Where to show that something would be dropped: a line between steps (no height), or a box around a
  // branch.
  std::optional<ImRect> m_autoModeDropPreview;

  // Trajectory steps that are displayed in the editor, which are numbered in this order.
  std::vector<ThunderAutoModeStepPath> m_displayedTrajectorySteps;

  // Everything that's wrong with the current auto mode.
  std::vector<AutoModeProblem> m_autoModeProblems;

  TrajectoryItemType m_trajectoryItemType = TrajectoryItemType::POINTS;

  // To notice when something else is selected in a trajectory, and scroll to it.
  ThunderAutoTrajectoryEditorState m_lastTrajectoryEditorState;
  bool m_isRevealingTrajectoryItem = false;

  // Whether to scroll to the selected step the next time that the steps are drawn.
  bool m_shouldRevealSelectedStep = false;
  bool m_isRevealingSelectedStep = false;

  // Height of everything below the list of steps.
  float m_autoModeFooterHeight = 0.f;

 public:
  PropertiesPage(DocumentEditManager& history, EditorPage& editorPage)
      : m_history(history), m_editorPage(editorPage), m_addAutoModeStepPopup(history) {}

  void setup(const ThunderAutoProjectSettings& settings) { m_settings = &settings; }

  const char* name() const noexcept override { return "Properties"; }

  void present(bool* running) override;

  enum class Event {
    NONE = 0,
    TRAJECTORY_POINT_LINK,
    TRAJECTORY_START_BEHAVIOR_LINK,
    TRAJECTORY_END_BEHAVIOR_LINK,
  };

  Event lastPresentEvent() const noexcept { return m_event; }

 private:
  void presentTrajectoryProperties(ThunderAutoProjectState& state);

  void presentTrajectoryItemList(ThunderAutoProjectState& state);
  void presentTrajectoryItems(const std::vector<TrajectoryItem>& items, ThunderAutoProjectState& state);

  // Returns whether anything other than the selection was changed.
  bool presentTrajectoryItem(const TrajectoryItem& item, ThunderAutoProjectState& state);

  void presentTrajectorySelectedItemProperties(ThunderAutoProjectState& state);

  void presentTrajectorySelectedPointProperties(ThunderAutoProjectState& state);

  bool presentPointPositionProperties(ThunderAutoTrajectorySkeletonWaypoint& point);
  bool presentPointHeadingProperties(ThunderAutoTrajectorySkeletonWaypoint& point, bool isEndPoint);
  bool presentPointWeightProperties(ThunderAutoTrajectorySkeletonWaypoint& point,
                                    bool showIncomingWeight,
                                    bool showOutgoingWeight);
  bool presentPointVelocityOverrideProperty(ThunderAutoTrajectorySkeletonWaypoint& point,
                                            bool isFirstPoint,
                                            bool isLastPoint,
                                            wpi::units::meters_per_second_t maxLinearVelocitySetting);
  bool presentPointStopProperty(ThunderAutoTrajectorySkeletonWaypoint& point);
  bool presentPointLinkProperty(ThunderAutoTrajectorySkeletonWaypoint& point);

  // Present some rotation property with the given name and get/set rotation functions.
  bool presentRotationProperty(const char* name,
                               std::function<CanonicalAngle()> getRotation,
                               std::function<void(CanonicalAngle)> setRotation);

  bool presentRotationSlider(const char* id,
                             std::function<CanonicalAngle()> getRotation,
                             std::function<void(CanonicalAngle)> setRotation);

  // Present a button to edit a link. Returns true if it was clicked.
  static bool presentLinkButton(const std::string& linkName);

  bool presentPointStopRotationProperty(ThunderAutoTrajectorySkeletonWaypoint& point);

  bool presentPointStopActionProperty(ThunderAutoTrajectorySkeletonWaypoint& point,
                                      const ThunderAutoProjectState& state);

  void presentTrajectorySelectedRotationProperties(ThunderAutoProjectState& state);
  void presentTrajectorySelectedActionProperties(ThunderAutoProjectState& state);

  void presentTrajectoryOtherProperties(ThunderAutoProjectState& state);
  void presentTrajectorySpeedConstraintProperties(ThunderAutoProjectState& state);

  void presentAutoModeProperties(ThunderAutoProjectState& state);

  void presentAutoModeStepList(ThunderAutoProjectState& state);

  // Draw a step and everything inside of it. Returns true if the step is a branch that is expanded.
  bool drawAutoModeStepTreeNode(const ThunderAutoModeStepPath& path,
                                std::unique_ptr<ThunderAutoModeStep>& step,
                                ThunderAutoProjectState& state);
  void drawAutoModeStepsTree(const ThunderAutoModeStepDirectoryPath& path,
                             std::list<std::unique_ptr<ThunderAutoModeStep>>& steps,
                             ThunderAutoProjectState& state);

  // Draw one of the branches of a branch step. Returns true if the button to display it in the editor was
  // clicked.
  bool drawAutoModeBranchTreeNode(const ThunderAutoModeStepDirectoryPath& path,
                                  std::list<std::unique_ptr<ThunderAutoModeStep>>& steps,
                                  bool isDisplayedInEditor,
                                  ThunderAutoProjectState& state);

  enum class AutoModeStepInsertMethod {
    BEFORE,
    AFTER,
    INTO,
  };

  struct AutoModeStepDropLocation {
    std::variant<ThunderAutoModeStepPath, ThunderAutoModeStepDirectoryPath> path;
    AutoModeStepInsertMethod method;
  };

  // Get the location at the end of a branch, or the end of the auto mode.
  static AutoModeStepDropLocation GetAutoModeStepDropLocationAtEnd(
      const ThunderAutoModeStepDirectoryPath& directoryPath,
      const std::list<std::unique_ptr<ThunderAutoModeStep>>& steps);

  // Whether moving a step to a location would change anything.
  static bool CanMoveAutoModeStep(const ThunderAutoModeStepPath& stepPath,
                                  const AutoModeStepDropLocation& location);

  // Accept a step, trajectory, or action that is being dragged over the current drag-and-drop target. Returns
  // true if it can be dropped here, in which case the caller has to set m_autoModeDropPreview.
  bool acceptAutoModeStepDrop(const AutoModeStepDropLocation& location);

  static std::vector<uint8_t> SerializeAutoModeStepPathForDragDrop(const ThunderAutoModeStepPath& path);
  static ThunderAutoModeStepPath DeserializeAutoModeStepPathFromDragDrop(void* data, size_t size);

  void presentAutoModeSelectedStepProperties(ThunderAutoProjectState& state);
  // Explain what's wrong with the selected step, and how it can be fixed.
  void presentAutoModeSelectedStepProblems(ThunderAutoProjectState& state);

  // Present buttons to fix a trajectory that doesn't start where the previous one ends. Returns the fixed
  // state if one was clicked.
  std::optional<ThunderAutoProjectState> presentAutoModeProblemFixes(const AutoModeProblem& problem,
                                                                     const ThunderAutoProjectState& state);

  // Mention problems inside of a step (or anywhere in the auto mode if not specified), with a button to
  // select the first one.
  void presentAutoModeProblemsInside(const std::optional<ThunderAutoModeStepPath>& stepPath,
                                     ThunderAutoProjectState& state);

  void presentAutoModeSelectedActionStepProperties(ThunderAutoModeActionStep& step,
                                                   ThunderAutoProjectState& state);
  void presentAutoModeSelectedTrajectoryStepProperties(ThunderAutoModeTrajectoryStep& step,
                                                       ThunderAutoProjectState& state);
  void presentAutoModeSelectedBoolBranchStepProperties(ThunderAutoModeBoolBranchStep& step,
                                                       ThunderAutoProjectState& state);
  void presentAutoModeSelectedSwitchBranchStepProperties(ThunderAutoModeSwitchBranchStep& step,
                                                         ThunderAutoProjectState& state);

  void presentAutoModeSpeedConstraintProperties(ThunderAutoProjectState& state);

  static bool presentActionProperty(const char* name,
                                    const char* tooltip,
                                    std::function<const std::string&()> getName,
                                    std::function<void(const std::string&)> setName,
                                    bool includeNoneOption,
                                    const ThunderAutoProjectState& state);

  static bool presentActionCombo(const char* id,
                                 std::function<const std::string&()> getName,
                                 std::function<void(const std::string&)> setName,
                                 bool includeNoneOption,
                                 const ThunderAutoProjectState& state);

  static bool presentTrajectoryProperty(const char* name,
                                        const char* tooltip,
                                        std::function<const std::string&()> getName,
                                        std::function<void(const std::string&)> setName,
                                        bool includeNoneOption,
                                        const ThunderAutoProjectState& state);

  static bool presentInputText(const char* id,
                               std::function<const std::string&()> getText,
                               std::function<void(const std::string&)> setText,
                               char* workingInputBuffer,
                               size_t workingInputBufferSize,
                               bool& isShowingInput);

  bool presentSlider(const char* id,
                     double& value,
                     float speed = 1.f,
                     const char* format = "%.2f",
                     bool* isFinished = nullptr);

  struct SliderPairItem {
    const char* label;
    const char* tooltip;
    const char* id;
    ImColor color;
    double& value;
  };

  // Present two sliders next to each other, with a small label on each one.
  bool presentSliderPair(const SliderPairItem& first,
                         const SliderPairItem& second,
                         float speed,
                         const char* format);

  static void presentColoredUnclickableButton(const char* label, ImVec2 size, const ImColor& color);

  static void presentSeparatorText(const char* text);

 private:
  Event m_event = Event::NONE;
};
