#pragma once

#include <imgui.h>
#include <functional>
#include <initializer_list>
#include <string>

/**
 * Runs ImGui without a window, and interacts with it using a simulated mouse and keyboard.
 *
 * Items are found the same way that ImGui identifies them: by the name of their window, followed by
 * everything on the ID stack (Scoped::ID, ScopedField names, tree nodes, etc.) and then their label.
 */
class ImGuiTestFixture {
 public:
  struct ItemPath {
    std::string window;  // Only has to be part of the window's name
    std::vector<std::string> ids;
  };

 private:
  std::function<void()> m_presentFunc;

 protected:
  ImGuiTestFixture();
  virtual ~ImGuiTestFixture();

  /**
   * Set the function that presents the UI each frame.
   */
  void setPresentFunc(std::function<void()> presentFunc) { m_presentFunc = std::move(presentFunc); }

  void runFrames(int count = 1);

  bool isWindowOpen(const std::string& windowName);

  /**
   * Click on an item with the mouse. The test fails if there is no such item.
   */
  void click(const ItemPath& path);

  /**
   * Click on a text input and type into it.
   */
  void type(const ItemPath& path, const std::string& text);
};
