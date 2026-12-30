#include <ThunderAuto/Pages/PropertiesPage.hpp>

#include <ThunderAuto/AutoModeProblems.hpp>
#include <ThunderAuto/ImGuiScopedField.hpp>
#include <ThunderAuto/FontLibrary.hpp>
#include <ThunderAuto/ColorPalette.hpp>
#include <ThunderAuto/Platform/Platform.hpp>
#include <ThunderAuto/App.hpp>
#include <ThunderLibCore/Math.hpp>
#include <IconsLucide.h>
#include <imgui_raii.h>
#include <imgui_internal.h>
#include <spdlog/fmt/fmt.h>
#include <spdlog/fmt/ranges.h>
#include <limits>

static const ImU32 kWarningTextColor = IM_COL32(255, 242, 0, 255);

static const float kFieldPositionSliderSpeed = 0.1f;
static const float kAngleSliderSpeed = 1.f;
static const float kVelocitySliderSpeed = 0.025f;
static const float kTrajectoryPositionSliderSpeed = 0.025f;

void PropertiesPage::present(bool* running) {
  m_event = Event::NONE;

  ImGui::SetNextWindowSize(
      ImVec2(GET_UISIZE(PROPERTIES_PAGE_START_WIDTH), GET_UISIZE(PROPERTIES_PAGE_START_HEIGHT)),
      ImGuiCond_FirstUseEver);
  ImGui::Scoped scopedWindow = ImGui::Scoped::Window(name(), running);
  if (!scopedWindow || (running && !*running))
    return;

  ThunderAutoProjectState state = m_history.currentState();

  ThunderAutoEditorState& editorState = state.editorState;
  switch (editorState.view) {
    using enum ThunderAutoEditorState::View;
    case TRAJECTORY:
      presentTrajectoryProperties(state);
      break;
    case AUTO_MODE:
      presentAutoModeProperties(state);
      break;
    case NONE:
      break;
    default:
      ThunderAutoUnreachable("Unknown editor view");
  }
}

void PropertiesPage::presentTrajectoryProperties(ThunderAutoProjectState& state) {
  ThunderAutoTrajectoryEditorState& editorState = state.editorState.trajectoryEditorState;
  if (editorState.currentTrajectoryName.empty())
    return;

  presentTrajectoryItemList(state);
  presentTrajectorySelectedItemProperties(state);
  presentTrajectoryOtherProperties(state);
  presentTrajectorySpeedConstraintProperties(state);
}

void PropertiesPage::presentTrajectoryItemList(ThunderAutoProjectState& state) {
  presentSeparatorText("Trajectory Items");

  auto scopedID = ImGui::Scoped::ID("Trajectory Items List");

  if (auto scopedTabBar = ImGui::Scoped::TabBar("TrajectoryItems")) {
    const char* const childWindowName = "Trajectory Items Child Window";

    ThunderAutoTrajectoryEditorState& editorState = state.editorState.trajectoryEditorState;
    ThunderAutoTrajectorySkeleton& skeleton = state.currentTrajectory();

    // Don't push id on tabs so that child window is the same for all tabs (user can change the size of one,
    // changes it for all).

    if (auto scopedTabItem = ImGui::Scoped::TabItem("Points", nullptr, ImGuiTabItemFlags_NoPushId)) {
      auto scopedChildWindow = ImGui::Scoped::ChildWindow(
          childWindowName,
          ImVec2(0.f, GET_UISIZE(PROPERTIES_PAGE_TRAJECTORY_ITEM_LIST_CHILD_WINDOW_START_SIZE_Y)),
          ImGuiChildFlags_ResizeY | ImGuiChildFlags_Borders);
      auto scopedPadding =
          ImGui::Scoped::StyleVarY(ImGuiStyleVar_ItemSpacing, GET_UISIZE(SELECTABLE_LIST_ITEM_SPACING_Y));

      size_t pointIndex = 0;
      for (auto pointIt = skeleton.begin(); pointIt != skeleton.end(); pointIt++, pointIndex++) {
        auto scopedID = ImGui::Scoped::ID(pointIndex);

        std::string selectableTitle = fmt::format("{}:    ({:.2f} m, {:.2f} m)", pointIndex,
                                                  pointIt->position().x(), pointIt->position().y());

        const bool isPointLinked = pointIt->isLinked();

        if (isPointLinked) {
          selectableTitle += fmt::format("  {}  {}", ICON_LC_ARROW_RIGHT, pointIt->linkName());
        }
        if (pointIndex == 0 && skeleton.hasStartBehaviorLink()) {
          selectableTitle +=
              fmt::format("  {}  {}", ICON_LC_ARROW_RIGHT_TO_LINE, skeleton.startBehaviorLinkName());
        } else if (pointIndex == skeleton.numPoints() - 1 && skeleton.hasEndBehaviorLink()) {
          selectableTitle +=
              fmt::format("  {}  {}", ICON_LC_ARROW_RIGHT_TO_LINE, skeleton.endBehaviorLinkName());
        }

        const bool isPointSelected = (editorState.trajectorySelection ==
                                      ThunderAutoTrajectoryEditorState::TrajectorySelection::WAYPOINT) &&
                                     (editorState.selectionIndex == pointIndex);

        if (ImGui::Selectable(selectableTitle.c_str(), isPointSelected, ImGuiSelectableFlags_AllowOverlap)) {
          editorState.trajectorySelection = ThunderAutoTrajectoryEditorState::TrajectorySelection::WAYPOINT;
          editorState.selectionIndex = pointIndex;
          m_history.addState(state, false);
        }

        const bool isPointLocked = pointIt->isEditorLocked();

        // Right-click the point.
        if (auto scopedContextMenu = ImGui::Scoped::PopupContextItem()) {
          if (!isPointSelected) {
            editorState.trajectorySelection = ThunderAutoTrajectoryEditorState::TrajectorySelection::WAYPOINT;
            editorState.selectionIndex = pointIndex;
            m_history.addState(state, false);
          }

          {
            auto scopedDisabled = ImGui::Scoped::Disabled(skeleton.numPoints() <= 2);

            if (ImGui::MenuItem(ICON_LC_TRASH "  Delete Point")) {
              state.currentTrajectoryDeleteSelectedItem();
              m_history.addState(state);
              break;
            }
          }

          if (isPointLinked) {
            if (ImGui::MenuItem(ICON_LC_LINK "  Edit Link")) {
              m_event = Event::TRAJECTORY_POINT_LINK;
            }
            if (ImGui::MenuItem(ICON_LC_UNLINK "  Remove Link")) {
              pointIt->removeLink();
              m_history.addState(state);
            }
          } else {
            if (ImGui::MenuItem(ICON_LC_LINK "  Link")) {
              m_event = Event::TRAJECTORY_POINT_LINK;
            }
          }

          const char* lockedMenuItemText =
              isPointLocked ? ICON_LC_LOCK_OPEN "  Unlock in Editor" : ICON_LC_LOCK "  Lock in Editor";
          if (ImGui::MenuItem(lockedMenuItemText)) {
            state.currentTrajectoryToggleEditorLockedForSelectedItem();
            m_history.addState(state);
          }
        }

        if (isPointLocked) {
          ImGui::SameLine();

          const ImGuiStyle& style = ImGui::GetStyle();
          const float lockedButtonWidthNeeded = ImGui::CalcTextSize(ICON_LC_LOCK).x + style.ItemSpacing.x;
          const float lockedButtonCursorOffset = ImGui::GetContentRegionAvail().x - lockedButtonWidthNeeded;
          if (lockedButtonCursorOffset > 0) {
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + lockedButtonCursorOffset);
          }

          auto scopedButtonColor = ImGui::Scoped::StyleColor(ImGuiCol_Button, 0);
          auto scopedButtonHoveredColor = ImGui::Scoped::StyleColor(ImGuiCol_ButtonHovered, 0);
          auto scopedButtonActiveColor = ImGui::Scoped::StyleColor(ImGuiCol_ButtonActive, 0);

          if (ImGui::SmallButton(ICON_LC_LOCK)) {
            if (!isPointSelected) {
              editorState.trajectorySelection =
                  ThunderAutoTrajectoryEditorState::TrajectorySelection::WAYPOINT;
              editorState.selectionIndex = pointIndex;
              m_history.addState(state, false);
            }

            state.currentTrajectoryToggleEditorLockedForSelectedItem();
            m_history.addState(state);
          }
          if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) {
            ImGui::SetTooltip("Unlock in Editor");
          }
        }
      }
    }
    if (auto scopedTabItem = ImGui::Scoped::TabItem("Rotations", nullptr, ImGuiTabItemFlags_NoPushId)) {
      auto scopedChildWindow = ImGui::Scoped::ChildWindow(
          childWindowName,
          ImVec2(0.f, GET_UISIZE(PROPERTIES_PAGE_TRAJECTORY_ITEM_LIST_CHILD_WINDOW_START_SIZE_Y)),
          ImGuiChildFlags_ResizeY | ImGuiChildFlags_Borders);
      auto scopedPadding =
          ImGui::Scoped::StyleVarY(ImGuiStyleVar_ItemSpacing, GET_UISIZE(SELECTABLE_LIST_ITEM_SPACING_Y));

      std::map<ThunderAutoTrajectoryPosition, TrajectoryItemSelection<CanonicalAngle>> rotations =
          GetAllRotationSelections(skeleton);

      size_t i = 0;
      for (const auto& [position, selection] : rotations) {
        auto scopedID = ImGui::Scoped::ID(i);

        const CanonicalAngle& angle = selection.item;
        std::string selectableTitle =
            fmt::format("{:.2f}:    {:.0f} deg", (double)position, angle.degrees().value());

        if (i == 0 && skeleton.hasStartBehaviorLink()) {
          selectableTitle +=
              fmt::format("  {}  {}", ICON_LC_ARROW_RIGHT_TO_LINE, skeleton.startBehaviorLinkName());
        } else if (i == rotations.size() - 1 && skeleton.hasEndBehaviorLink()) {
          selectableTitle +=
              fmt::format("  {}  {}", ICON_LC_ARROW_RIGHT_TO_LINE, skeleton.endBehaviorLinkName());
        }

        i++;

        const bool isRotationSelected = (editorState.trajectorySelection == selection.trajectorySelection) &&
                                        (editorState.selectionIndex == selection.selectionIndex);

        if (ImGui::Selectable(selectableTitle.c_str(), isRotationSelected,
                              ImGuiSelectableFlags_AllowOverlap)) {
          editorState.trajectorySelection = selection.trajectorySelection;
          editorState.selectionIndex = selection.selectionIndex;
          m_history.addState(state, false);
        }

        // Right-click the rotation.
        if (auto scopedContextMenu = ImGui::Scoped::PopupContextItem()) {
          if (!isRotationSelected) {
            editorState.trajectorySelection = selection.trajectorySelection;
            editorState.selectionIndex = selection.selectionIndex;
            m_history.addState(state, false);
          }

          const std::string deleteMenuItemText = fmt::format(
              "{}  Delete {}", ICON_LC_TRASH, TrajectorySelectionToString(selection.trajectorySelection));

          if (ImGui::MenuItem(deleteMenuItemText.c_str())) {
            state.currentTrajectoryDeleteSelectedItem();
            m_history.addState(state);
            break;
          }

          const bool locked = selection.editorLocked;
          const char* lockedMenuItemText =
              locked ? ICON_LC_LOCK_OPEN "  Unlock in Editor" : ICON_LC_LOCK "  Lock in Editor";
          if (ImGui::MenuItem(lockedMenuItemText)) {
            state.currentTrajectoryToggleEditorLockedForSelectedItem();
            m_history.addState(state);
          }
        }

        if (selection.editorLocked) {
          ImGui::SameLine();

          const ImGuiStyle& style = ImGui::GetStyle();
          const float lockedButtonWidthNeeded = ImGui::CalcTextSize(ICON_LC_LOCK).x + style.ItemSpacing.x;
          const float lockedButtonCursorOffset = ImGui::GetContentRegionAvail().x - lockedButtonWidthNeeded;
          if (lockedButtonCursorOffset > 0) {
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + lockedButtonCursorOffset);
          }

          auto scopedButtonColor = ImGui::Scoped::StyleColor(ImGuiCol_Button, 0);
          auto scopedButtonHoveredColor = ImGui::Scoped::StyleColor(ImGuiCol_ButtonHovered, 0);
          auto scopedButtonActiveColor = ImGui::Scoped::StyleColor(ImGuiCol_ButtonActive, 0);

          if (ImGui::SmallButton(ICON_LC_LOCK)) {
            if (!isRotationSelected) {
              editorState.trajectorySelection = selection.trajectorySelection;
              editorState.selectionIndex = selection.selectionIndex;
              m_history.addState(state, false);
            }

            state.currentTrajectoryToggleEditorLockedForSelectedItem();
            m_history.addState(state);
          }
          if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) {
            ImGui::SetTooltip("Unlock in Editor");
          }
        }
      }
    }
    if (auto scopedTabItem = ImGui::Scoped::TabItem("Actions", nullptr, ImGuiTabItemFlags_NoPushId)) {
      auto scopedChildWindow = ImGui::Scoped::ChildWindow(
          childWindowName,
          ImVec2(0.f, GET_UISIZE(PROPERTIES_PAGE_TRAJECTORY_ITEM_LIST_CHILD_WINDOW_START_SIZE_Y)),
          ImGuiChildFlags_ResizeY | ImGuiChildFlags_Borders);
      auto scopedPadding =
          ImGui::Scoped::StyleVarY(ImGuiStyleVar_ItemSpacing, GET_UISIZE(SELECTABLE_LIST_ITEM_SPACING_Y));

      std::multimap<ThunderAutoTrajectoryPosition, TrajectoryItemSelection<std::string>> actions =
          GetAllActionSelections(skeleton);

      for (const auto& [position, selection] : actions) {
        const std::string& action = selection.item;
        std::string selectableTitle = fmt::format("{:.2f}:    {}", (double)position, action);

        const bool isActionSelected = (editorState.trajectorySelection == selection.trajectorySelection) &&
                                      (editorState.selectionIndex == selection.selectionIndex);

        if (ImGui::Selectable(selectableTitle.c_str(), isActionSelected, ImGuiSelectableFlags_AllowOverlap)) {
          editorState.trajectorySelection = selection.trajectorySelection;
          editorState.selectionIndex = selection.selectionIndex;
          m_history.addState(state, false);
        }

        const bool isFirstPoint = (selection.trajectorySelection ==
                                   ThunderAutoTrajectoryEditorState::TrajectorySelection::WAYPOINT) &&
                                  (selection.selectionIndex == 0);
        const bool isLastPoint = (selection.trajectorySelection ==
                                  ThunderAutoTrajectoryEditorState::TrajectorySelection::WAYPOINT) &&
                                 (selection.selectionIndex == skeleton.numPoints() - 1);

        if (!isFirstPoint && !isLastPoint) {
          // Right-click the action.
          if (auto scopedContextMenu = ImGui::Scoped::PopupContextItem()) {
            if (!isActionSelected) {
              editorState.trajectorySelection = selection.trajectorySelection;
              editorState.selectionIndex = selection.selectionIndex;
              m_history.addState(state, false);
            }

            const std::string deleteMenuItemText = fmt::format(
                "{}  Delete {}", ICON_LC_TRASH, TrajectorySelectionToString(selection.trajectorySelection));

            if (ImGui::MenuItem(deleteMenuItemText.c_str())) {
              state.currentTrajectoryDeleteSelectedItem();
              m_history.addState(state);
              break;
            }

            const bool locked = selection.editorLocked;
            const char* lockedMenuItemText =
                locked ? ICON_LC_LOCK_OPEN "  Unlock in Editor" : ICON_LC_LOCK "  Lock in Editor";
            if (ImGui::MenuItem(lockedMenuItemText)) {
              state.currentTrajectoryToggleEditorLockedForSelectedItem();
              m_history.addState(state);
            }
          }

          if (selection.editorLocked) {
            ImGui::SameLine();

            const ImGuiStyle& style = ImGui::GetStyle();
            const float lockedButtonWidthNeeded = ImGui::CalcTextSize(ICON_LC_LOCK).x + style.ItemSpacing.x;
            const float lockedButtonCursorOffset = ImGui::GetContentRegionAvail().x - lockedButtonWidthNeeded;
            if (lockedButtonCursorOffset > 0) {
              ImGui::SetCursorPosX(ImGui::GetCursorPosX() + lockedButtonCursorOffset);
            }

            auto scopedButtonColor = ImGui::Scoped::StyleColor(ImGuiCol_Button, 0);
            auto scopedButtonHoveredColor = ImGui::Scoped::StyleColor(ImGuiCol_ButtonHovered, 0);
            auto scopedButtonActiveColor = ImGui::Scoped::StyleColor(ImGuiCol_ButtonActive, 0);

            if (ImGui::SmallButton(ICON_LC_LOCK)) {
              if (!isActionSelected) {
                editorState.trajectorySelection = selection.trajectorySelection;
                editorState.selectionIndex = selection.selectionIndex;
                m_history.addState(state, false);
              }

              state.currentTrajectoryToggleEditorLockedForSelectedItem();
              m_history.addState(state);
            }
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) {
              ImGui::SetTooltip("Unlock in Editor");
            }
          }
        }
      }
    }
  }

  ImGui::Spacing();
}

void PropertiesPage::presentTrajectorySelectedItemProperties(ThunderAutoProjectState& state) {
  ThunderAutoTrajectoryEditorState& editorState = state.editorState.trajectoryEditorState;

  presentSeparatorText("Selected Trajectory Item");

  auto scopedID = ImGui::Scoped::ID("Selected Trajectory Item Properties");

  switch (editorState.trajectorySelection) {
    using enum ThunderAutoTrajectoryEditorState::TrajectorySelection;
    case NONE:
      ImGui::Text("No item selected");
      break;
    case WAYPOINT:
      presentTrajectorySelectedPointProperties(state);
      break;
    case ROTATION:
      presentTrajectorySelectedRotationProperties(state);
      break;
    case ACTION:
      presentTrajectorySelectedActionProperties(state);
      break;
    default:
      ThunderAutoUnreachable("Invalid trajectory selection");
  }
}

void PropertiesPage::presentTrajectorySelectedPointProperties(ThunderAutoProjectState& state) {
  ThunderAutoTrajectorySkeleton& skeleton = state.currentTrajectory();
  ThunderAutoTrajectoryEditorState& editorState = state.editorState.trajectoryEditorState;

  const bool isFirstPoint = (editorState.selectionIndex == 0);
  const bool isLastPoint = (editorState.selectionIndex == skeleton.numPoints() - 1);
  ThunderAutoAssert(!(isFirstPoint && isLastPoint));

  ThunderAutoTrajectorySkeletonWaypoint& point = skeleton.getPoint(editorState.selectionIndex);

  bool changed = false;

  // Position
  bool positionChanged = presentPointPositionProperties(point);
  if (positionChanged) {
    changed = true;
    state.trajectoryUpdateAllLinkedWaypointPositionsFromSelectedWaypoint();
  }

  ImGui::Separator();

  // Heading
  changed |= presentPointHeadingProperties(point, isFirstPoint || isLastPoint);

  const bool showIncomingWeights = !isFirstPoint;
  const bool showOutgoingWeights = !isLastPoint;

  // Heading weights.
  changed |= presentPointWeightProperties(point, showIncomingWeights, showOutgoingWeights);

  ImGui::Separator();

  // Max velocity override.
  changed |= presentPointVelocityOverrideProperty(point, isFirstPoint, isLastPoint,
                                                  skeleton.settings().maxLinearVelocity);

  if (!isFirstPoint && !isLastPoint && point.isStopped()) {
    changed |= presentPointStopRotationProperty(point);
    changed |= presentPointStopActionProperty(point, state);
  }

  ImGui::Separator();

  // Link.
  changed |= presentPointLinkProperty(point);

  if (changed) {
    m_history.addState(state);
  }
}

bool PropertiesPage::presentPointPositionProperties(ThunderAutoTrajectorySkeletonWaypoint& point) {
  Point2d position = point.position();

  double x = position.x();
  double y = position.y();

  bool changed = false;
  {
    auto scopedField = ImGui::ScopedField::Builder("Position").build();
    auto scopedSpacingX = ImGui::Scoped::StyleVarX(ImGuiStyleVar_ItemSpacing, 0.f);

    const float lineHeight = ImGui::GetStyle().FontSizeBase + GImGui->Style.FramePadding.y * 2.0f;
    const float sliderWidth = (ImGui::GetContentRegionAvail().x - lineHeight * 2.f) / 2.f;

    const ImVec2 buttonSize = {lineHeight + 3.f, lineHeight};

    presentColoredUnclickableButton("X", buttonSize, ThunderAutoColorPalette::kRed);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) {
      ImGui::SetTooltip("X Position");
    }

    ImGui::SameLine();

    ImGui::SetNextItemWidth(sliderWidth);
    changed |= presentSlider("##X Position", x, kFieldPositionSliderSpeed, "%.2f m");

    ImGui::SameLine();

    presentColoredUnclickableButton("Y", buttonSize, ThunderAutoColorPalette::kGreen);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) {
      ImGui::SetTooltip("Y Position");
    }

    ImGui::SameLine();

    ImGui::SetNextItemWidth(sliderWidth);
    changed |= presentSlider("##Y Position", y, kFieldPositionSliderSpeed, "%.2f m");
  }

  position = Point2d(wpi::units::meter_t{x}, wpi::units::meter_t{y});
  point.setPosition(position);

  return changed;
}

bool PropertiesPage::presentPointHeadingProperties(ThunderAutoTrajectorySkeletonWaypoint& point,
                                                   bool isEndPoint) {
  ThunderAutoTrajectorySkeletonWaypoint::HeadingAngles headings = point.headings();

  bool changed = false;

  if (!isEndPoint && point.isStopped()) {
    auto scopedField = ImGui::ScopedField::Builder("Headings").build();
    auto scopedSpacingX = ImGui::Scoped::StyleVarX(ImGuiStyleVar_ItemSpacing, 0.f);

    double incomingHeading = headings.incomingAngle().supplementary().degrees().value();
    double outgoingHeading = headings.outgoingAngle().degrees().value();
    const double lastIncomingHeading = incomingHeading, lastOutgoingHeading = outgoingHeading;

    const float lineHeight = ImGui::GetStyle().FontSizeBase + GImGui->Style.FramePadding.y * 2.0f;
    const float sliderWidth = (ImGui::GetContentRegionAvail().x - lineHeight * 2.f) / 2.f;

    const ImVec2 buttonSize = {lineHeight + 3.f, lineHeight};

    presentColoredUnclickableButton(ICON_LC_ARROW_LEFT, buttonSize, ThunderAutoColorPalette::kBlue);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) {
      ImGui::SetTooltip("Incoming Heading");
    }

    ImGui::SameLine();

    ImGui::SetNextItemWidth(sliderWidth);
    changed |= presentSlider("##Incoming Heading", incomingHeading, kAngleSliderSpeed, "%.2f°");

    ImGui::SameLine();

    presentColoredUnclickableButton(ICON_LC_ARROW_RIGHT, buttonSize, ThunderAutoColorPalette::kOrange);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) {
      ImGui::SetTooltip("Outgoing Heading");
    }

    ImGui::SameLine();

    ImGui::SetNextItemWidth(sliderWidth);
    changed |= presentSlider("##Outgoing Heading", outgoingHeading, kAngleSliderSpeed, "%.2f°");

    if (incomingHeading != lastIncomingHeading) {
      CanonicalAngle angle = CanonicalAngle(wpi::units::degree_t(incomingHeading)).supplementary();
      headings.setIncomingAngle(angle, false);
    }
    if (outgoingHeading != lastOutgoingHeading) {
      CanonicalAngle angle{wpi::units::degree_t(outgoingHeading)};
      headings.setOutgoingAngle(angle, false);
    }
  } else {
    auto scopedField = ImGui::ScopedField::Builder("Heading").build();

    double heading = headings.outgoingAngle().degrees().value();
    changed |= presentSlider("##Heading", heading, kAngleSliderSpeed, "%.2f°");

    headings.setOutgoingAngle(CanonicalAngle(wpi::units::degree_t(heading)), true);
  }

  point.setHeadings(headings);

  return changed;
}

bool PropertiesPage::presentPointWeightProperties(ThunderAutoTrajectorySkeletonWaypoint& point,
                                                  bool showIncomingWeight,
                                                  bool showOutgoingWeight) {
  ThunderAutoTrajectorySkeletonWaypoint::HeadingWeights weights = point.headingWeights();

  bool changed = false;

  if (showIncomingWeight && showOutgoingWeight) {
    auto scopedField = ImGui::ScopedField::Builder("Weights").build();
    auto scopedSpacingX = ImGui::Scoped::StyleVarX(ImGuiStyleVar_ItemSpacing, 0.f);

    double incomingWeight = weights.incomingWeight();
    double outgoingWeight = weights.outgoingWeight();

    const float lineHeight = ImGui::GetStyle().FontSizeBase + GImGui->Style.FramePadding.y * 2.0f;
    const float sliderWidth = (ImGui::GetContentRegionAvail().x - lineHeight * 2.f) / 2.f;

    const ImVec2 buttonSize = {lineHeight + 3.f, lineHeight};

    presentColoredUnclickableButton(ICON_LC_ARROW_LEFT, buttonSize, ThunderAutoColorPalette::kBlue);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) {
      ImGui::SetTooltip("Incoming Weight");
    }

    ImGui::SameLine();

    ImGui::SetNextItemWidth(sliderWidth);
    changed |= presentSlider("##Incoming Weight", incomingWeight, kFieldPositionSliderSpeed, "%.2f m");

    ImGui::SameLine();

    presentColoredUnclickableButton(ICON_LC_ARROW_RIGHT, buttonSize, ThunderAutoColorPalette::kOrange);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) {
      ImGui::SetTooltip("Outgoing Weight");
    }

    ImGui::SameLine();

    ImGui::SetNextItemWidth(sliderWidth);
    changed |= presentSlider("##Outgoing Weight", outgoingWeight, kFieldPositionSliderSpeed, "%.2f m");

    weights.setIncomingWeight(incomingWeight);
    weights.setOutgoingWeight(outgoingWeight);

  } else if (showIncomingWeight) {
    auto scopedField = ImGui::ScopedField::Builder("Incoming Weight").build();

    double weight = weights.incomingWeight();
    changed |= presentSlider("##Heading Weight", weight, kFieldPositionSliderSpeed, "%.2f m");

    weights.setIncomingWeight(weight);

  } else if (showOutgoingWeight) {
    auto scopedField = ImGui::ScopedField::Builder("Outgoing Weight").build();

    double weight = weights.outgoingWeight();
    changed |= presentSlider("##Heading Weight", weight, kFieldPositionSliderSpeed, "%.2f m");

    weights.setOutgoingWeight(weight);
  }

  point.setHeadingWeights(weights);

  return changed;
}

bool PropertiesPage::presentPointVelocityOverrideProperty(
    ThunderAutoTrajectorySkeletonWaypoint& point,
    bool isFirstPoint,
    bool isLastPoint,
    wpi::units::meters_per_second_t maxLinearVelocitySetting) {
  bool changed = false;

  auto scopedField =
      ImGui::ScopedField::Builder("Velocity Override").tooltip("Maximum velocity at this point").build();

  ImGui::SetNextItemWidth(ImGui::CalcItemWidth());

  bool doOverrideVelocity = point.hasMaxVelocityOverride();
  if (ImGui::Checkbox("##Do Velocity Override", &doOverrideVelocity)) {
    if (doOverrideVelocity) {
      point.setMaxVelocityOverride(maxLinearVelocitySetting);
    } else {
      point.resetMaxVelocityOverride();
    }

    changed = true;
  }

  ImGui::SameLine();
  ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
  {
    auto scopedDisabled = ImGui::Scoped::Disabled(!doOverrideVelocity);

    double velocity = maxLinearVelocitySetting.value();
    if (doOverrideVelocity) {
      velocity = point.maxVelocityOverride().value().value();
    } else if (isFirstPoint || isLastPoint) {
      velocity = 0;
    }

    changed |= presentSlider("##Velocity Override", velocity, kVelocitySliderSpeed, "%.2f m/s");
    velocity = std::min(velocity, maxLinearVelocitySetting.value());

    if (doOverrideVelocity) {
      point.setMaxVelocityOverride(wpi::units::meters_per_second_t(velocity));

      if (point.maxVelocityOverride().value() > 0_mps && (isFirstPoint || isLastPoint)) {
        auto scopedYellowText = ImGui::Scoped::StyleColor(ImGuiCol_Text, kWarningTextColor);
        ImGui::TextWrapped(ICON_LC_TRIANGLE_ALERT " Trajectory does not %s at 0 m/s",
                           isFirstPoint ? "start" : "end");
      }
    }
  }

  return changed;
}

bool PropertiesPage::presentPointLinkProperty(ThunderAutoTrajectorySkeletonWaypoint& point) {
  auto scopedField = ImGui::ScopedField::Builder("Link").tooltip("Link this point to other points").build();

  const char* buttonLabel = point.isLinked() ? point.linkName().data() : "<none>";
  const ImVec2 buttonSize = ImVec2(ImGui::GetContentRegionAvail().x, 0.f);

  if (ImGui::Button(buttonLabel, buttonSize)) {
    m_event = Event::TRAJECTORY_POINT_LINK;
  }
  return false;
}

bool PropertiesPage::presentRotationProperty(const char* name,
                                             std::function<CanonicalAngle()> getRotation,
                                             std::function<void(CanonicalAngle)> setRotation) {
  bool changed = false;

  auto scopedField = ImGui::ScopedField::Builder(name).build();

  double angle = getRotation().degrees().value();
  const double lastAngle = angle;

  std::string sliderName = fmt::format("##{}", name);
  changed |= presentSlider(sliderName.c_str(), angle, kAngleSliderSpeed, "%.2f°");

  if (angle != lastAngle) {
    setRotation(CanonicalAngle(wpi::units::degree_t(angle)));
  }

  return changed;
}

bool PropertiesPage::presentTrajectoryStartBehaviorLinkProperty(ThunderAutoTrajectorySkeleton& skeleton) {
  auto scopedField = ImGui::ScopedField::Builder("Start Behavior Link")
                         .tooltip(
                             "Link the start behavior (position + rotation) with the start\nor end behavior "
                             "of another trajectory")
                         .build();

  const char* buttonLabel =
      skeleton.hasStartBehaviorLink() ? skeleton.startBehaviorLinkName().c_str() : "<none>";
  const ImVec2 buttonSize = ImVec2(ImGui::GetContentRegionAvail().x, 0.f);

  if (ImGui::Button(buttonLabel, buttonSize)) {
    m_event = Event::TRAJECTORY_START_BEHAVIOR_LINK;
  }
  return false;
}

bool PropertiesPage::presentTrajectoryEndBehaviorLinkProperty(ThunderAutoTrajectorySkeleton& skeleton) {
  auto scopedField = ImGui::ScopedField::Builder("End Behavior Link")
                         .tooltip(
                             "Link the end behavior (position + rotation) with the start\nor end behavior of "
                             "another trajectory")
                         .build();

  const char* buttonLabel = skeleton.hasEndBehaviorLink() ? skeleton.endBehaviorLinkName().c_str() : "<none>";
  const ImVec2 buttonSize = ImVec2(ImGui::GetContentRegionAvail().x, 0.f);

  if (ImGui::Button(buttonLabel, buttonSize)) {
    m_event = Event::TRAJECTORY_END_BEHAVIOR_LINK;
  }
  return false;
}

bool PropertiesPage::presentPointStopRotationProperty(ThunderAutoTrajectorySkeletonWaypoint& point) {
  ThunderAutoAssert(point.isStopped());

  auto getRotation = [&]() { return point.stopRotation(); };
  auto setRotation = [&](CanonicalAngle angle) { point.setStopRotation(angle); };

  return presentRotationProperty("Stop Rotation", getRotation, setRotation);
}

bool PropertiesPage::presentTrajectoryStartRotationProperty(ThunderAutoTrajectorySkeleton& skeleton) {
  auto getRotation = [&]() { return skeleton.startRotation(); };
  auto setRotation = [&](CanonicalAngle angle) { skeleton.setStartRotation(angle); };

  return presentRotationProperty("Start Rotation", getRotation, setRotation);
}

bool PropertiesPage::presentTrajectoryEndRotationProperty(ThunderAutoTrajectorySkeleton& skeleton) {
  auto getRotation = [&]() { return skeleton.endRotation(); };
  auto setRotation = [&](CanonicalAngle angle) { skeleton.setEndRotation(angle); };

  return presentRotationProperty("End Rotation", getRotation, setRotation);
}

bool PropertiesPage::presentPointStopActionProperty(ThunderAutoTrajectorySkeletonWaypoint& point,
                                                    const ThunderAutoProjectState& state) {
  ThunderAutoAssert(point.isStopped());

  auto getActionName = [&]() -> const std::string& { return point.stopAction(); };
  auto setActionName = [&](const std::string& actionName) { point.setStopAction(actionName); };

  return presentActionProperty("Stop Action", "Action to perform before the robot resumes driving",
                               getActionName, setActionName, true, state);
}

bool PropertiesPage::presentTrajectoryStartActionProperty(ThunderAutoTrajectorySkeleton& skeleton,
                                                          const ThunderAutoProjectState& state) {
  auto getActionName = [&]() -> const std::string& { return skeleton.startAction(); };
  auto setActionName = [&](const std::string& actionName) { skeleton.setStartAction(actionName); };

  return presentActionProperty("Start Action", "Action to perform before the robot starts driving",
                               getActionName, setActionName, true, state);
}

bool PropertiesPage::presentTrajectoryEndActionProperty(ThunderAutoTrajectorySkeleton& skeleton,
                                                        const ThunderAutoProjectState& state) {
  auto getActionName = [&]() -> const std::string& { return skeleton.endAction(); };
  auto setActionName = [&](const std::string& actionName) { skeleton.setEndAction(actionName); };

  return presentActionProperty("End Action", "Action to perform after the robot has finished driving",
                               getActionName, setActionName, true, state);
}

void PropertiesPage::presentTrajectorySelectedRotationProperties(ThunderAutoProjectState& state) {
  ThunderAutoTrajectorySkeleton& skeleton = state.currentTrajectory();
  ThunderAutoTrajectoryEditorState& editorState = state.editorState.trajectoryEditorState;

  ThunderAutoPositionedTrajectoryItemList<ThunderAutoTrajectoryRotation>& rotations = skeleton.rotations();

  auto it = std::next(rotations.begin(), editorState.selectionIndex);
  ThunderAutoAssert(it != rotations.cend());

  bool changed = false;

  {
    auto scopedField = ImGui::ScopedField::Builder("Rotation").build();

    double angle = it->second.angle.degrees().value();
    const double lastAngle = angle;

    changed |= presentSlider("##Rotation", angle, kAngleSliderSpeed, "%.2f°");

    if (angle != lastAngle) {
      it->second.angle = CanonicalAngle(wpi::units::degree_t(angle));
    }
  }

  {
    auto scopedField = ImGui::ScopedField::Builder("Trajectory Position").build();

    double position = it->first;
    const double lastPosition = position;

    bool isFinished;

    changed |=
        presentSlider("##Trajectory Position", position, kTrajectoryPositionSliderSpeed, "%.2f", &isFinished);
    position = std::clamp(position, 0.0, static_cast<double>(skeleton.numPoints() - 1));

    if (position != lastPosition) {
      auto newRotationIt = rotations.move(it, position);
      editorState.selectionIndex = std::distance(rotations.begin(), newRotationIt);
    }

    if (isFinished) {
      std::unique_ptr<ThunderAutoPartialOutputTrajectory> trajectoryPositionData =
          BuildThunderAutoPartialOutputTrajectory(skeleton, kPreviewOutputTrajectorySettings);

      skeleton.separateRotations(0.1_m, trajectoryPositionData.get());

      m_history.modifyLastState(state);
    }
  }

  if (changed) {
    m_history.addState(state);
  }
}

void PropertiesPage::presentTrajectorySelectedActionProperties(ThunderAutoProjectState& state) {
  ThunderAutoTrajectorySkeleton& skeleton = state.currentTrajectory();
  ThunderAutoTrajectoryEditorState& editorState = state.editorState.trajectoryEditorState;

  ThunderAutoPositionedTrajectoryItemList<ThunderAutoTrajectoryAction>& actions = skeleton.actions();

  auto it = std::next(actions.begin(), editorState.selectionIndex);
  ThunderAutoAssert(it != actions.cend());

  bool changed = false;

  {
    auto scopedField = ImGui::ScopedField::Builder("Action").build();

    if (auto scopedCombo = ImGui::Scoped::Combo("##Action", it->second.action.c_str())) {
      for (const std::string& action : state.actionsOrder) {
        if (ImGui::Selectable(action.c_str(), false)) {
          it->second.action = action;
          changed = true;
        }
      }
    }
    if (auto scopedDragTarget = ImGui::Scoped::DragDropTarget()) {
      if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("Action")) {
        std::string payloadActionName = reinterpret_cast<const char*>(payload->Data);
        it->second.action = payloadActionName;
        changed = true;
      }
    }
  }

  {
    auto scopedField = ImGui::ScopedField::Builder("Trajectory Position").build();

    double position = it->first;
    const double lastPosition = position;

    changed |= presentSlider("##Trajectory Position", position, kTrajectoryPositionSliderSpeed, "%.2f");
    position = std::clamp(position, 0.0, static_cast<double>(skeleton.numPoints() - 1));

    if (position != lastPosition) {
      auto newActionIt = actions.move(it, position);
      editorState.selectionIndex = std::distance(actions.begin(), newActionIt);
    }
  }

  if (changed) {
    m_history.addState(state);
  }
}

void PropertiesPage::presentTrajectoryOtherProperties(ThunderAutoProjectState& state) {
  presentSeparatorText("Trajectory Properties");

  auto scopedID = ImGui::Scoped::ID("Trajectory Other Properties");

  ThunderAutoTrajectorySkeleton& skeleton = state.currentTrajectory();

  bool changed = false;

  if (presentTrajectoryStartRotationProperty(skeleton)) {
    changed = true;
    state.trajectoryUpdateAllLinkedTrajectoryEndBehaviorsFromCurrentTrajectoryEndBehavior(true, false);
  }
  if (presentTrajectoryEndRotationProperty(skeleton)) {
    changed = true;
    state.trajectoryUpdateAllLinkedTrajectoryEndBehaviorsFromCurrentTrajectoryEndBehavior(false, true);
  }

  ImGui::Separator();

  changed |= presentTrajectoryStartBehaviorLinkProperty(skeleton);
  changed |= presentTrajectoryEndBehaviorLinkProperty(skeleton);

  ImGui::Separator();

  changed |= presentTrajectoryStartActionProperty(skeleton, state);
  changed |= presentTrajectoryEndActionProperty(skeleton, state);

  if (changed) {
    m_history.addState(state);
  }
}

void PropertiesPage::presentTrajectorySpeedConstraintProperties(ThunderAutoProjectState& state) {
  presentSeparatorText("Trajectory Speed Constraints");

  auto scopedID = ImGui::Scoped::ID("Trajectory Speed Constraint Properties");

  ThunderAutoTrajectorySkeleton& skeleton = state.currentTrajectory();
  ThunderAutoTrajectorySkeletonSettings& settings = skeleton.settings();

  bool changed = false;

  // Linear Acceleration.
  {
    auto scopedField = ImGui::ScopedField::Builder("Linear Accel").build();

    double maxLinearAcceleration = settings.maxLinearAcceleration.value();

    changed |=
        presentSlider("##Linear Acceleration", maxLinearAcceleration, kVelocitySliderSpeed, "%.2f m/s²");

    maxLinearAcceleration = std::clamp(maxLinearAcceleration, 0.1, 25.0);
    settings.maxLinearAcceleration = wpi::units::meters_per_second_squared_t{maxLinearAcceleration};
  }

  // Linear Velocity.
  {
    auto scopedField = ImGui::ScopedField::Builder("Linear Velocity").build();

    double maxLinearVelocity = settings.maxLinearVelocity.value();

    changed |= presentSlider("##Linear Velocity", maxLinearVelocity, kVelocitySliderSpeed, "%.2f m/s");

    maxLinearVelocity = std::clamp(maxLinearVelocity, 0.1, 25.0);
    settings.maxLinearVelocity = wpi::units::meters_per_second_t{maxLinearVelocity};
  }

  // Centripetal Acceleration.
  {
    auto scopedField = ImGui::ScopedField::Builder("Centripetal Accel").build();

    double maxCentripetalAcceleration = settings.maxCentripetalAcceleration.value();

    changed |= presentSlider("##Centripetal Acceleration", maxCentripetalAcceleration, 0.25f, "%.2f m/s²");

    maxCentripetalAcceleration =
        std::clamp(maxCentripetalAcceleration, 0.1, std::numeric_limits<double>::infinity());
    settings.maxCentripetalAcceleration = wpi::units::meters_per_second_squared_t{maxCentripetalAcceleration};
  }

  // Angular Velocity.
  {
    auto scopedField = ImGui::ScopedField::Builder("Angular Velocity").build();

    double maxAngularVelocity = wpi::units::degrees_per_second_t{settings.maxAngularVelocity}.value();

    changed |= presentSlider("##Angular Velocity", maxAngularVelocity, kAngleSliderSpeed, "%.2f °/s");

    maxAngularVelocity = std::clamp(maxAngularVelocity, 1.0, 720.0);
    settings.maxAngularVelocity = wpi::units::degrees_per_second_t{maxAngularVelocity};
  }

  // Angular Acceleration.
  {
    auto scopedField = ImGui::Scoped::StyleVarY(ImGuiStyleVar_ItemSpacing, 0.f);
    auto scopedField2 = ImGui::ScopedField::Builder("Angular Accel").build();

    double maxAngularAcceleration =
        wpi::units::degrees_per_second_squared_t{settings.maxAngularAcceleration}.value();

    changed |=
        presentSlider("##Angular Acceleration", maxAngularAcceleration, kAngleSliderSpeed, "%.2f °/s²");

    maxAngularAcceleration = std::clamp(maxAngularAcceleration, 1.0, 1440.0);
    settings.maxAngularAcceleration = wpi::units::degrees_per_second_squared_t{maxAngularAcceleration};
  }

  if (changed) {
    m_history.addState(state);
  }

  ImGui::Spacing();
}

void PropertiesPage::presentAutoModeProperties(ThunderAutoProjectState& state) {
  ThunderAutoModeEditorState& editorState = state.editorState.autoModeEditorState;
  if (editorState.currentAutoModeName.empty())
    return;

  m_autoModeProblems = FindAutoModeProblems(state.currentAutoMode(), state.trajectories);

  presentAutoModeStepList(state);

  const float footerStartY = ImGui::GetCursorPosY();

  if (ImGui::Button("+ Add Step", ImVec2(ImGui::GetContentRegionAvail().x, 0.f))) {
    m_addAutoModeStepPopup.open();
  }
  if (m_addAutoModeStepPopup.present()) {
    m_shouldRevealSelectedStep = true;
    state = m_history.currentState();
  }

  presentAutoModeSelectedStepProperties(state);
  presentAutoModeSpeedConstraintProperties(state);

  m_autoModeFooterHeight = ImGui::GetCursorPosY() - footerStartY;
}

void PropertiesPage::presentAutoModeStepList(ThunderAutoProjectState& state) {
  presentSeparatorText("Auto Mode Steps");

  auto scopedID = ImGui::Scoped::ID("Auto Mode Steps List");

  m_isRevealingSelectedStep = m_shouldRevealSelectedStep;
  m_shouldRevealSelectedStep = false;

  {
    // Use all of the space that isn't needed by everything below the list.
    const float height = std::max(ImGui::GetContentRegionAvail().y - m_autoModeFooterHeight,
                                  GET_UISIZE(PROPERTIES_PAGE_AUTO_MODE_STEP_LIST_CHILD_WINDOW_MIN_SIZE_Y));

    auto scopedChildWindow = ImGui::Scoped::ChildWindow("Auto Mode Steps Child Window", ImVec2(0.f, height),
                                                        ImGuiChildFlags_Borders);

    ThunderAutoMode& autoMode = state.currentAutoMode();

    m_displayedTrajectorySteps = EditorPage::GetDisplayedTrajectorySteps(autoMode);

    const ThunderAutoModeStepDirectoryPath rootPath;
    drawAutoModeStepsTree(rootPath, autoMode.steps, state);

    if (autoMode.steps.empty()) {
      auto scopedTextColor =
          ImGui::Scoped::StyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
      ImGui::TextWrapped("No steps yet. Drag trajectories and actions here, or use the button below.");
    }

    // Dropping something below the last step adds it to the end of the auto mode.
    const ImVec2 emptyRegion = ImGui::GetContentRegionAvail();
    ImGui::Dummy(ImVec2(std::max(emptyRegion.x, 1.f), std::max(emptyRegion.y, ImGui::GetFrameHeight())));
    if (auto scopedDragTarget = ImGui::Scoped::DragDropTarget()) {
      if (acceptAutoModeStepDrop(GetAutoModeStepDropLocationAtEnd(rootPath, autoMode.steps))) {
        const ImVec2 rectMin = ImGui::GetItemRectMin();
        m_autoModeDropPreview = ImRect(rectMin.x, rectMin.y, ImGui::GetItemRectMax().x, rectMin.y);
      }
    }

    // Show where something would be dropped. This is drawn last, so that steps don't cover it.
    if (m_autoModeDropPreview) {
      ImDrawList* drawList = ImGui::GetWindowDrawList();
      const ImU32 color = ImGui::GetColorU32(ImGuiCol_DragDropTarget);
      const ImRect& rect = *m_autoModeDropPreview;
      if (rect.GetHeight() > 0.f) {
        drawList->AddRect(rect.Min, rect.Max, color, 0.f, 0, GET_UISIZE(LINE_THICKNESS));
      } else {
        drawList->AddLine(rect.Min, rect.Max, color, GET_UISIZE(LINE_THICKNESS));
      }
      m_autoModeDropPreview = std::nullopt;
    }
  }

  if (m_pendingAutoModeEdit) {
    if (m_pendingAutoModeEdit(state)) {
      m_history.addState(state);
    }
    m_pendingAutoModeEdit = nullptr;
  }
}

static std::string describeStepsWithProblems(size_t count, bool isInsideStep) {
  return fmt::format("{} step{}{} {} a problem.", count, count == 1 ? "" : "s", isInsideStep ? " inside" : "",
                     count == 1 ? "has" : "have");
}

// Don't leave any space between steps, so that something can be dropped anywhere in the list. Taller steps
// make up for that.
static void pushAutoModeStepRowStyle() {
  const float framePaddingY =
      ImGui::GetStyle().FramePadding.y + GET_UISIZE(SELECTABLE_LIST_ITEM_SPACING_Y) / 6.f;
  ImGui::PushStyleVarY(ImGuiStyleVar_FramePadding, framePaddingY);
  ImGui::PushStyleVarY(ImGuiStyleVar_ItemSpacing, 0.f);
}

static void popAutoModeStepRowStyle() {
  ImGui::PopStyleVar(2);
}

bool PropertiesPage::drawAutoModeStepTreeNode(
    const ThunderAutoModeStepPath& stepPath,
    std::unique_ptr<ThunderAutoModeStep>& step,
    ThunderAutoProjectState& state) {
  ThunderAutoModeEditorState& editorState = state.editorState.autoModeEditorState;
  const bool isStepSelected = (editorState.selectedStepPath == stepPath);

  const bool isBranch = (step->type() == ThunderAutoModeStepType::BRANCH_BOOL ||
                         step->type() == ThunderAutoModeStepType::BRANCH_SWITCH);

  ImGuiTreeNodeFlags treeNodeFlags = ImGuiTreeNodeFlags_DrawLinesFull | ImGuiTreeNodeFlags_FramePadding |
                                     ImGuiTreeNodeFlags_SpanFullWidth | ImGuiTreeNodeFlags_DefaultOpen;

  // Trajectories that are displayed in the editor have the same number here, instead of a bullet.
  const auto displayedStepIt = std::ranges::find(m_displayedTrajectorySteps, stepPath);
  const bool isNumbered = displayedStepIt != m_displayedTrajectorySteps.end();

  if (!isBranch) {
    treeNodeFlags |= ImGuiTreeNodeFlags_Leaf | (isNumbered ? 0 : ImGuiTreeNodeFlags_Bullet);
  }
  if (isStepSelected) {
    treeNodeFlags |= ImGuiTreeNodeFlags_Selected;
  }

  const std::string& itemName = GetAutoModeStepItemName(*step);
  const std::string treeNodeLabel =
      fmt::format("{}  {}", GetAutoModeStepIcon(step->type()), itemName.empty() ? "<none>" : itemName);

  const size_t numProblemsInside = GetStepsWithProblemsInside(m_autoModeProblems, stepPath).size();
  const bool warn =
      numProblemsInside > 0 ||
      std::ranges::find(m_autoModeProblems, stepPath, &AutoModeProblem::stepPath) != m_autoModeProblems.end();

  if (warn) {
    ImGui::PushStyleColor(ImGuiCol_Text, (ImU32)ThunderAutoColorPalette::kYellow);
  }

  if (m_isRevealingSelectedStep && editorState.selectedStepPath &&
      editorState.selectedStepPath->hasParentPath(stepPath)) {
    ImGui::SetNextItemOpen(true);
  }

  const float insertLineStartX = ImGui::GetCursorScreenPos().x;

  pushAutoModeStepRowStyle();
  auto scopedTreeNode = ImGui::Scoped::TreeNodeEx(treeNodeLabel.c_str(), treeNodeFlags);
  popAutoModeStepRowStyle();

  if (isNumbered) {
    const bool isHighlighted = isStepSelected || (editorState.selectedStepPath &&
                                                  stepPath.hasParentPath(*editorState.selectedStepPath));
    const bool isPlaying = (m_editorPage.playingAutoModeStepPath() == stepPath);
    const ImVec2 center(insertLineStartX + ImGui::GetTreeNodeToLabelSpacing() / 2.f,
                        (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) / 2.f);
    EditorPage::DrawAutoModeStepNumber(ImGui::GetWindowDrawList(), center,
                                       std::distance(m_displayedTrajectorySteps.begin(), displayedStepIt) + 1,
                                       EditorPage::GetAutoModeTrajectoryStepColor(isHighlighted, isPlaying));
  }

  if (warn) {
    ImGui::PopStyleColor();
  }

  if (m_isRevealingSelectedStep && isStepSelected) {
    ImGui::ScrollToItem(ImGuiScrollFlags_KeepVisibleEdgeY);
  }

  const bool isExpandedBranch = isBranch && scopedTreeNode;

  // Drop something on the top half of a step to insert it before, or on the bottom half to insert it after.
  if (auto scopedDragTarget = ImGui::Scoped::DragDropTarget()) {
    const ImVec2 rectMin = ImGui::GetItemRectMin(), rectMax = ImGui::GetItemRectMax();

    // The space below an expanded branch belongs to the steps inside of it.
    const bool isBefore = isExpandedBranch || ImGui::GetMousePos().y < (rectMin.y + rectMax.y) / 2.f;

    using enum AutoModeStepInsertMethod;
    if (acceptAutoModeStepDrop({stepPath, isBefore ? BEFORE : AFTER})) {
      const float insertY = isBefore ? rectMin.y : rectMax.y;
      m_autoModeDropPreview = ImRect(insertLineStartX, insertY, rectMax.x, insertY);
    }
  }

  if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal) && warn) {
    auto scopedTooltip = ImGui::Scoped::Tooltip();
    for (const AutoModeProblem& problem : m_autoModeProblems) {
      if (problem.stepPath == stepPath) {
        ImGui::Text(ICON_LC_TRIANGLE_ALERT " %s", problem.message().c_str());
      }
    }
    if (numProblemsInside > 0) {
      ImGui::Text(ICON_LC_TRIANGLE_ALERT " %s", describeStepsWithProblems(numProblemsInside, true).c_str());
    }
  }

  if (ImGui::IsItemActivated() && !isStepSelected) {
    editorState.selectedStepPath = stepPath;
    m_history.addState(state, false);

    // The list can get smaller to make space for the properties of the step.
    m_shouldRevealSelectedStep = true;
  }

  // Right-click the step.
  if (auto popup = ImGui::Scoped::PopupContextItem()) {
    if (ImGui::MenuItem(ICON_LC_TRASH "  Delete")) {
      m_pendingAutoModeEdit = [stepPath](ThunderAutoProjectState& state) {
        ThunderAutoLogger::Info("Deleting auto mode step at \"{}\"",
                                ThunderAutoModeStepPathToString(stepPath));
        state.currentAutoModeDeleteStep(stepPath);
        return true;
      };
    }

    // Cases can be added to switch branches.
    if (step->type() == ThunderAutoModeStepType::BRANCH_SWITCH) {
      const auto& branchStep = static_cast<const ThunderAutoModeSwitchBranchStep&>(*step);

      if (auto scopedMenu = ImGui::Scoped::Menu(ICON_LC_PLUS "  Add Case")) {
        static int newCaseValue = 0;
        ImGui::InputInt("##Case Value", &newCaseValue);
        ImGui::SameLine();
        bool isNewCaseValueUsed = branchStep.caseBranches.contains(newCaseValue);
        auto scopedDisabled = ImGui::Scoped::Disabled(isNewCaseValueUsed);
        if (ImGui::Button("Add")) {
          m_pendingAutoModeEdit = [stepPath, caseValue = newCaseValue](ThunderAutoProjectState& state) {
            ThunderAutoLogger::Info("Adding case {} to switch branch at \"{}\"", caseValue,
                                    ThunderAutoModeStepPathToString(stepPath));
            auto& branchStep = static_cast<ThunderAutoModeSwitchBranchStep&>(
                state.currentAutoMode().getStepAtPath(stepPath));
            branchStep.caseBranches[caseValue].clear();
            return true;
          };

          newCaseValue = 0;
          ImGui::CloseCurrentPopup();
        }
        if (isNewCaseValueUsed &&
            ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal | ImGuiHoveredFlags_AllowWhenDisabled)) {
          ImGui::SetTooltip(ICON_LC_TRIANGLE_ALERT " Case value already exists");
        }
      }
    }
  }

  // Steps can be dragged.
  if (auto scopedDragSource = ImGui::Scoped::DragDropSource()) {
    std::vector<uint8_t> payloadData = SerializeAutoModeStepPathForDragDrop(stepPath);
    ImGui::SetDragDropPayload("Auto Mode Step", payloadData.data(), payloadData.size());
    ImGui::Text("%s", treeNodeLabel.c_str());
  }

  if (!isExpandedBranch) {
    return false;
  }

  // Draw any child steps.

  if (step->type() == ThunderAutoModeStepType::BRANCH_BOOL) {
    auto& branchStep = static_cast<ThunderAutoModeBoolBranchStep&>(*step);

    for (const bool condition : {true, false}) {
      const bool shouldToggleDisplay = drawAutoModeBranchTreeNode(
          stepPath.boolBranch(condition), condition ? branchStep.trueBranch : branchStep.elseBranch,
          branchStep.editorDisplayTrueBranch == condition, state);
      if (shouldToggleDisplay) {
        branchStep.editorDisplayTrueBranch = !branchStep.editorDisplayTrueBranch;
        m_history.addState(state, false);
      }
    }

  } else {
    auto& branchStep = static_cast<ThunderAutoModeSwitchBranchStep&>(*step);

    for (auto& [caseValue, caseBranch] : branchStep.caseBranches) {
      const bool isDisplayed =
          !branchStep.editorDisplayDefaultBranch && branchStep.editorDisplayCaseBranch == caseValue;
      const bool shouldDisplay =
          drawAutoModeBranchTreeNode(stepPath.switchBranchCase(caseValue), caseBranch, isDisplayed, state);
      if (shouldDisplay && !isDisplayed) {
        branchStep.editorDisplayCaseBranch = caseValue;
        branchStep.editorDisplayDefaultBranch = false;
        m_history.addState(state, false);
      }
    }

    const bool shouldDisplayDefault =
        drawAutoModeBranchTreeNode(stepPath.switchBranchDefault(), branchStep.defaultBranch,
                                   branchStep.editorDisplayDefaultBranch, state);
    if (shouldDisplayDefault && !branchStep.editorDisplayDefaultBranch) {
      branchStep.editorDisplayDefaultBranch = true;
      m_history.addState(state, false);
    }
  }

  return true;
}

bool PropertiesPage::drawAutoModeBranchTreeNode(
    const ThunderAutoModeStepDirectoryPath& path,
    std::list<std::unique_ptr<ThunderAutoModeStep>>& steps,
    bool isDisplayedInEditor,
    ThunderAutoProjectState& state) {
  const ThunderAutoModeStepDirectoryPath::Node& branch = path.path().back();
  const std::string label = GetAutoModeBranchLabel(branch);

  const std::optional<ThunderAutoModeStepPath>& selectedStepPath =
      state.editorState.autoModeEditorState.selectedStepPath;
  if (m_isRevealingSelectedStep && selectedStepPath && selectedStepPath->hasParentPath(path)) {
    ImGui::SetNextItemOpen(true);
  }

  const bool warn = std::ranges::any_of(m_autoModeProblems, [&](const AutoModeProblem& problem) {
    return problem.stepPath.hasParentPath(path);
  });
  if (warn) {
    ImGui::PushStyleColor(ImGuiCol_Text, (ImU32)ThunderAutoColorPalette::kYellow);
  }

  pushAutoModeStepRowStyle();
  auto scopedTreeNode = ImGui::Scoped::TreeNodeEx(
      label.c_str(), ImGuiTreeNodeFlags_DrawLinesFull | ImGuiTreeNodeFlags_FramePadding |
                         ImGuiTreeNodeFlags_SpanFullWidth | ImGuiTreeNodeFlags_DefaultOpen |
                         ImGuiTreeNodeFlags_AllowOverlap);
  popAutoModeStepRowStyle();

  if (warn) {
    ImGui::PopStyleColor();
  }

  // Dropping something on the name of the branch adds it to the end of the branch.
  if (auto scopedDragTarget = ImGui::Scoped::DragDropTarget()) {
    if (acceptAutoModeStepDrop(GetAutoModeStepDropLocationAtEnd(path, steps))) {
      m_autoModeDropPreview = ImRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    }
  }

  // Right-click a case.
  if (branch.directoryType == ThunderAutoModeStepDirectoryPath::Node::Type::SWITCH_CASE) {
    if (auto popup = ImGui::Scoped::PopupContextItem()) {
      if (ImGui::MenuItem(ICON_LC_TRASH "  Delete Case")) {
        m_pendingAutoModeEdit = [path, caseValue = branch.caseBranchValue,
                                 stepPath = path.parentPath().step(static_cast<int>(branch.stepIndex))](
                                    ThunderAutoProjectState& state) {
          ThunderAutoLogger::Info("Deleting case {} from switch branch at \"{}\"", caseValue,
                                  ThunderAutoModeStepPathToString(stepPath));
          auto& branchStep =
              static_cast<ThunderAutoModeSwitchBranchStep&>(state.currentAutoMode().getStepAtPath(stepPath));
          branchStep.caseBranches.erase(caseValue);
          if (!branchStep.editorDisplayDefaultBranch && branchStep.editorDisplayCaseBranch == caseValue) {
            branchStep.editorDisplayDefaultBranch = true;
          }

          // The selected step might have been deleted too.
          auto& selectedStepPath = state.editorState.autoModeEditorState.selectedStepPath;
          if (selectedStepPath && selectedStepPath->hasParentPath(path)) {
            selectedStepPath = std::nullopt;
          }
          return true;
        };
      }
    }
  }

  // Buttons on the right.

  bool isDisplayButtonClicked = false;
  {
    auto scopedID = ImGui::Scoped::ID(label.c_str());
    auto scopedSpacing = ImGui::Scoped::StyleVarY(ImGuiStyleVar_ItemSpacing, 0.f);

    const float buttonSize = ImGui::GetFrameHeight();

    ImGui::SameLine();
    const float unusedWidth = ImGui::GetContentRegionAvail().x - buttonSize * 2.f;
    if (unusedWidth > 0.f) {
      ImGui::SetCursorPosX(ImGui::GetCursorPosX() + unusedWidth);
    }

    if (presentIconButton(ICON_LC_PLUS, buttonSize, false)) {
      m_addAutoModeStepPopup.openForBranch(path);
    }
    ImGui::SetItemTooltip("Add a step to %s", label.c_str());

    ImGui::SameLine(0.f, 0.f);
    isDisplayButtonClicked =
        presentIconButton(isDisplayedInEditor ? ICON_LC_EYE "###Display" : ICON_LC_EYE_OFF "###Display",
                          buttonSize, !isDisplayedInEditor);
    ImGui::SetItemTooltip(isDisplayedInEditor ? "%s is shown on the field" : "Show %s on the field",
                          label.c_str());
  }

  if (scopedTreeNode) {
    drawAutoModeStepsTree(path, steps, state);
  }

  return isDisplayButtonClicked;
}

void PropertiesPage::drawAutoModeStepsTree(const ThunderAutoModeStepDirectoryPath& parentPath,
                                           std::list<std::unique_ptr<ThunderAutoModeStep>>& steps,
                                           ThunderAutoProjectState& state) {
  ThunderAutoModeStepPath stepPath(parentPath, 0);
  size_t stepIndex = 0;
  bool isLastStepExpanded = false;
  for (auto& step : steps) {
    stepPath.setStepIndex(stepIndex);

    auto scopedID = ImGui::Scoped::ID(step->getID());

    isLastStepExpanded = drawAutoModeStepTreeNode(stepPath, step, state);

    stepIndex++;
  }

  // Nothing can be dropped below an expanded branch, so leave some space for that. The end of the auto mode
  // already has space.
  if (isLastStepExpanded && parentPath.depth() > 0) {
    ImGui::Dummy(ImVec2(std::max(ImGui::GetContentRegionAvail().x, 1.f), ImGui::GetFrameHeight() / 2.f));
    if (auto scopedDragTarget = ImGui::Scoped::DragDropTarget()) {
      if (acceptAutoModeStepDrop({stepPath, AutoModeStepInsertMethod::AFTER})) {
        const ImVec2 rectMin = ImGui::GetItemRectMin();
        m_autoModeDropPreview = ImRect(rectMin.x, rectMin.y, ImGui::GetItemRectMax().x, rectMin.y);
      }
    }
  }
}

PropertiesPage::AutoModeStepDropLocation PropertiesPage::GetAutoModeStepDropLocationAtEnd(
    const ThunderAutoModeStepDirectoryPath& directoryPath,
    const std::list<std::unique_ptr<ThunderAutoModeStep>>& steps) {
  using enum AutoModeStepInsertMethod;
  if (steps.empty()) {
    return {directoryPath, INTO};
  }
  return {directoryPath.step(static_cast<int>(steps.size()) - 1), AFTER};
}

bool PropertiesPage::CanMoveAutoModeStep(const ThunderAutoModeStepPath& stepPath,
                                         const AutoModeStepDropLocation& location) {
  using enum AutoModeStepInsertMethod;

  if (location.method == INTO) {
    return !std::get<ThunderAutoModeStepDirectoryPath>(location.path).hasParentPath(stepPath);
  }

  const auto& otherStepPath = std::get<ThunderAutoModeStepPath>(location.path);
  if (otherStepPath == stepPath || otherStepPath.hasParentPath(stepPath)) {
    return false;
  }

  const bool isAlreadyThere =
      otherStepPath.directoryPath() == stepPath.directoryPath() &&
      (location.method == BEFORE ? stepPath.stepIndex() + 1 == otherStepPath.stepIndex()
                                 : stepPath.stepIndex() == otherStepPath.stepIndex() + 1);
  return !isAlreadyThere;
}

bool PropertiesPage::acceptAutoModeStepDrop(const AutoModeStepDropLocation& location) {
  using enum AutoModeStepInsertMethod;

  const ImGuiDragDropFlags flags =
      ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect;

  const ImGuiPayload* payload = ImGui::GetDragDropPayload();
  if (!payload) {
    return false;
  }

  if (payload->IsDataType("Auto Mode Step")) {
    ThunderAutoModeStepPath payloadPath =
        DeserializeAutoModeStepPathFromDragDrop(payload->Data, payload->DataSize);

    if (!CanMoveAutoModeStep(payloadPath, location) ||
        !(payload = ImGui::AcceptDragDropPayload("Auto Mode Step", flags))) {
      return false;
    }

    if (payload->IsDelivery()) {
      m_shouldRevealSelectedStep = true;
      m_pendingAutoModeEdit = [location, payloadPath](ThunderAutoProjectState& state) {
        if (location.method == INTO) {
          const auto& directoryPath = std::get<ThunderAutoModeStepDirectoryPath>(location.path);
          ThunderAutoLogger::Info("Drag and drop auto mode step from \"{}\" into \"{}\"",
                                  ThunderAutoModeStepPathToString(payloadPath),
                                  ThunderAutoModeStepDirectoryPathToString(directoryPath));
          return state.currentAutoModeMoveStepIntoDirectory(payloadPath, directoryPath);
        }

        const auto& stepPath = std::get<ThunderAutoModeStepPath>(location.path);
        ThunderAutoLogger::Info("Drag and drop auto mode step from \"{}\" to {} \"{}\"",
                                ThunderAutoModeStepPathToString(payloadPath),
                                (location.method == BEFORE ? "before" : "after"),
                                ThunderAutoModeStepPathToString(stepPath));
        return location.method == BEFORE ? state.currentAutoModeMoveStepBeforeOther(payloadPath, stepPath)
                                         : state.currentAutoModeMoveStepAfterOther(payloadPath, stepPath);
      };
    }
    return true;
  }

  const bool isAction = payload->IsDataType("Action");
  if (!isAction && !payload->IsDataType("Trajectory")) {
    return false;
  }

  payload = ImGui::AcceptDragDropPayload(isAction ? "Action" : "Trajectory", flags);
  if (!payload) {
    return false;
  }

  if (payload->IsDelivery()) {
    m_shouldRevealSelectedStep = true;
    m_pendingAutoModeEdit = [location, isAction, name = std::string(static_cast<const char*>(payload->Data))](
                                ThunderAutoProjectState& state) {
      std::unique_ptr<ThunderAutoModeStep> newStep = MakeAutoModeStep(
          isAction ? ThunderAutoModeStepType::ACTION : ThunderAutoModeStepType::TRAJECTORY, name);

      if (location.method == INTO) {
        state.currentAutoModeInsertStepInDirectory(std::get<ThunderAutoModeStepDirectoryPath>(location.path),
                                                   std::move(newStep));
      } else if (location.method == BEFORE) {
        state.currentAutoModeInsertStepBeforeOther(std::get<ThunderAutoModeStepPath>(location.path),
                                                   std::move(newStep));
      } else {
        state.currentAutoModeInsertStepAfterOther(std::get<ThunderAutoModeStepPath>(location.path),
                                                  std::move(newStep));
      }
      return true;
    };
  }
  return true;
}

std::vector<uint8_t> PropertiesPage::SerializeAutoModeStepPathForDragDrop(
    const ThunderAutoModeStepPath& path) {
  std::span<const ThunderAutoModeStepDirectoryPath::Node> directoryPath = path.directoryPath().path();
  size_t size = sizeof(size_t) + directoryPath.size() * sizeof(ThunderAutoModeStepDirectoryPath::Node);

  std::vector<uint8_t> dataVec(size);
  uint8_t* data = dataVec.data();

  size_t stepIndex = path.stepIndex();
  std::memcpy(data, &stepIndex, sizeof(size_t));
  data += sizeof(size_t);
  for (const auto& node : directoryPath) {
    std::memcpy(data, &node, sizeof(ThunderAutoModeStepDirectoryPath::Node));
    data += sizeof(ThunderAutoModeStepDirectoryPath::Node);
  }

  return dataVec;
}

ThunderAutoModeStepPath PropertiesPage::DeserializeAutoModeStepPathFromDragDrop(void* rawData, size_t size) {
  ThunderAutoAssert(size >= sizeof(size_t));

  char* data = reinterpret_cast<char*>(rawData);

  size_t stepIndex = *reinterpret_cast<size_t*>(data);
  size -= sizeof(size_t);
  data += sizeof(size_t);

  ThunderAutoAssert(size % sizeof(ThunderAutoModeStepDirectoryPath::Node) == 0);
  size_t numPathNodes = size / sizeof(ThunderAutoModeStepDirectoryPath::Node);

  std::vector<ThunderAutoModeStepDirectoryPath::Node> pathNodes;
  pathNodes.reserve(numPathNodes);
  for (size_t i = 0; i < numPathNodes; ++i) {
    auto& node = *reinterpret_cast<ThunderAutoModeStepDirectoryPath::Node*>(data);
    pathNodes.push_back(node);
    data += sizeof(ThunderAutoModeStepDirectoryPath::Node);
  }

  ThunderAutoModeStepDirectoryPath directoryPath(std::move(pathNodes));
  ThunderAutoModeStepPath path(std::move(directoryPath), stepIndex);
  return path;
}

void PropertiesPage::presentAutoModeSelectedStepProperties(ThunderAutoProjectState& state) {
  ThunderAutoModeEditorState& editorState = state.editorState.autoModeEditorState;
  ThunderAutoMode& mode = state.currentAutoMode();

  presentSeparatorText("Selected Auto Mode Step");

  auto scopedID = ImGui::Scoped::ID("Selected Step Properties");

  if (!editorState.selectedStepPath.has_value()) {
    // As tall as the properties of a step, so that the list of steps doesn't change size.
    ImGui::AlignTextToFramePadding();
    ImGui::Text("No step selected");
    ImGui::SameLine();
    ImGui::Dummy(ImVec2(0.f, ImGui::GetFrameHeight()));

    presentAutoModeProblemsInside(std::nullopt, state);
    return;
  }

  ThunderAutoModeStep& step = mode.getStepAtPath(editorState.selectedStepPath.value());
  switch (step.type()) {
    using enum ThunderAutoModeStepType;
    case ACTION:
      presentAutoModeSelectedActionStepProperties(reinterpret_cast<ThunderAutoModeActionStep&>(step), state);
      break;
    case TRAJECTORY:
      presentAutoModeSelectedTrajectoryStepProperties(reinterpret_cast<ThunderAutoModeTrajectoryStep&>(step),
                                                      state);
      break;
    case BRANCH_BOOL:
      presentAutoModeSelectedBoolBranchStepProperties(reinterpret_cast<ThunderAutoModeBoolBranchStep&>(step),
                                                      state);
      break;
    case BRANCH_SWITCH:
      presentAutoModeSelectedSwitchBranchStepProperties(
          reinterpret_cast<ThunderAutoModeSwitchBranchStep&>(step), state);
      break;
    default:
      ThunderAutoUnreachable("Invalid auto mode step type");
  }

  presentAutoModeSelectedStepProblems(state);
}

static void presentWarningText(const std::string& text) {
  auto scopedTextColor = ImGui::Scoped::StyleColor(ImGuiCol_Text, (ImU32)ThunderAutoColorPalette::kYellow);
  ImGui::TextWrapped(ICON_LC_TRIANGLE_ALERT " %s", text.c_str());
}

void PropertiesPage::presentAutoModeSelectedStepProblems(ThunderAutoProjectState& state) {
  // Selecting something else changes the state, so don't refer to the path in there.
  const ThunderAutoModeStepPath stepPath = *state.editorState.autoModeEditorState.selectedStepPath;

  // The step might have been changed since the problems were found.
  m_autoModeProblems = FindAutoModeProblems(state.currentAutoMode(), state.trajectories);

  bool isBlocked = false;
  std::optional<ThunderAutoProjectState> fixedState;

  int index = 0;
  for (const AutoModeProblem& problem : m_autoModeProblems) {
    if (problem.stepPath != stepPath) {
      continue;
    }
    auto scopedID = ImGui::Scoped::ID(index++);

    presentWarningText(problem.message());
    isBlocked |= problem.isAutoModeBlocked();

    if (problem.type == AutoModeProblem::Type::NOT_CONTINUOUS) {
      if (auto newState = presentAutoModeProblemFixes(problem, state)) {
        fixedState = std::move(newState);
      }
    }
  }

  if (isBlocked) {
    ImGui::TextWrapped("The robot won't run this auto mode until this is fixed.");
  }

  if (fixedState) {
    state = std::move(*fixedState);
    m_history.addState(state);
    return;
  }

  presentAutoModeProblemsInside(stepPath, state);
}

std::optional<ThunderAutoProjectState> PropertiesPage::presentAutoModeProblemFixes(
    const AutoModeProblem& problem,
    const ThunderAutoProjectState& state) {
  std::optional<ThunderAutoProjectState> fixedState;
  bool hasFix = false;

  using enum AutoModeProblemFix;
  for (const AutoModeProblemFix fix : {MOVE_START, MOVE_PREVIOUS_END}) {
    std::optional<AutoModeProblemFixResult> result = TryFixAutoModeProblem(state, problem, fix);
    if (!result) {
      continue;
    }
    hasFix = true;

    const std::string label =
        (fix == MOVE_START) ? fmt::format("Move Start of \"{}\"###Move Start", problem.itemName)
                            : fmt::format("Move End of \"{}\"###Move End", problem.previousTrajectoryName);
    {
      auto scopedDisabled = ImGui::Scoped::Disabled(result->isPointLocked);
      if (ImGui::Button(label.c_str(), ImVec2(ImGui::GetContentRegionAvail().x, 0.f))) {
        ThunderAutoLogger::Info("Fixing auto mode step at \"{}\": {}",
                                ThunderAutoModeStepPathToString(problem.stepPath),
                                label.substr(0, label.find("###")));
        fixedState = std::move(result->state);
      }
    }

    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal | ImGuiHoveredFlags_AllowWhenDisabled)) {
      auto scopedTooltip = ImGui::Scoped::Tooltip();
      if (result->isPointLocked) {
        ImGui::Text(ICON_LC_LOCK " This point is locked");
      } else {
        const std::string& target = (fix == MOVE_START) ? problem.previousTrajectoryName : problem.itemName;
        ImGui::Text("Match the %s of \"%s\"", (fix == MOVE_START) ? "end" : "start", target.c_str());
        if (!result->otherChangedTrajectories.empty()) {
          ImGui::Text("Also changes linked trajectories: %s",
                      fmt::format("{}", fmt::join(result->otherChangedTrajectories, ", ")).c_str());
        }
        if (!result->autoModesWithNewProblems.empty()) {
          ImGui::Text(ICON_LC_TRIANGLE_ALERT " Causes a problem in: %s",
                      fmt::format("{}", fmt::join(result->autoModesWithNewProblems, ", ")).c_str());
        }
      }
    }
  }

  if (!hasFix && problem.itemName != problem.previousTrajectoryName) {
    ImGui::TextWrapped("Moving either trajectory would cause a problem in another step.");
  }
  return fixedState;
}

void PropertiesPage::presentAutoModeProblemsInside(const std::optional<ThunderAutoModeStepPath>& stepPath,
                                                   ThunderAutoProjectState& state) {
  const std::vector<ThunderAutoModeStepPath> stepPaths =
      GetStepsWithProblemsInside(m_autoModeProblems, stepPath);
  if (stepPaths.empty()) {
    return;
  }

  presentWarningText(describeStepsWithProblems(stepPaths.size(), stepPath.has_value()));

  if (ImGui::Button("Show Problem", ImVec2(ImGui::GetContentRegionAvail().x, 0.f))) {
    state.editorState.autoModeEditorState.selectedStepPath = stepPaths.front();
    m_history.addState(state, false);
    m_shouldRevealSelectedStep = true;
  }
}

void PropertiesPage::presentAutoModeSelectedActionStepProperties(ThunderAutoModeActionStep& step,
                                                                 ThunderAutoProjectState& state) {
  bool changed = false;

  auto getActionName = [&]() -> const std::string& { return step.actionName; };
  auto setActionName = [&](const std::string& actionName) { step.actionName = actionName; };

  changed |= presentActionProperty("Action", nullptr, getActionName, setActionName, false, state);

  if (changed) {
    m_history.addState(state);
  }
}

void PropertiesPage::presentAutoModeSelectedTrajectoryStepProperties(ThunderAutoModeTrajectoryStep& step,
                                                                     ThunderAutoProjectState& state) {
  bool changed = false;

  auto getTrajectoryName = [&]() -> const std::string& { return step.trajectoryName; };
  auto setTrajectoryName = [&](const std::string& trajectoryName) { step.trajectoryName = trajectoryName; };

  changed |=
      presentTrajectoryProperty("Trajectory", nullptr, getTrajectoryName, setTrajectoryName, false, state);

  if (changed) {
    m_history.addState(state);
  }
}

void PropertiesPage::presentAutoModeSelectedBoolBranchStepProperties(ThunderAutoModeBoolBranchStep& step,
                                                                     ThunderAutoProjectState& state) {
  bool changed = false;

  {
    auto scopedField = ImGui::ScopedField::Builder("Condition")
                           .tooltip("Name of the registered boolean\ncondition to evaluate at this step")
                           .build();

    auto getConditionName = [&]() -> const std::string& { return step.conditionName; };
    auto setConditionName = [&](const std::string& conditionName) { step.conditionName = conditionName; };

    static bool isShowingInput = false;
    static char conditionNameInputBuffer[256] = "";

    changed |= presentInputText("##Bool Condition Name", getConditionName, setConditionName,
                                conditionNameInputBuffer, sizeof(conditionNameInputBuffer), isShowingInput);
  }

  if (changed) {
    m_history.addState(state);
  }
}

void PropertiesPage::presentAutoModeSelectedSwitchBranchStepProperties(ThunderAutoModeSwitchBranchStep& step,
                                                                       ThunderAutoProjectState& state) {
  bool changed = false;

  {
    auto scopedField = ImGui::ScopedField::Builder("Condition")
                           .tooltip("Name of the registered switch\ncondition to evaluate at this step")
                           .build();

    auto getConditionName = [&]() -> const std::string& { return step.conditionName; };
    auto setConditionName = [&](const std::string& conditionName) { step.conditionName = conditionName; };

    static bool isShowingInput = false;
    static char conditionNameInputBuffer[256] = "";

    changed |= presentInputText("##Switch Condition Name", getConditionName, setConditionName,
                                conditionNameInputBuffer, sizeof(conditionNameInputBuffer), isShowingInput);
  }

  if (changed) {
    m_history.addState(state);
  }
}

void PropertiesPage::presentAutoModeSpeedConstraintProperties(ThunderAutoProjectState& state) {
  // presentSeparatorText("Auto Mode Speed Constraints");

  // auto scopedID = ImGui::Scoped::ID("Auto Mode Speed Constraint Properties");

  // TODO: Implement
}

std::map<ThunderAutoTrajectoryPosition, PropertiesPage::TrajectoryItemSelection<CanonicalAngle>>
PropertiesPage::GetAllRotationSelections(const ThunderAutoTrajectorySkeleton& skeleton) {
  std::map<ThunderAutoTrajectoryPosition, PropertiesPage::TrajectoryItemSelection<CanonicalAngle>>
      rotationSelections;

  PropertiesPage::TrajectoryItemSelection<CanonicalAngle> startRotationSelection{
      .item = skeleton.startRotation(),
      .editorLocked = skeleton.front().isEditorLocked(),
      .trajectorySelection = ThunderAutoTrajectoryEditorState::TrajectorySelection::WAYPOINT,
      .selectionIndex = 0,
  };

  rotationSelections.emplace(ThunderAutoTrajectoryPosition(0.0), startRotationSelection);

  const ThunderAutoPositionedTrajectoryItemList<ThunderAutoTrajectoryRotation>& rotationTargets =
      skeleton.rotations();

  size_t rotationIndex = 0;
  for (const auto& [position, rotation] : rotationTargets) {
    PropertiesPage::TrajectoryItemSelection<CanonicalAngle> rotationSelection{
        .item = rotation.angle,
        .editorLocked = rotation.editorLocked,
        .trajectorySelection = ThunderAutoTrajectoryEditorState::TrajectorySelection::ROTATION,
        .selectionIndex = rotationIndex,
    };

    rotationSelections.emplace(position, rotationSelection);

    rotationIndex++;
  }

  if (skeleton.numPoints() > 2) {
    size_t waypointIndex = 1;
    for (auto waypointIt = std::next(skeleton.begin()); waypointIt != std::prev(skeleton.end());
         ++waypointIt, ++waypointIndex) {
      if (waypointIt->isStopped()) {
        PropertiesPage::TrajectoryItemSelection<CanonicalAngle> rotationSelection{
            .item = waypointIt->stopRotation(),
            .editorLocked = waypointIt->isEditorLocked(),
            .trajectorySelection = ThunderAutoTrajectoryEditorState::TrajectorySelection::WAYPOINT,
            .selectionIndex = waypointIndex,
        };

        rotationSelections.emplace(ThunderAutoTrajectoryPosition(static_cast<double>(waypointIndex)),
                                   rotationSelection);
      }
    }
  }

  PropertiesPage::TrajectoryItemSelection<CanonicalAngle> endRotationSelection{
      .item = skeleton.endRotation(),
      .editorLocked = skeleton.back().isEditorLocked(),
      .trajectorySelection = ThunderAutoTrajectoryEditorState::TrajectorySelection::WAYPOINT,
      .selectionIndex = skeleton.numPoints() - 1,
  };

  rotationSelections.emplace(ThunderAutoTrajectoryPosition(static_cast<double>(skeleton.numPoints() - 1)),
                             endRotationSelection);

  return rotationSelections;
}

std::multimap<ThunderAutoTrajectoryPosition, PropertiesPage::TrajectoryItemSelection<std::string>>
PropertiesPage::GetAllActionSelections(const ThunderAutoTrajectorySkeleton& skeleton) {
  std::multimap<ThunderAutoTrajectoryPosition, PropertiesPage::TrajectoryItemSelection<std::string>>
      actionSelections;

  if (skeleton.hasStartAction()) {
    PropertiesPage::TrajectoryItemSelection<std::string> startActionSelection{
        .item = "<start> " + skeleton.startAction(),
        .editorLocked = skeleton.front().isEditorLocked(),
        .trajectorySelection = ThunderAutoTrajectoryEditorState::TrajectorySelection::WAYPOINT,
        .selectionIndex = 0,
    };

    actionSelections.emplace(ThunderAutoTrajectoryPosition(0.0), startActionSelection);
  }

  const ThunderAutoPositionedTrajectoryItemList<ThunderAutoTrajectoryAction>& actionTargets =
      skeleton.actions();

  size_t actionIndex = 0;
  for (const auto& [position, action] : actionTargets) {
    PropertiesPage::TrajectoryItemSelection<std::string> actionSelection{
        .item = action.action,
        .editorLocked = action.editorLocked,
        .trajectorySelection = ThunderAutoTrajectoryEditorState::TrajectorySelection::ACTION,
        .selectionIndex = actionIndex,
    };

    actionSelections.emplace(position, actionSelection);

    actionIndex++;
  }

  if (skeleton.numPoints() > 2) {
    size_t waypointIndex = 1;
    for (auto waypointIt = std::next(skeleton.begin()); waypointIt != std::prev(skeleton.end());
         ++waypointIt, ++waypointIndex) {
      if (waypointIt->isStopped() && waypointIt->hasStopAction()) {
        PropertiesPage::TrajectoryItemSelection<std::string> acitionSelection{
            .item = "<stop> " + waypointIt->stopAction(),
            .editorLocked = waypointIt->isEditorLocked(),
            .trajectorySelection = ThunderAutoTrajectoryEditorState::TrajectorySelection::WAYPOINT,
            .selectionIndex = waypointIndex,
        };

        actionSelections.emplace(ThunderAutoTrajectoryPosition(static_cast<double>(waypointIndex)),
                                 acitionSelection);
      }
    }
  }

  if (skeleton.hasEndAction()) {
    PropertiesPage::TrajectoryItemSelection<std::string> endActionSelection{
        .item = "<end> " + skeleton.endAction(),
        .editorLocked = skeleton.back().isEditorLocked(),
        .trajectorySelection = ThunderAutoTrajectoryEditorState::TrajectorySelection::WAYPOINT,
        .selectionIndex = skeleton.numPoints() - 1,
    };

    actionSelections.emplace(ThunderAutoTrajectoryPosition(static_cast<double>(skeleton.numPoints() - 1)),
                             endActionSelection);
  }

  return actionSelections;
}

bool PropertiesPage::presentIconButton(const char* icon, float size, bool isGrayedOut) {
  const ImGuiStyle& style = ImGui::GetStyle();

  auto scopedButtonColor = ImGui::Scoped::StyleColor(ImGuiCol_Button, 0);
  auto scopedButtonHoverColor = ImGui::Scoped::StyleColor(ImGuiCol_ButtonHovered, 0);
  auto scopedButtonActiveColor = ImGui::Scoped::StyleColor(ImGuiCol_ButtonActive, 0);
  auto scopedBorderColor = ImGui::Scoped::StyleColor(ImGuiCol_Border, 0);
  auto scopedTextColor = ImGui::Scoped::StyleColor(
      ImGuiCol_Text, style.Colors[isGrayedOut ? ImGuiCol_TextDisabled : ImGuiCol_Text]);

  return ImGui::Button(icon, ImVec2(size, size));
}

bool PropertiesPage::presentActionProperty(const char* name,
                                           const char* tooltip,
                                           std::function<const std::string&()> getName,
                                           std::function<void(const std::string&)> setName,
                                           bool includeNoneOption,
                                           const ThunderAutoProjectState& state) {
  auto scopedField = ImGui::ScopedField::Builder(name).tooltip(tooltip).build();

  std::string currentName = getName();
  if (currentName.empty()) {
    currentName = "<none>";
  }
  bool changed = false;

  std::string comboID = fmt::format("##{} Name", name);
  if (auto scopedCombo = ImGui::Scoped::Combo(comboID.c_str(), currentName.c_str())) {
    if (includeNoneOption) {
      if (ImGui::Selectable("<none>", currentName.empty()) && !currentName.empty()) {
        setName("");
        changed = true;
      }

      if (!state.actionsOrder.empty()) {
        ImGui::Separator();
      }
    }

    for (const std::string& name : state.actionsOrder) {
      bool isNameSelected = (name == currentName);
      if (ImGui::Selectable(name.c_str(), isNameSelected) && !isNameSelected) {
        setName(name);
        changed = true;
        break;
      }
    }
  }

  return changed;
}

bool PropertiesPage::presentTrajectoryProperty(const char* name,
                                               const char* tooltip,
                                               std::function<const std::string&()> getName,
                                               std::function<void(const std::string&)> setName,
                                               bool includeNoneOption,
                                               const ThunderAutoProjectState& state) {
  auto scopedField = ImGui::ScopedField::Builder(name).tooltip(tooltip).build();

  std::string currentName = getName();
  if (currentName.empty()) {
    currentName = "<none>";
  }
  bool changed = false;

  std::string comboID = fmt::format("##{} Name", name);
  if (auto scopedCombo = ImGui::Scoped::Combo(comboID.c_str(), currentName.c_str())) {
    if (includeNoneOption) {
      if (ImGui::Selectable("<none>", currentName.empty()) && !currentName.empty()) {
        setName("");
        changed = true;
      }

      if (!state.trajectories.empty()) {
        ImGui::Separator();
      }
    }

    for (const auto& [name, trajectory] : state.trajectories) {
      bool isNameSelected = (name == currentName);
      if (ImGui::Selectable(name.c_str(), isNameSelected) && !isNameSelected) {
        setName(name);
        changed = true;
        break;
      }
    }
  }

  return changed;
}

bool PropertiesPage::presentInputText(const char* id,
                                      std::function<const std::string&()> getText,
                                      std::function<void(const std::string&)> setText,
                                      char* workingInputBuffer,
                                      size_t workingInputBufferSize,
                                      bool& isShowingInput) {
  auto scopedID = ImGui::Scoped::ID(id);

  bool changed = false;
  const std::string text = getText();

  const ImGuiStyle& style = ImGui::GetStyle();

  const float regionAvailWidth = ImGui::GetContentRegionAvail().x;
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  const ImGuiID inputID = window->GetID("##Input Text");

  const ImVec2 posBefore = window->DC.CursorPos;

  const float buttonDimension = ImGui::GetStyle().FontSizeBase + style.FramePadding.y * 2.0f;
  const float nameAreaWidth = regionAvailWidth - buttonDimension - style.ItemSpacing.x;
  const ImVec2 buttonSize = ImVec2(buttonDimension, buttonDimension);

  bool wasShowingInput = isShowingInput;
  {
    ImVec4 buttonColor = style.Colors[ImGuiCol_Button];
    buttonColor.w = 0.f;
    auto scopedButtonColor = ImGui::Scoped::StyleColor(ImGuiCol_Button, buttonColor);
    auto scopedButtonHoverColor = ImGui::Scoped::StyleColor(ImGuiCol_ButtonHovered, buttonColor);
    auto scopedButtonActiveColor = ImGui::Scoped::StyleColor(ImGuiCol_ButtonActive, buttonColor);
    auto scopedButtonTextAlign = ImGui::Scoped::StyleVarX(ImGuiStyleVar_ButtonTextAlign, 0.0f);

    const std::string displayText = text.empty() ? "<none>" : text;
    {
      auto scopedButtonID = ImGui::Scoped::ID("##Display Button");
      (void)ImGui::Button(displayText.c_str(), ImVec2(nameAreaWidth, buttonSize.y));
    }
  }

  bool doubleClicked = (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left));

  ImGui::SameLine();
  if (ImGui::Button(ICON_LC_PENCIL, buttonSize) || doubleClicked) {
    isShowingInput = true;
    size_t textSize = std::min(workingInputBufferSize - 1, getText().size());
    std::strncpy(workingInputBuffer, text.c_str(), textSize);
    workingInputBuffer[textSize] = '\0';

    ImGui::SetActiveID(inputID, window);
    ImGui::SetKeyboardFocusHere();

    // Reload the ImGui user buffer for the InputText
    if (ImGuiInputTextState* state = ImGui::GetInputTextState(inputID)) {
      state->ReloadUserBufAndMoveToEnd();
    }
  }

  if (isShowingInput) {
    window->DC.CursorPos = posBefore;

    ImGuiInputTextCallback callback = [](ImGuiInputTextCallbackData* data) -> int {
      // [a-zA-Z0-9_ ]
      if (data->EventFlag == ImGuiInputTextFlags_CallbackCharFilter) {
        return std::isalnum(data->EventChar) || data->EventChar == '_' || data->EventChar == ' ' ? 0 : 1;
      }
      return 0;
    };

    ImGui::SetNextItemWidth(regionAvailWidth);
    ImGui::InputText("##Input Text", workingInputBuffer, workingInputBufferSize,
                     ImGuiInputTextFlags_CallbackCharFilter | ImGuiInputTextFlags_NoUndoRedo, callback);

    if (wasShowingInput) {  // Ignore the first frame to avoid immediate close.
      if (!ImGui::IsItemActive()) {
        isShowingInput = false;
      }

      if (ImGui::IsItemDeactivated()) {
        if (ImGui::IsItemDeactivatedAfterEdit()) {
          // Save input.
          std::string newText(workingInputBuffer);
          if (newText != text) {
            setText(newText);
            changed = true;
          }
        }
        isShowingInput = false;
      }
    }
  }

  return changed;
}

bool PropertiesPage::presentSlider(const char* id,
                                   double& valueDouble,
                                   const float speed,
                                   const char* format,
                                   bool* isFinished) {
  if (isFinished) {
    *isFinished = false;
  }

  float value = static_cast<float>(valueDouble);
  const float lastValue = value;
  bool active = ImGui::DragFloat(id, &value, speed, -1000.f, +1000.f, format, ImGuiSliderFlags_AlwaysClamp);
  valueDouble = static_cast<double>(value);

  if (value == lastValue) {
    active = false;
  }

  if (ImGui::IsItemActivated()) {
    m_history.startLongEdit();
  }

  if (ImGui::IsItemDeactivated()) {
    if (ImGui::IsItemDeactivatedAfterEdit()) {
      m_history.finishLongEdit();
      if (isFinished) {
        *isFinished = true;
      }
    } else {
      m_history.discardLongEdit();
    }
  }

  return active;
}

void PropertiesPage::presentColoredUnclickableButton(const char* label, ImVec2 size, const ImColor& color) {
  auto scopedFont = ImGui::Scoped::Font(FontLibrary::get().boldFont, 0.f);
  auto scopedNoNav = ImGui::Scoped::ItemFlag(ImGuiItemFlags_NoNav, true);

  const ImU32 colorU32 = color;
  auto scopedButtonColor = ImGui::Scoped::StyleColor(ImGuiCol_Button, colorU32);
  auto scopedButtonHoveredColor = ImGui::Scoped::StyleColor(ImGuiCol_ButtonHovered, colorU32);
  auto scopedButtonActiveColor = ImGui::Scoped::StyleColor(ImGuiCol_ButtonActive, colorU32);

  (void)ImGui::Button(label, size);
}

void PropertiesPage::presentSeparatorText(const char* text) {
  auto scopedFont = ImGui::Scoped::Font(FontLibrary::get().boldFont, 0.f);
  ImGui::SeparatorText(text);
}
