#pragma once

#include <ThunderAuto/DocumentEditManager.hpp>
#include <ThunderAuto/Pages/Page.hpp>
#include <imgui.h>
#include <imgui_internal.h>
#include <functional>
#include <optional>

using namespace thunder::core;

class ActionsPage : public Page {
  DocumentEditManager& m_history;

 public:
  explicit ActionsPage(DocumentEditManager& history) : m_history(history) {}

  const char* name() const noexcept override { return "Actions"; }

  void present(bool* running) override;

  enum class Event {
    NONE = 0,
    RENAME_ACTION,
    NEW_ACTION,
    NEW_ACTION_ADD_TO_GROUP,
    INVALID_OPERATION_RECURSIVE_ACTION,
  };

  Event lastPresentEvent() const noexcept { return m_event; }

  /**
   * Returns the name of the action being renamed by RENAME_ACTION or the name of the action group for
   * NEW_ACTION_ADD_TO_GROUP
   */
  const std::string& eventActionName() const noexcept { return m_eventActionName; }

  /**
   * Returns the problematic path from an action back to itself for INVALID_OPERATION_RECURSIVE_ACTION
   */
  const std::list<std::string>& eventActionRecursionPath() const noexcept {
    return m_eventActionRecursionPath;
  }

 private:
  // Edits the project, and returns whether anything was changed.
  using Edit = std::function<bool(ThunderAutoProjectState&)>;

  void presentAction(const std::string& actionName, const ThunderAutoProjectState& state);
  void presentGroupActions(const std::string& groupName, const ThunderAutoProjectState& state);

  void presentActionMenu(const std::string& actionName, const ThunderAutoProjectState& state);
  void presentAddToGroupMenu(const std::string& groupName, const ThunderAutoProjectState& state);

  /**
   * Accept an action that is being dragged over the last item.
   *
   * @param makeEdit Makes the edit for when the action with the given name is dropped, or nullptr if it can't
   * be dropped here.
   *
   * @return whether it can be dropped here, in which case the caller has to set m_dropPreview.
   */
  bool acceptActionDrop(const std::function<Edit(const std::string&)>& makeEdit);

  /**
   * Make an edit that moves an action before or after another one. Returns nullptr if that changes nothing.
   */
  static Edit MakeMoveEdit(const std::vector<std::string>& actionsOrder,
                           const std::string& actionName,
                           const std::string& otherActionName,
                           bool isBefore);

  /**
   * Make an edit that adds an action to a group at an index, or moves it there if it's already in the group.
   * Returns nullptr if that changes nothing.
   */
  Edit makeInsertEdit(const std::string& groupName,
                      const std::vector<std::string>& groupActions,
                      const std::string& actionName,
                      size_t index);

  bool verifyAddedGroupAction(const ThunderAutoProjectState& state,
                              const std::string& groupActionName,
                              const std::string& addedActionName);

 private:
  Event m_event = Event::NONE;
  std::string m_eventActionName;
  std::list<std::string> m_eventActionRecursionPath;

  // Actions can't be changed while they are being presented, so changes are made afterwards.
  Edit m_pendingEdit;

  // Where to show that an action would be dropped.
  std::optional<ImRect> m_dropPreview;

  // Name of the group to expand the next time that it's presented.
  std::string m_groupToExpand;
};
