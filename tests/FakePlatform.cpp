#include "FakePlatform.hpp"

#include <ThunderAuto/Error.hpp>
#include <ThunderAuto/Graphics/Graphics.hpp>
#include <ThunderAuto/Graphics/Texture.hpp>
#include <ThunderAuto/Platform/Platform.hpp>
#include <stb_image.h>
#include <chrono>

const std::filesystem::path& GetTestOutputPath() {
  static const std::filesystem::path path = []() {
    const auto time = std::chrono::system_clock::now().time_since_epoch().count();
    std::filesystem::path path =
        std::filesystem::current_path() / "TestOutput" / ("ThunderAutoTests_" + std::to_string(time));
    std::filesystem::create_directories(path);
    return path;
  }();
  return path;
}

//
// Platform
//

const std::pair<const char*, const char*> kThunderAutoFileFilter{"ThunderAuto Files (*.thunderauto)",
                                                                 "thunderauto"};

const char* const kThunderAutoFileExtension = ".thunderauto";

void Platform::openURL(const std::string&) noexcept {}

class FakePlatform final : public Platform {
 public:
  std::filesystem::path openFileDialog(FileType, const FileExtensionList&) noexcept override { return {}; }
  std::filesystem::path saveFileDialog(const FileExtensionList&) noexcept override { return {}; }
  std::filesystem::path getAppDataDirectory() noexcept override { return GetTestOutputPath() / "AppData"; }
};

Platform& getPlatform() noexcept {
  static FakePlatform platform;
  return platform;
}

//
// Graphics
//

class FakeGraphics final : public Graphics {
 public:
  void init(App&) override {}
  void deinit() override {}
  bool pollEvents() override { return false; }
  void beginFrame() override {}
  void endFrame() override {}
  bool isMainWindowFocused() override { return true; }
};

Graphics& getPlatformGraphics() {
  static FakeGraphics graphics;
  return graphics;
}

class FakeTexture final : public Texture {
 public:
  int width() const noexcept override { return 1600; }
  int height() const noexcept override { return 800; }
  int numChannels() const noexcept override { return 4; }

 protected:
  bool setup() noexcept override { return true; }
  bool setData(unsigned char*, int, int, int) noexcept override { return true; }
  ImTextureID textureID() const noexcept override { return 1; }
};

ImTextureID Texture::id() noexcept {
  return textureID();
}

std::unique_ptr<Texture> PlatformTexture::make() {
  return std::make_unique<FakeTexture>();
}

std::unique_ptr<Texture> PlatformTexture::make(unsigned char*, size_t) {
  return make();
}

std::unique_ptr<Texture> PlatformTexture::make(const std::filesystem::path& path) {
  // Fails for the same files as the real one.
  int width, height, numChannels;
  if (!stbi_info(path.string().c_str(), &width, &height, &numChannels)) {
    throw RuntimeError::Construct("Failed to load image from file '{}'", path.string());
  }
  return make();
}
