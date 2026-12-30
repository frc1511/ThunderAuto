#pragma once

#include <ThunderAuto/DocumentEditManager.hpp>
#include <ThunderLibCore/Auto/ThunderAutoMode.hpp>
#include <ThunderLibCore/Auto/ThunderAutoProject.hpp>
#include <memory>
#include <optional>
#include <string>

using namespace thunder::core;

/**
 * Searchable menu of everything that can be added to the current auto mode as a step.
 *
 * Unlike the other popups, this isn't modal, and is presented by the Properties page instead of App.
 */
class AddAutoModeStepPopup {
  DocumentEditManager& m_history;

  bool m_shouldOpen = false;

  // Where to add the step. If not specified, it's added after the selected step.
  std::optional<ThunderAutoModeStepDirectoryPath> m_directoryPath;

  char m_searchBuffer[256] = "";

 public:
  explicit AddAutoModeStepPopup(DocumentEditManager& history) : m_history(history) {}

  /**
   * Opens the menu the next time it's presented, to add a step after the selected step (or to the end of the
   * auto mode if no step is selected).
   */
  void open() noexcept;

  /**
   * Opens the menu the next time it's presented, to add a step to the end of a branch.
   */
  void openForBranch(ThunderAutoModeStepDirectoryPath directoryPath) noexcept;

  /**
   * @return whether a step was added.
   */
  bool present();

 private:
  /**
   * Where the step will be added.
   */
  struct Location {
    ThunderAutoModeStepDirectoryPath directoryPath;
    size_t stepIndex;
  };

  Location findLocation(ThunderAutoProjectState& state) const;

  std::string describeLocation(ThunderAutoProjectState& state, const Location& location) const;

  std::unique_ptr<ThunderAutoModeStep> presentStepList(const ThunderAutoProjectState& state,
                                                       const Location& location,
                                                       bool addFirstMatch) const;
};

/**
 * Make a step that runs a trajectory or action, or checks a condition.
 */
std::unique_ptr<ThunderAutoModeStep> MakeAutoModeStep(ThunderAutoModeStepType type, const std::string& name);

/**
 * Get the name of a branch, as it's shown in the list of steps.
 */
std::string GetAutoModeBranchLabel(const ThunderAutoModeStepDirectoryPath::Node& branch);

/**
 * Get the name of whatever a step runs, or the condition that it checks. Empty if nothing is selected.
 */
const std::string& GetAutoModeStepItemName(const ThunderAutoModeStep& step);

/**
 * Get the icon for a type of step.
 */
const char* GetAutoModeStepIcon(ThunderAutoModeStepType type);
