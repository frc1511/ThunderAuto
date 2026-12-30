#include "ImGuiTestFixture.hpp"

#include <ThunderAuto/FontLibrary.hpp>
#include <ThunderAuto/UISizes.hpp>
#include <catch2/catch_test_macros.hpp>
#include <imgui_internal.h>
#include <cmath>

// Tall enough that nothing has to be scrolled into view.
static constexpr ImVec2 kDisplaySize(1300.f, 2000.f);

// ImGui hides new windows for a frame to figure out their size.
static constexpr int kFramesUntilVisible = 2;

ImGuiTestFixture::ImGuiTestFixture() {
  ImGui::CreateContext();

  ImGuiIO& io = ImGui::GetIO();
  io.DisplaySize = kDisplaySize;
  io.DeltaTime = 1.f / 60.f;
  io.IniFilename = nullptr;
  io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
  io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;

  FontLibrary& fonts = FontLibrary::get();
  fonts.regularFont = fonts.boldFont = fonts.bigFont = io.Fonts->AddFontDefault();

  // The real sizes are set by Graphics, which isn't part of the tests. These only have to be large enough for
  // everything to be visible.
  ImGuiStyle& style = ImGui::GetStyle();
  for (float& size : style.UserSizes) {
    size = 300.f;
  }
  style.UserSizes[UISIZE_TITLEBAR_BUTTON_WIDTH] = 47.f;
  style.UserSizes[UISIZE_TITLEBAR_FRAME_PADDING_Y] = 10.f;
  style.UserSizes[UISIZE_DRAG_POINT_RADIUS] = 7.f;
  style.UserSizes[UISIZE_LINE_THICKNESS] = 3.f;
  style.UserSizes[UISIZE_AUTO_MODE_STEP_NUMBER_RADIUS] = 8.f;
  style.UserSizes[UISIZE_SELECTABLE_LIST_ITEM_SPACING_Y] = 6.f;
  style.UserSizes[UISIZE_ACTIONS_PAGE_ACTIONS_GROUP_CHILD_WINDOW_START_SIZE_Y] = 100.f;
  style.UserSizes[UISIZE_NEW_ACTION_POPUP_CHILD_WINDOW_START_SIZE_Y] = 100.f;
  style.UserSizes[UISIZE_FIELD_NORMAL_LEFT_COLUMN_WIDTH] = 100.f;
  style.UserSizes[UISIZE_INDENT_SMALL] = 5.f;
  style.UserSizes[UISIZE_INDENT_MEDIUM] = 10.f;
  style.UserSizes[UISIZE_INDENT_LARGE] = 20.f;
}

ImGuiTestFixture::~ImGuiTestFixture() {
  FontLibrary& fonts = FontLibrary::get();
  fonts.regularFont = fonts.boldFont = fonts.bigFont = nullptr;
  ImGui::DestroyContext();
}

void ImGuiTestFixture::runFrames(int count) {
  for (int i = 0; i < count; i++) {
    ImGui::NewFrame();
    m_presentFunc();
    ImGui::Render();

    // Pretend to be a renderer that uploads font textures.
    for (ImTextureData* texture : *ImGui::GetDrawData()->Textures) {
      if (texture->Status == ImTextureStatus_WantDestroy) {
        texture->SetStatus(ImTextureStatus_Destroyed);
      } else {
        texture->SetTexID(1);
        texture->SetStatus(ImTextureStatus_OK);
      }
    }
  }
}

static ImGuiWindow* FindOpenWindow(const std::string& name) {
  for (ImGuiWindow* window : ImGui::GetCurrentContext()->Windows) {
    if (window->Active && !window->Hidden && std::string(window->Name).find(name) != std::string::npos) {
      return window;
    }
  }
  return nullptr;
}

bool ImGuiTestFixture::isWindowOpen(const std::string& windowName) {
  runFrames(kFramesUntilVisible);
  return FindOpenWindow(windowName) != nullptr;
}

bool ImGuiTestFixture::moveMouseOverWindowUntil(const std::string& windowName,
                                                const std::function<bool()>& condition) {
  runFrames(kFramesUntilVisible);

  const ImGuiWindow* window = FindOpenWindow(windowName);
  REQUIRE(window != nullptr);

  const ImRect rect = window->Rect();
  for (float y = rect.Min.y + 4.f; y < rect.Max.y; y += 8.f) {
    for (float x = rect.Min.x + 6.f; x < rect.Max.x; x += 12.f) {
      ImGui::GetIO().AddMousePosEvent(x, y);
      runFrames();
      if (condition())
        return true;
    }
  }
  return false;
}

ImGuiTestFixture::ItemBounds ImGuiTestFixture::findItem(const ItemPath& path) {
  std::string pathDescription = path.window;
  for (const auto& pathID : path.ids) {
    const std::string* str = std::get_if<std::string>(&pathID);
    pathDescription += " > " + (str ? *str : std::to_string(std::get<int>(pathID)));
  }
  INFO("Item: " << pathDescription);

  runFrames(kFramesUntilVisible);

  const ImGuiWindow* window = FindOpenWindow(path.window);
  REQUIRE(window != nullptr);

  ImGuiID id = window->ID;
  for (const auto& pathID : path.ids) {
    if (const std::string* str = std::get_if<std::string>(&pathID)) {
      id = ImHashStr(str->c_str(), 0, id);
    } else {
      id = ImHashData(&std::get<int>(pathID), sizeof(int), id);
    }
  }

  // ImGui doesn't keep track of where items are, so move the mouse over the window until it hovers the item.
  // This also works for disabled items, which won't react to the click just like in the real app.
  auto isHovered = [&]() { return ImGui::GetCurrentContext()->HoveredId == id; };
  REQUIRE(moveMouseOverWindowUntil(path.window, isHovered));

  // Find the edges of the item.
  ImGuiIO& io = ImGui::GetIO();
  const ImVec2 position = io.MousePos;
  auto findEdge = [&](float direction) {
    float y = position.y;
    do {
      y += direction;
      io.AddMousePosEvent(position.x, y);
      runFrames();
    } while (isHovered());
    return y - direction;
  };
  const ItemBounds bounds{.x = position.x, .minY = findEdge(-1.f), .maxY = findEdge(1.f)};

  io.AddMousePosEvent(position.x, position.y);
  runFrames(2);
  return bounds;
}

void ImGuiTestFixture::click(const ItemPath& path, ImGuiMouseButton button) {
  findItem(path);

  ImGuiIO& io = ImGui::GetIO();
  io.AddMouseButtonEvent(button, true);
  runFrames();
  io.AddMouseButtonEvent(button, false);
  runFrames(2);
}

void ImGuiTestFixture::type(const ItemPath& path, const std::string& text) {
  click(path);
  typeIntoFocused(text);
}

void ImGuiTestFixture::typeIntoFocused(const std::string& text) {
  runFrames(kFramesUntilVisible);
  ImGui::GetIO().AddInputCharactersUTF8(text.c_str());
  runFrames(2);
}

void ImGuiTestFixture::pressKey(ImGuiKey key) {
  ImGui::GetIO().AddKeyEvent(key, true);
  runFrames();
  ImGui::GetIO().AddKeyEvent(key, false);
  runFrames(2);
}

void ImGuiTestFixture::drag(const ItemPath& path, const ItemPath& targetPath, float fractionY) {
  const ItemBounds target = findItem(targetPath);
  drag(path, ImVec2(target.x, std::lerp(target.minY, target.maxY, fractionY)));
}

void ImGuiTestFixture::drag(const ItemPath& path, ImVec2 targetPosition) {
  findItem(path);

  ImGuiIO& io = ImGui::GetIO();
  // Stay clear of the arrow of tree nodes, because clicking on that expands or collapses them.
  io.AddMousePosEvent(io.MousePos.x + 40.f, io.MousePos.y);
  runFrames(2);
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  runFrames();
  io.AddMousePosEvent(io.MousePos.x + 20.f, io.MousePos.y);
  runFrames();
  io.AddMousePosEvent(targetPosition.x, targetPosition.y);
  runFrames(3);
  io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  runFrames(3);
}
