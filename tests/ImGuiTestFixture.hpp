#pragma once

#include <imgui.h>
#include <functional>
#include <initializer_list>
#include <string>
#include <variant>
#include <vector>

/**
 * Runs ImGui without a window, and interacts with it using a simulated mouse and keyboard.
 *
 * Items are found the same way that ImGui identifies them: by the name of their window, followed by
 * everything on the ID stack (Scoped::ID, ScopedField names, tree nodes, etc.) and then their label. IDs are
 * either strings or indices.
 */
class ImGuiTestFixture {
 public:
  struct ItemPath {
    std::string window;  // Only has to be part of the window's name
    std::vector<std::variant<std::string, int>> ids;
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
  void click(const ItemPath& path, ImGuiMouseButton button = ImGuiMouseButton_Left);

  /**
   * Drag an item and drop it on another item.
   *
   * @param fractionY Where to drop it on the other item, from 0 (top) to 1 (bottom).
   */
  void drag(const ItemPath& path, const ItemPath& targetPath, float fractionY = 0.5f);

  /**
   * Drag an item and drop it at a position on the screen.
   */
  void drag(const ItemPath& path, ImVec2 targetPosition);

  /**
   * Move the mouse over a window from the top to the bottom, until a condition is met after presenting a
   * frame.
   *
   * @return whether the condition was met.
   */
  bool moveMouseOverWindowUntil(const std::string& windowName, const std::function<bool()>& condition);

  /**
   * Click on a text input and type into it.
   */
  void type(const ItemPath& path, const std::string& text);

  /**
   * Type into the text input that is already focused.
   */
  void typeIntoFocused(const std::string& text);

  void pressKey(ImGuiKey key);

  struct ItemBounds {
    float x, minY, maxY;  // x is somewhere inside of the item.
  };

  /**
   * Find an item on the screen, and leave the mouse over it. The test fails if there is no such item.
   */
  ItemBounds findItem(const ItemPath& path);
};
