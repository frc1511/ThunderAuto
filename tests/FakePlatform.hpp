#pragma once

#include <filesystem>

/**
 * The directory for everything that the tests write (projects, logs, etc.). Every test run gets a new one.
 */
const std::filesystem::path& GetTestOutputPath();
