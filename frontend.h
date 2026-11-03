#pragma once

#include "ast.h"
#include <memory>
#include <string>

std::unique_ptr<Program> parseSourceFile(const std::string& filename);
std::unique_ptr<Program> parseSourceString(const std::string& source);
