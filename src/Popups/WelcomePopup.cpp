#include <ThunderAuto/Popups/WelcomePopup.hpp>
#include <ThunderAuto/Platform/Platform.hpp>
#include <ThunderAuto/ColorPalette.hpp>
#include <ThunderAuto/Logger.hpp>
#include <IconsLucide.h>
#include <imgui.h>
#include <imgui_raii.h>

void WelcomePopup::present(bool* running) {
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), false, ImVec2(0.5f, 0.5f));

  float recentProjectsColumnWidth = GET_UISIZE(WELCOME_POPUP_RECENT_PROJECT_COLUMN_WIDTH);
  float windowWidth = GET_UISIZE(WELCOME_POPUP_WIDTH);

  bool shouldShowRecentProjects = !m_recentProjects.empty();

  if (!shouldShowRecentProjects) {
    // Make window smaller since and aren't showing recent projects.
    windowWidth -= recentProjectsColumnWidth;
    windowWidth -= GET_UISIZE(WELCOME_POPUP_WINDOW_PADDING);
    const ImGuiStyle& style = ImGui::GetStyle();
    windowWidth -= style.ItemSpacing.x * 2.f;
  }

  ImGui::SetNextWindowSizeConstraints(ImVec2(windowWidth, 0), ImVec2(windowWidth, INFINITY));
  ImGui::SetNextWindowSize(ImVec2(windowWidth, GET_UISIZE(WELCOME_POPUP_HEIGHT)));

  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(GET_UISIZE(WELCOME_POPUP_WINDOW_PADDING),
                                                          GET_UISIZE(WELCOME_POPUP_WINDOW_PADDING)));

  auto scopedWin = ImGui::Scoped::Window(
      name(), running,
      ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoDocking);

  ImGui::PopStyleVar();

  m_result = Result::NONE;
  m_recentProjectIt = std::nullopt;

  if (!scopedWin)
    return;

  if (shouldShowRecentProjects) {
    {
      auto scopedChildWindow =
          ImGui::Scoped::ChildWindow("WindowLeft", ImVec2(recentProjectsColumnWidth, 0.f));

      {
        auto scopedFont = ImGui::Scoped::Font(FontLibrary::get().boldFont, 0.f);
        ImGui::Text("Recent Projects");
        ImGui::Spacing();
      }

      {
        auto scopedChildWindow2 =
            ImGui::Scoped::ChildWindow("RecentProjects", ImVec2(0.f, 0.f), ImGuiChildFlags_Borders);

        size_t i = 0;
        for (auto projectIt = m_recentProjects.begin(); (projectIt != m_recentProjects.end());
             ++projectIt, ++i) {
          const std::filesystem::path& project = *projectIt;

          auto scopedIndexID = ImGui::Scoped::ID(static_cast<int>(i));

          ImGui::SetNextItemAllowOverlap();
          if (ImGui::Selectable(project.filename().string().c_str())) {
            ThunderAutoLogger::Info("WelcomePopup: Selected recent project: {}", project.string().c_str());
            m_result = Result::RECENT_PROJECT;
            m_recentProjectIt = projectIt;
          }

          if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal | ImGuiHoveredFlags_NoSharedDelay |
                                   ImGuiHoveredFlags_Stationary)) {
            ImGui::SetTooltip("%s", project.string().c_str());
          }
        }
      }
    }

    ImGui::SameLine();
    ImGui::Dummy(ImVec2(GET_UISIZE(WELCOME_POPUP_WINDOW_PADDING), 0.f));
    ImGui::SameLine();
  }

  {
    auto scopedChildWindow = ImGui::Scoped::ChildWindow("WindowRight");

    ImU32 redHighColor = ThunderAutoColorPalette::kRedHigh;
    ImU32 redMidColor = ThunderAutoColorPalette::kRedMid;
    ImU32 redLowColor = ThunderAutoColorPalette::kRedLow;

    auto scopedButtonColor = ImGui::Scoped::StyleColor(ImGuiCol_Button, redLowColor);
    auto scopedButtonHoveredColor = ImGui::Scoped::StyleColor(ImGuiCol_ButtonHovered, redMidColor);
    auto scopedButtonActiveColor = ImGui::Scoped::StyleColor(ImGuiCol_ButtonActive, redHighColor);

    {
      auto scopedFont =
          ImGui::Scoped::Font(FontLibrary::get().bigFont, FontLibrary::get().bigFont->LegacySize);
      ImGui::Text("Welcome to ThunderAuto");
    }

    ImGui::Text("Version " THUNDERAUTO_VERSION_STR);

    ImGui::NewLine();

    const ImVec2 buttonSize(ImGui::GetContentRegionAvail().x, ImGui::GetFrameHeight() * 1.5f);

    if (ImGui::Button(ICON_LC_FILE "  New Project", buttonSize)) {
      m_result = Result::NEW_PROJECT;
    }
    if (ImGui::Button(ICON_LC_FOLDER_OPEN "  Open Project", buttonSize)) {
      m_result = Result::OPEN_PROJECT;
    }
    if (ImGui::Button(ICON_LC_BOOK "  Documentation", buttonSize)) {
      getPlatform().openURL("https://frc1511.github.io/thunderauto");
    }
  }

  if (m_result != Result::NONE) {
    *running = false;
  }
}
