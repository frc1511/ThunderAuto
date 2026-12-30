#pragma once

#include <ThunderAuto/Popups/Popup.hpp>
#include <ThunderAuto/DocumentEditManager.hpp>
#include <ThunderAuto/Pages/EditorPage.hpp>
#include <ThunderLibCore/Auto/ThunderAutoProject.hpp>

using namespace thunder::core;

class NewActionPopup : public Popup {
  DocumentEditManager& m_history;

  char m_actionNameBuffer[256] = "";
  std::string m_groupName;

  ThunderAutoAction m_actionInfo;

 public:
  explicit NewActionPopup(DocumentEditManager& history) : m_history(history) {}

  const char* name() const noexcept override { return "New Action"; }

  void present(bool* running) override;

  /**
   * Prepare to create a new action.
   *
   * @param groupName The action group to add the new action to, or an empty string to not add it to a group.
   */
  void prepareForOpen(const std::string& groupName = "") {
    reset();
    m_groupName = groupName;
  }

  void reset() noexcept {
    m_groupName.clear();
    m_actionNameBuffer[0] = '\0';
    m_actionInfo = ThunderAutoAction();
  }

 private:
  void presentNameProperty();
  void presentTypeProperty();
  void presentSequentialActionGroup(const ThunderAutoProjectState& state);
  void presentConcurrentActionGroup(const ThunderAutoProjectState& state);

  // Adds the new action to a project state, and to the action group if there is one.
  void createAction(ThunderAutoProjectState& state, const std::string& actionName) const;
};

