#include <ThunderAuto/Popups/AddAutoModeStepPopup.hpp>

#include <ThunderAuto/Error.hpp>
#include <ThunderAuto/Logger.hpp>
#include <ThunderAuto/UISizes.hpp>
#include <ThunderLibCore/Math.hpp>
#include <IconsLucide.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_raii.h>
#include <spdlog/fmt/fmt.h>
#include <set>

static const char* const kPopupName = "Add Auto Mode Step";

void AddAutoModeStepPopup::open() noexcept {
  m_shouldOpen = true;
  m_directoryPath = std::nullopt;
}

void AddAutoModeStepPopup::openForBranch(ThunderAutoModeStepDirectoryPath directoryPath) noexcept {
  m_shouldOpen = true;
  m_directoryPath = std::move(directoryPath);
}

bool AddAutoModeStepPopup::present() {
  if (m_shouldOpen) {
    m_shouldOpen = false;
    m_searchBuffer[0] = '\0';
    ImGui::OpenPopup(kPopupName);
  }

  auto scopedPopup = ImGui::Scoped::Popup(kPopupName);
  if (!scopedPopup) {
    return false;
  }

  ThunderAutoProjectState state = m_history.currentState();

  Location location;
  try {
    location = findLocation(state);
  } catch (const ThunderError&) {
    // The branch can disappear while this popup is open, because undo still works.
    ImGui::CloseCurrentPopup();
    return false;
  }

  ImGui::TextDisabled("%s", describeLocation(state, location).c_str());

  if (ImGui::IsWindowAppearing()) {
    ImGui::SetKeyboardFocusHere();
  }

  ImGuiInputTextCallback callback = [](ImGuiInputTextCallbackData* data) -> int {
    // [a-zA-Z0-9_ ]
    if (data->EventFlag == ImGuiInputTextFlags_CallbackCharFilter) {
      return std::isalnum(data->EventChar) || data->EventChar == '_' || data->EventChar == ' ' ? 0 : 1;
    }
    return 0;
  };

  ImGui::SetNextItemWidth(GET_UISIZE(ADD_AUTO_MODE_STEP_POPUP_WIDTH));
  const bool isEnterPressed = ImGui::InputTextWithHint(
      "##Search", ICON_LC_SEARCH "  Search or name a new condition", m_searchBuffer, sizeof(m_searchBuffer),
      ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackCharFilter, callback);

  std::unique_ptr<ThunderAutoModeStep> step = presentStepList(state, location, isEnterPressed);
  if (!step) {
    return false;
  }

  ThunderAutoLogger::Info("Adding auto mode step at \"{}/{}\"",
                          ThunderAutoModeStepDirectoryPathToString(location.directoryPath),
                          location.stepIndex);

  if (location.stepIndex > 0) {
    state.currentAutoModeInsertStepAfterOther(location.directoryPath.step(location.stepIndex - 1),
                                              std::move(step));
  } else {
    // Steps are only added to the start if there aren't any others.
    state.currentAutoModeInsertStepInDirectory(location.directoryPath, std::move(step));
  }
  m_history.addState(state);

  ImGui::CloseCurrentPopup();
  return true;
}

AddAutoModeStepPopup::Location AddAutoModeStepPopup::findLocation(ThunderAutoProjectState& state) const {
  const std::optional<ThunderAutoModeStepPath>& selectedStepPath =
      state.editorState.autoModeEditorState.selectedStepPath;

  if (!m_directoryPath && selectedStepPath) {
    return Location{selectedStepPath->directoryPath(), selectedStepPath->stepIndex() + 1};
  }

  const ThunderAutoModeStepDirectoryPath directoryPath =
      m_directoryPath.value_or(ThunderAutoModeStepDirectoryPath{});
  return Location{directoryPath, state.currentAutoMode().findStepDirectoryAtPath(directoryPath).size()};
}

std::string AddAutoModeStepPopup::describeLocation(ThunderAutoProjectState& state,
                                                   const Location& location) const {
  if (m_directoryPath) {
    return fmt::format("Add to the end of {}", GetAutoModeBranchLabel(m_directoryPath->path().back()));
  }
  if (location.stepIndex == 0) {
    return "Add the first step";
  }

  const ThunderAutoModeStep& previousStep = state.currentAutoMode().getStepAtPath(
      location.directoryPath.step(static_cast<int>(location.stepIndex) - 1));
  const std::string& name = GetAutoModeStepItemName(previousStep);
  return fmt::format("Add after {}", name.empty() ? "<none>" : name);
}

/**
 * Find where the robot will be right before a step runs, or std::nullopt if it isn't known.
 */
static std::optional<wpi::math::Pose2d> FindPoseBeforeStep(
    const ThunderAutoModeStepTrajectoryBehaviorTreeNode& behaviorTree,
    const ThunderAutoModeStepDirectoryPath& directoryPath,
    size_t stepIndex) {
  using enum ThunderAutoModeStepDirectoryPath::Node::Type;

  std::optional<wpi::math::Pose2d> pose;

  const ThunderAutoModeStepTrajectoryBehaviorTreeNode* directory = &behaviorTree;
  for (const ThunderAutoModeStepDirectoryPath::Node& node : directoryPath.path()) {
    if (node.stepIndex > 0) {
      pose = directory->childrenVec.at(node.stepIndex - 1).behavior.endPose;
    }

    const ThunderAutoModeStepTrajectoryBehaviorTreeNode& step = directory->childrenVec.at(node.stepIndex);
    switch (node.directoryType) {
      case BOOL_TRUE:
        directory = &step.childrenMap.at(true);
        break;
      case BOOL_ELSE:
        directory = &step.childrenMap.at(false);
        break;
      case SWITCH_CASE:
        directory = &step.childrenMap.at(node.caseBranchValue);
        break;
      case SWITCH_DEFAULT:
        directory = &step.childrenVec.at(0);
        break;
      default:
        ThunderAutoUnreachable("Invalid auto mode step directory type");
    }
  }

  if (stepIndex > 0) {
    pose = directory->childrenVec.at(stepIndex - 1).behavior.endPose;
  }
  return pose;
}

/**
 * Find the names of all conditions that are used by a sequence of steps.
 */
static void FindConditionNames(const ThunderAutoMode::StepDirectory& steps,
                               std::set<std::string>& boolConditions,
                               std::set<std::string>& switchConditions) {
  for (const std::unique_ptr<ThunderAutoModeStep>& step : steps) {
    if (step->type() == ThunderAutoModeStepType::BRANCH_BOOL) {
      const auto& branchStep = static_cast<const ThunderAutoModeBoolBranchStep&>(*step);
      boolConditions.insert(branchStep.conditionName);
      FindConditionNames(branchStep.trueBranch, boolConditions, switchConditions);
      FindConditionNames(branchStep.elseBranch, boolConditions, switchConditions);

    } else if (step->type() == ThunderAutoModeStepType::BRANCH_SWITCH) {
      const auto& branchStep = static_cast<const ThunderAutoModeSwitchBranchStep&>(*step);
      switchConditions.insert(branchStep.conditionName);
      for (const auto& [caseValue, caseBranch] : branchStep.caseBranches) {
        FindConditionNames(caseBranch, boolConditions, switchConditions);
      }
      FindConditionNames(branchStep.defaultBranch, boolConditions, switchConditions);
    }
  }
}

std::unique_ptr<ThunderAutoModeStep> AddAutoModeStepPopup::presentStepList(
    const ThunderAutoProjectState& state,
    const Location& location,
    bool addFirstMatch) const {
  std::string search = m_searchBuffer;
  search.erase(0, search.find_first_not_of(' '));
  search.erase(search.find_last_not_of(' ') + 1);

  // Find everything that could be added.

  const ThunderAutoMode& autoMode =
      state.autoModes.at(state.editorState.autoModeEditorState.currentAutoModeName);
  const std::optional<wpi::math::Pose2d> previousPose = FindPoseBeforeStep(
      autoMode.getTrajectoryBehaviorTree(state.trajectories), location.directoryPath, location.stepIndex);

  std::vector<std::string> continuingTrajectories, otherTrajectories;
  for (const auto& [name, trajectory] : state.trajectories) {
    ThunderAutoModeTrajectoryStep trajectoryStep;
    trajectoryStep.trajectoryName = name;
    const std::optional<wpi::math::Pose2d> startPose =
        trajectoryStep.getTrajectoryBehavior(std::nullopt, state.trajectories).startPose;

    const bool isContinuing = previousPose && Pose2dEquals(startPose, previousPose);
    (isContinuing ? continuingTrajectories : otherTrajectories).push_back(name);
  }

  std::set<std::string> boolConditions, switchConditions;
  for (const auto& [name, mode] : state.autoModes) {
    FindConditionNames(mode.steps, boolConditions, switchConditions);
  }

  // Present everything that matches the search.

  auto scopedChildWindow = ImGui::Scoped::ChildWindow(
      "Steps",
      ImVec2(GET_UISIZE(ADD_AUTO_MODE_STEP_POPUP_WIDTH), GET_UISIZE(ADD_AUTO_MODE_STEP_POPUP_LIST_HEIGHT)));

  std::unique_ptr<ThunderAutoModeStep> newStep;
  bool isFirstMatch = true;

  auto presentItems = [&](const char* title, ThunderAutoModeStepType type, const auto& names) {
    auto scopedID = ImGui::Scoped::ID(title);

    bool isTitlePresented = false;
    for (const std::string& name : names) {
      const bool isMatch =
          search.empty() || ImStristr(name.c_str(), nullptr, search.c_str(), nullptr) != nullptr;
      if (name.empty() || !isMatch) {
        continue;
      }
      if (!isTitlePresented) {
        ImGui::TextDisabled("%s", title);
        isTitlePresented = true;
      }

      // Highlight what will be added by pressing enter.
      const bool isHighlighted = isFirstMatch && !search.empty();
      isFirstMatch = false;

      const std::string label = fmt::format("{}  {}", GetAutoModeStepIcon(type), name);
      if (ImGui::Selectable(label.c_str(), isHighlighted) || (isHighlighted && addFirstMatch)) {
        newStep = MakeAutoModeStep(type, name);
      }
    }
    if (isTitlePresented) {
      ImGui::Spacing();
    }
  };

  using enum ThunderAutoModeStepType;

  presentItems("Trajectories that start here", TRAJECTORY, continuingTrajectories);
  presentItems(continuingTrajectories.empty() ? "Trajectories" : "Other trajectories", TRAJECTORY,
               otherTrajectories);
  presentItems("Actions", ACTION, state.actionsOrder);
  presentItems("Boolean conditions", BRANCH_BOOL, boolConditions);
  presentItems("Switch conditions", BRANCH_SWITCH, switchConditions);

  // New conditions are named by whatever was typed.

  auto presentNewCondition = [&](const char* title, ThunderAutoModeStepType type,
                                 const std::set<std::string>& existingNames) {
    if (existingNames.contains(search)) {
      return;
    }
    const std::string label = search.empty() ? fmt::format(ICON_LC_PLUS "  {}", title)
                                             : fmt::format(ICON_LC_PLUS "  {} \"{}\"", title, search);

    auto scopedID = ImGui::Scoped::ID(title);
    auto scopedDisabled = ImGui::Scoped::Disabled(search.empty());
    if (ImGui::Selectable((label + "###New Condition").c_str())) {
      newStep = MakeAutoModeStep(type, search);
    }
    if (search.empty() &&
        ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal | ImGuiHoveredFlags_AllowWhenDisabled)) {
      ImGui::SetTooltip("Type a name for the condition first");
    }
  };

  ImGui::TextDisabled("New condition");
  presentNewCondition("Boolean", BRANCH_BOOL, boolConditions);
  presentNewCondition("Switch", BRANCH_SWITCH, switchConditions);

  return newStep;
}

std::unique_ptr<ThunderAutoModeStep> MakeAutoModeStep(ThunderAutoModeStepType type, const std::string& name) {
  switch (type) {
    using enum ThunderAutoModeStepType;
    case ACTION: {
      auto step = std::make_unique<ThunderAutoModeActionStep>();
      step->actionName = name;
      return step;
    }
    case TRAJECTORY: {
      auto step = std::make_unique<ThunderAutoModeTrajectoryStep>();
      step->trajectoryName = name;
      return step;
    }
    case BRANCH_BOOL: {
      auto step = std::make_unique<ThunderAutoModeBoolBranchStep>();
      step->conditionName = name;
      return step;
    }
    case BRANCH_SWITCH: {
      auto step = std::make_unique<ThunderAutoModeSwitchBranchStep>();
      step->conditionName = name;
      return step;
    }
    default:
      ThunderAutoUnreachable("Invalid auto mode step type");
  }
}

std::string GetAutoModeBranchLabel(const ThunderAutoModeStepDirectoryPath::Node& branch) {
  switch (branch.directoryType) {
    using enum ThunderAutoModeStepDirectoryPath::Node::Type;
    case BOOL_TRUE:
      return "TRUE";
    case BOOL_ELSE:
      return "FALSE";
    case SWITCH_CASE:
      return fmt::format("CASE {}", branch.caseBranchValue);
    case SWITCH_DEFAULT:
      return "DEFAULT";
    default:
      ThunderAutoUnreachable("Invalid auto mode step directory type");
  }
}

const std::string& GetAutoModeStepItemName(const ThunderAutoModeStep& step) {
  switch (step.type()) {
    using enum ThunderAutoModeStepType;
    case ACTION:
      return static_cast<const ThunderAutoModeActionStep&>(step).actionName;
    case TRAJECTORY:
      return static_cast<const ThunderAutoModeTrajectoryStep&>(step).trajectoryName;
    case BRANCH_BOOL:
      return static_cast<const ThunderAutoModeBoolBranchStep&>(step).conditionName;
    case BRANCH_SWITCH:
      return static_cast<const ThunderAutoModeSwitchBranchStep&>(step).conditionName;
    default:
      ThunderAutoUnreachable("Invalid auto mode step type");
  }
}

const char* GetAutoModeStepIcon(ThunderAutoModeStepType type) {
  switch (type) {
    using enum ThunderAutoModeStepType;
    case ACTION:
      return ICON_LC_PAPERCLIP;
    case TRAJECTORY:
      return ICON_LC_ROUTE;
    case BRANCH_BOOL:
      return ICON_LC_TOGGLE_RIGHT;
    case BRANCH_SWITCH:
      return ICON_LC_LIST_ORDERED;
    default:
      ThunderAutoUnreachable("Invalid auto mode step type");
  }
}
