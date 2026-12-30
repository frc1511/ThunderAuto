#include "ImGuiTestFixture.hpp"

#include <ThunderAuto/FontLibrary.hpp>
#include <ThunderAuto/UISizes.hpp>
#include <catch2/catch_test_macros.hpp>
#include <imgui_internal.h>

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

void ImGuiTestFixture::click(const ItemPath& path) {
  INFO("Window: " << path.window << ", item: " << path.ids.back());

  runFrames(kFramesUntilVisible);

  const ImGuiWindow* window = FindOpenWindow(path.window);
  REQUIRE(window != nullptr);

  ImGuiID id = window->ID;
  for (const std::string& pathID : path.ids) {
    id = ImHashStr(pathID.c_str(), 0, id);
  }

  // ImGui doesn't keep track of where items are, so move the mouse over the window until it hovers the item.
  // This also works for disabled items, which won't react to the click just like in the real app.
  ImGuiIO& io = ImGui::GetIO();
  const ImRect rect = window->Rect();
  for (float y = rect.Min.y + 4.f; y < rect.Max.y; y += 8.f) {
    for (float x = rect.Min.x + 6.f; x < rect.Max.x; x += 12.f) {
      io.AddMousePosEvent(x, y);
      runFrames();

      if (ImGui::GetCurrentContext()->HoveredId == id) {
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
        runFrames();
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
        runFrames(2);
        return;
      }
    }
  }

  FAIL("Could not find item");
}

void ImGuiTestFixture::type(const ItemPath& path, const std::string& text) {
  click(path);
  ImGui::GetIO().AddInputCharactersUTF8(text.c_str());
  runFrames(2);
}
