#include "cli.hpp"

#include "engine.hpp"
#include "json_mini.hpp"

#include <fstream>
#include <iostream>
#include <sstream>

namespace scpde {
namespace {

void printUsage(std::ostream& out) {
  out << "Usage: detector --input <request.json> [--output <result.json>]\n"
         "Reads a submission set and writes an explainable similarity report.\n"
         "A high score flags pairs for human review. It does not declare plagiarism.\n";
}

std::string readFile(const std::string& path) {
  std::ifstream input(path, std::ios::binary);
  if (!input) {
    throw std::runtime_error("cannot open input file");
  }
  std::ostringstream buffer;
  buffer << input.rdbuf();
  return buffer.str();
}

bool reportSucceeded(const Json& report) {
  const Json* ok = report.find("ok");
  return ok && ok->type() == Json::Type::Bool && ok->asBool();
}

}  // namespace

int runCommandLine(int argc, char** argv) {
  std::string inputPath;
  std::string outputPath;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--help" || arg == "-h") {
      printUsage(std::cout);
      return 0;
    }
    if ((arg == "--input" || arg == "--output") && i + 1 >= argc) {
      printUsage(std::cerr);
      return 2;
    }
    if (arg == "--input") {
      inputPath = argv[++i];
    } else if (arg == "--output") {
      outputPath = argv[++i];
    } else {
      std::cerr << "Unknown argument: " << arg << "\n";
      printUsage(std::cerr);
      return 2;
    }
  }
  if (inputPath.empty()) {
    printUsage(std::cerr);
    return 2;
  }

  Json report = Json::object();
  try {
    report = analyze(Json::parse(readFile(inputPath)));
  } catch (const std::exception& ex) {
    report["ok"] = Json::boolean(false);
    report["error"] = Json::string(ex.what());
    report["disclaimer"] = Json::string(kDisclaimer);
  }

  const std::string body = report.dump(2);
  if (!outputPath.empty()) {
    std::ofstream output(outputPath, std::ios::binary);
    if (!output) {
      std::cerr << "cannot open output file\n";
      return 1;
    }
    output << body;
  } else {
    std::cout << body;
  }
  if (!reportSucceeded(report)) {
    const Json* error = report.find("error");
    if (error && error->type() == Json::Type::String) {
      std::cerr << error->asString() << "\n";
    }
    return 1;
  }
  return 0;
}

}  // namespace scpde
