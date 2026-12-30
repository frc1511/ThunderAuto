#include <ThunderAuto/Pages/ActionsPage.hpp>

#include <ThunderAuto/ImGuiListRow.hpp>
#include <ThunderAuto/Error.hpp>
#include <IconsLucide.h>
#include <imgui_raii.h>
#include <spdlog/fmt/fmt.h>
#include <algorithm>

static const char* GetActionTypeIcon(ThunderAutoActionType type) {
  switch (type) {
    using enum ThunderAutoActionType;
    case COMMAND:
      return ICON_LC_PAPERCLIP;
    case SEQUENTIAL_ACTION_GROUP:
      return ICON_LC_ROWS_3;
    case CONCURRENT_ACTION_GROUP:
      return ICON_LC_COLUMNS_2;
    default:
      ThunderAutoUnreachable("Invalid action type");
  }
}

static std::string GetActionLabel(const std::string& actionName, const ThunderAutoProjectState& state) {
  return fmt::format("{}  {}", GetActionTypeIcon(state.getAction(actionName).type()), actionName);
}

static void PresentActionDragSource(const std::string& actionName, const std::string& label) {
  if (auto scopedDragSource = ImGui::Scoped::DragDropSource()) {
    ImGui::SetDragDropPayload("Action", actionName.c_str(), actionName.size() + 1);
    ImGui::Text("%s", label.c_str());
  }
}

void ActionsPage::present(bool* running) {
  m_event = Event::NONE;

  ImGui::SetNextWindowSize(
      ImVec2(GET_UISIZE(ACTIONS_PAGE_START_WIDTH), GET_UISIZE(ACTIONS_PAGE_START_HEIGHT)),
      ImGuiCond_FirstUseEver);
  ImGui::Scoped scopedWindow = ImGui::Scoped::Window(name(), running);
  if (!scopedWindow || (running && !*running))
    return;

  ThunderAutoProjectState state = m_history.currentState();

  {
    // Leave space for the button below, so that it's always visible.
    const float footerHeight = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y;
    auto scopedChildWindow = ImGui::Scoped::ChildWindow("Actions List", ImVec2(0.f, -footerHeight));

    for (const std::string& actionName : state.actionsOrder) {
      presentAction(actionName, state);
    }

    if (state.actionsOrder.empty()) {
      auto scopedTextColor =
          ImGui::Scoped::StyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
      ImGui::TextWrapped("No actions yet. Actions are the commands that robot code registers by name.");
    } else {
      // Dropping an action below the last one moves it to the end.
      const ImVec2 emptyRegion = ImGui::GetContentRegionAvail();
      ImGui::Dummy(
          ImVec2(std::max(emptyRegion.x, 1.f), std::max(emptyRegion.y, ImGui::GetFrameHeight() / 2.f)));
      if (auto scopedDragTarget = ImGui::Scoped::DragDropTarget()) {
        const bool canDrop = acceptActionDrop([&](const std::string& actionName) {
          return MakeMoveEdit(state.actionsOrder, actionName, state.actionsOrder.back(), false);
        });
        if (canDrop) {
          const ImVec2 rectMin = ImGui::GetItemRectMin();
          m_dropPreview = ImRect(rectMin.x, rectMin.y, ImGui::GetItemRectMax().x, rectMin.y);
        }
      }
    }

    // This is drawn last, so that actions don't cover it.
    if (m_dropPreview) {
      ImGui::DrawDropPreview(*m_dropPreview);
      m_dropPreview = std::nullopt;
    }
  }

  if (m_pendingEdit) {
    if (m_pendingEdit(state)) {
      m_history.addState(state);
    }
    m_pendingEdit = nullptr;
  }

  if (ImGui::Button("+ New Action", ImVec2(ImGui::GetContentRegionAvail().x, 0))) {
    m_event = Event::NEW_ACTION;
    m_eventActionName.clear();
  }
}

void ActionsPage::presentAction(const std::string& actionName, const ThunderAutoProjectState& state) {
  auto scopedID = ImGui::Scoped::ID(actionName.c_str());

  const ThunderAutoActionType type = state.getAction(actionName).type();
  const std::vector<std::string>& groupActions = state.getAction(actionName).actionGroup();
  const bool isGroup = (type != ThunderAutoActionType::COMMAND);

  // The menus are opened from buttons that are inside of the tree node if it's expanded, so use their full
  // IDs.
  const ImGuiID actionMenuID = ImGui::GetID("Action Menu"), addMenuID = ImGui::GetID("Add Menu");
  presentActionMenu(actionName, state);
  if (isGroup) {
    presentAddToGroupMenu(actionName, state);
  }

  const bool shouldExpand = isGroup && m_groupToExpand == actionName;
  if (shouldExpand) {
    ImGui::SetNextItemOpen(true);
    m_groupToExpand.clear();
  }

  const std::string label = GetActionLabel(actionName, state);

  ImGui::PushListRowStyle();
  auto scopedTreeNode = ImGui::Scoped::TreeNodeEx(
      "###Action",
      ImGuiTreeNodeFlags_DrawLinesFull | ImGuiTreeNodeFlags_FramePadding | ImGuiTreeNodeFlags_SpanFullWidth |
          ImGuiTreeNodeFlags_AllowOverlap | (isGroup ? 0 : ImGuiTreeNodeFlags_Leaf),
      "%s", label.c_str());
  ImGui::PopListRowStyle();

  const ImVec2 rectMin = ImGui::GetItemRectMin(), rectMax = ImGui::GetItemRectMax();
  const bool isExpanded = isGroup && scopedTreeNode;
  const bool wasJustExpanded = isExpanded && (shouldExpand || ImGui::IsItemToggledOpen());

  if (isGroup) {
    ImGui::SetItemTooltip("%s\n%s", ThunderAutoActionTypeToString(type),
                          type == ThunderAutoActionType::SEQUENTIAL_ACTION_GROUP
                              ? "Runs its actions one after another"
                              : "Runs its actions at the same time");
  }

  if (ImGui::IsItemHovered() && ImGui::IsMouseReleased(ImGuiMouseButton_Right)) {
    ImGui::OpenPopup(actionMenuID);
  }

  PresentActionDragSource(actionName, label);

  // Drop an action on the top or bottom of another one to insert it there, or on the middle of a group to add
  // it to the group.
  if (auto scopedDragTarget = ImGui::Scoped::DragDropTarget()) {
    const float fractionY = (ImGui::GetMousePos().y - rectMin.y) / (rectMax.y - rectMin.y);
    const bool isInto = isGroup && fractionY > 0.25f && (isExpanded || fractionY < 0.75f);
    const bool isBefore = fractionY < 0.5f;

    const bool canDrop = acceptActionDrop([&](const std::string& droppedActionName) -> Edit {
      if (!isInto) {
        return MakeMoveEdit(state.actionsOrder, droppedActionName, actionName, isBefore);
      }
      if (std::ranges::find(groupActions, droppedActionName) != groupActions.end()) {
        return nullptr;
      }
      return makeInsertEdit(actionName, groupActions, droppedActionName, groupActions.size());
    });
    if (canDrop) {
      const float insertY = isBefore ? rectMin.y : rectMax.y;
      m_dropPreview = isInto ? ImRect(rectMin, rectMax) : ImRect(rectMin.x, insertY, rectMax.x, insertY);
    }
  }

  // Buttons on the right.
  {
    auto scopedSpacing = ImGui::Scoped::StyleVarY(ImGuiStyleVar_ItemSpacing, 0.f);
    const float buttonSize = ImGui::GetFrameHeight();

    ImGui::SameLineRight(buttonSize * (isGroup ? 2.f : 1.f));
    if (isGroup) {
      if (ImGui::IconButton(ICON_LC_PLUS, buttonSize, false)) {
        ImGui::OpenPopup(addMenuID);
      }
      ImGui::SetItemTooltip("Add an action to %s", actionName.c_str());
      ImGui::SameLine(0.f, 0.f);
    }
    if (ImGui::IconButton(ICON_LC_ELLIPSIS_VERTICAL, buttonSize, true)) {
      ImGui::OpenPopup(actionMenuID);
    }
  }

  if (isExpanded) {
    presentGroupActions(actionName, state);
    if (wasJustExpanded) {
      // The last item is at the bottom of the group.
      ImGui::ScrollToItem(ImGuiScrollFlags_KeepVisibleEdgeY);
    }
  }
}

void ActionsPage::presentGroupActions(const std::string& groupName, const ThunderAutoProjectState& state) {
  const std::vector<std::string>& groupActions = state.getAction(groupName).actionGroup();

  if (groupActions.empty()) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("Drag actions here");
    if (auto scopedDragTarget = ImGui::Scoped::DragDropTarget()) {
      const bool canDrop = acceptActionDrop([&](const std::string& droppedActionName) {
        return makeInsertEdit(groupName, groupActions, droppedActionName, 0);
      });
      if (canDrop) {
        m_dropPreview = ImRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
      }
    }
    return;
  }

  for (size_t index = 0; index < groupActions.size(); index++) {
    const std::string& actionName = groupActions[index];
    auto scopedID = ImGui::Scoped::ID(actionName.c_str());

    const std::string label = GetActionLabel(actionName, state);

    ImGui::PushListRowStyle();
    auto scopedTreeNode = ImGui::Scoped::TreeNodeEx(
        "###Group Action",
        ImGuiTreeNodeFlags_DrawLinesFull | ImGuiTreeNodeFlags_FramePadding |
            ImGuiTreeNodeFlags_SpanFullWidth | ImGuiTreeNodeFlags_AllowOverlap | ImGuiTreeNodeFlags_Leaf,
        "%s", label.c_str());
    ImGui::PopListRowStyle();

    PresentActionDragSource(actionName, label);

    if (auto scopedDragTarget = ImGui::Scoped::DragDropTarget()) {
      const ImVec2 rectMin = ImGui::GetItemRectMin(), rectMax = ImGui::GetItemRectMax();
      const bool isBefore = ImGui::GetMousePos().y < (rectMin.y + rectMax.y) / 2.f;

      const bool canDrop = acceptActionDrop([&](const std::string& droppedActionName) {
        return makeInsertEdit(groupName, groupActions, droppedActionName, isBefore ? index : index + 1);
      });
      if (canDrop) {
        const float insertX = ImGui::GetCursorScreenPos().x;
        const float insertY = isBefore ? rectMin.y : rectMax.y;
        m_dropPreview = ImRect(insertX, insertY, rectMax.x, insertY);
      }
    }

    auto scopedSpacing = ImGui::Scoped::StyleVarY(ImGuiStyleVar_ItemSpacing, 0.f);
    const float buttonSize = ImGui::GetFrameHeight();
    ImGui::SameLineRight(buttonSize);
    if (ImGui::IconButton(ICON_LC_X, buttonSize, true)) {
      m_pendingEdit = [groupName, actionName](ThunderAutoProjectState& state) {
        ThunderAutoLogger::Info("Removing action '{}' from group '{}'", actionName, groupName);
        return state.getAction(groupName).removeGroupAction(actionName);
      };
    }
    ImGui::SetItemTooltip("Remove from %s", groupName.c_str());
  }
}

void ActionsPage::presentActionMenu(const std::string& actionName, const ThunderAutoProjectState& state) {
  auto scopedPopup = ImGui::Scoped::Popup("Action Menu");
  if (!scopedPopup) {
    return;
  }

  if (ImGui::MenuItem(ICON_LC_PENCIL "  Rename")) {
    m_event = Event::RENAME_ACTION;
    m_eventActionName = actionName;
  }

  if (auto scopedMenu = ImGui::Scoped::Menu(ICON_LC_PAPERCLIP "  Type")) {
    const ThunderAutoActionType currentType = state.getAction(actionName).type();

    using enum ThunderAutoActionType;
    for (const ThunderAutoActionType type : {COMMAND, SEQUENTIAL_ACTION_GROUP, CONCURRENT_ACTION_GROUP}) {
      if (ImGui::MenuItem(ThunderAutoActionTypeToString(type), nullptr, type == currentType) &&
          type != currentType) {
        m_groupToExpand = actionName;
        m_pendingEdit = [actionName, type](ThunderAutoProjectState& state) {
          ThunderAutoLogger::Info("Changing type of action '{}' to {}", actionName,
                                  ThunderAutoActionTypeToString(type));
          state.getAction(actionName).setType(type);
          return true;
        };
      }
    }
  }

  if (ImGui::MenuItem(ICON_LC_TRASH "  Delete")) {
    m_pendingEdit = [actionName](ThunderAutoProjectState& state) {
      ThunderAutoLogger::Info("Deleting action '{}'", actionName);
      state.removeAction(actionName);
      return true;
    };
  }
}

void ActionsPage::presentAddToGroupMenu(const std::string& groupName, const ThunderAutoProjectState& state) {
  auto scopedPopup = ImGui::Scoped::Popup("Add Menu");
  if (!scopedPopup) {
    return;
  }

  const std::vector<std::string>& groupActions = state.getAction(groupName).actionGroup();

  for (const std::string& actionName : state.actionsOrder) {
    const bool canAdd =
        actionName != groupName && std::ranges::find(groupActions, actionName) == groupActions.end();
    auto scopedID = ImGui::Scoped::ID(actionName.c_str());
    const std::string label = GetActionLabel(actionName, state) + "###Add";
    if (ImGui::MenuItem(label.c_str(), nullptr, false, canAdd)) {
      m_pendingEdit = makeInsertEdit(groupName, groupActions, actionName, groupActions.size());
    }
  }

  ImGui::Separator();

  if (ImGui::MenuItem("+ New Action")) {
    m_event = Event::NEW_ACTION_ADD_TO_GROUP;
    m_eventActionName = groupName;
    m_groupToExpand = groupName;
  }
}

bool ActionsPage::acceptActionDrop(const std::function<Edit(const std::string&)>& makeEdit) {
  const ImGuiPayload* payload = ImGui::GetDragDropPayload();
  if (!payload || !payload->IsDataType("Action")) {
    return false;
  }

  Edit edit = makeEdit(static_cast<const char*>(payload->Data));
  if (!edit) {
    return false;
  }

  payload = ImGui::AcceptDragDropPayload(
      "Action", ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect);
  if (!payload) {
    return false;
  }
  if (payload->IsDelivery()) {
    m_pendingEdit = std::move(edit);
  }
  return true;
}

ActionsPage::Edit ActionsPage::MakeMoveEdit(const std::vector<std::string>& actionsOrder,
                                            const std::string& actionName,
                                            const std::string& otherActionName,
                                            bool isBefore) {
  const auto actionIt = std::ranges::find(actionsOrder, actionName);
  const auto otherActionIt = std::ranges::find(actionsOrder, otherActionName);
  if (actionIt == actionsOrder.end() || otherActionIt == actionsOrder.end()) {
    return nullptr;
  }

  const auto insertIt = isBefore ? otherActionIt : std::next(otherActionIt);
  if (insertIt == actionIt || insertIt == std::next(actionIt)) {
    return nullptr;
  }

  return [=](ThunderAutoProjectState& state) {
    ThunderAutoLogger::Info("Move action '{}' {} action '{}'", actionName, isBefore ? "before" : "after",
                            otherActionName);
    if (isBefore) {
      state.moveActionBeforeOther(actionName, otherActionName);
    } else {
      state.moveActionAfterOther(actionName, otherActionName);
    }
    return true;
  };
}

ActionsPage::Edit ActionsPage::makeInsertEdit(const std::string& groupName,
                                              const std::vector<std::string>& groupActions,
                                              const std::string& actionName,
                                              size_t index) {
  if (actionName == groupName) {
    return nullptr;
  }

  std::vector<std::string> newGroupActions = groupActions;
  const auto actionIt = std::ranges::find(newGroupActions, actionName);
  if (actionIt != newGroupActions.end()) {
    const size_t oldIndex = std::distance(newGroupActions.begin(), actionIt);
    newGroupActions.erase(actionIt);
    if (oldIndex < index) {
      index--;
    }
  }
  newGroupActions.insert(newGroupActions.begin() + index, actionName);
  if (newGroupActions == groupActions) {
    return nullptr;
  }

  return [this, groupName, actionName, newGroupActions](ThunderAutoProjectState& state) {
    ThunderAutoLogger::Info("Inserting action '{}' into group '{}'", actionName, groupName);
    state.getAction(groupName).setActionGroup(newGroupActions);
    if (!verifyAddedGroupAction(state, groupName, actionName)) {
      return false;
    }
    m_groupToExpand = groupName;
    return true;
  };
}

bool ActionsPage::verifyAddedGroupAction(const ThunderAutoProjectState& state,
                                         const std::string& groupActionName,
                                         const std::string& addedActionName) {
  m_eventActionRecursionPath = state.findActionRecursionPath(addedActionName);
  if (!m_eventActionRecursionPath.empty()) {
    m_event = Event::INVALID_OPERATION_RECURSIVE_ACTION;
    m_eventActionName = groupActionName;
    return false;
  }

  return true;
}
