#include "cli.hpp"
#include "engine.hpp"
#include "graph.hpp"
#include "inverted_index.hpp"
#include "json_mini.hpp"
#include "rabin_karp.hpp"
#include "ranking.hpp"
#include "similarity.hpp"
#include "tokenizer.hpp"
#include "winnowing.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

namespace {

int g_failures = 0;

void check(bool condition, const char* text, int line) {
  if (!condition) {
    std::cerr << "FAIL " << line << ": " << text << "\n";
    ++g_failures;
  }
}

#define CHECK(cond) check(static_cast<bool>(cond), #cond, __LINE__)

std::string joinTokens(const std::vector<scpde::Token>& tokens) {
  std::ostringstream out;
  for (std::size_t i = 0; i < tokens.size(); ++i) {
    if (i) out << ' ';
    out << tokens[i].text;
  }
  return out.str();
}

void testJson() {
  const scpde::Json parsed = scpde::Json::parse(
      " { \"ok\": true, \"n\": 2, \"items\": [\"a\\nb\", null], \"u\": \"\\u0041\" } ");
  CHECK(parsed.at("ok").asBool());
  CHECK(parsed.at("n").asInt() == 2);
  CHECK(parsed.at("items").asArray().size() == 2);
  CHECK(parsed.at("items").asArray()[0].asString() == "a\nb");
  CHECK(parsed.at("u").asString() == "A");
  const scpde::Json again = scpde::Json::parse(parsed.dump());
  CHECK(again.at("ok").asBool());
  CHECK(again.at("u").asString() == "A");
}

void testTokenizer() {
  const auto commented = scpde::tokenize(
      "int a = 1; /* comment\n"
      "still\n"
      "*/ int b = 2;\n");
  int identifiers = 0;
  int lineOfB = 0;
  for (const auto& token : commented) {
    CHECK(token.text.find("comment") == std::string::npos);
    CHECK(token.text != "still");
    if (token.text == "id") {
      ++identifiers;
      lineOfB = token.line;
    }
  }
  CHECK(identifiers == 2);
  CHECK(lineOfB == 3);

  const auto literal = scpde::tokenize("const char* s = \"a // b\";\nint q = 1;\n");
  for (const auto& token : literal) {
    CHECK(token.text != "a");
    CHECK(token.text != "b");
    CHECK(token.text != "//");
  }
  CHECK(joinTokens(literal).find("str") != std::string::npos);

  const auto renamedA = scpde::tokenize(
      "int computeTotal(int values[], int length) {\n"
      "  int total = 0;\n"
      "  return total;\n"
      "}\n");
  const auto renamedB = scpde::tokenize(
      "int addPositive(int data[], int count) {\n"
      "  int sum = 0;\n"
      "  return sum;\n"
      "}\n");
  CHECK(joinTokens(renamedA) == joinTokens(renamedB));

  const auto header = scpde::tokenize("#include <iostream>\nint value = 1;\n");
  bool sawIostream = false;
  bool sawNormalized = false;
  for (const auto& token : header) {
    if (token.text == "iostream") sawIostream = true;
    if (token.text == "id") sawNormalized = true;
  }
  CHECK(sawIostream);
  CHECK(sawNormalized);
}

void testRabinKarp() {
  const auto tokens = scpde::tokenize("int alpha = 1; int beta = alpha + 2;");
  constexpr int k = 3;
  const auto grams = scpde::rabinKarpKGrams(tokens, k);
  CHECK(grams.size() == tokens.size() - static_cast<std::size_t>(k) + 1);
  std::vector<std::uint64_t> symbols;
  for (const auto& token : tokens) symbols.push_back(scpde::tokenSymbol(token.text));
  constexpr std::uint64_t base = 911382323ull;
  for (std::size_t start = 0; start < grams.size(); ++start) {
    std::uint64_t expected = 0;
    for (int i = 0; i < k; ++i) {
      expected = expected * base + symbols[start + static_cast<std::size_t>(i)];
    }
    CHECK(grams[start].hash == expected);
    CHECK(grams[start].startLine >= 1);
  }
}

void testWinnowing() {
  std::vector<scpde::KGram> grams(3);
  grams[0].hash = 3;
  grams[1].hash = 1;
  grams[2].hash = 1;
  const auto selected = scpde::winnow(grams, 2);
  CHECK(selected.size() == 2);
  CHECK(selected[0].kgramIndex == 1);
  CHECK(selected[1].kgramIndex == 2);

  std::vector<scpde::KGram> longer(12);
  std::uint64_t hashes[] = {77, 72, 42, 17, 98, 50, 17, 98, 8, 88, 67, 39};
  for (int i = 0; i < 12; ++i) {
    longer[static_cast<std::size_t>(i)].hash = hashes[i];
    longer[static_cast<std::size_t>(i)].startLine = i + 1;
    longer[static_cast<std::size_t>(i)].endLine = i + 1;
  }
  constexpr int window = 4;
  const auto fingerprints = scpde::winnow(longer, window);
  CHECK(!fingerprints.empty());
  for (int start = 0; start + window <= 12; ++start) {
    std::uint64_t minimum = hashes[start];
    for (int i = start; i < start + window; ++i) minimum = std::min(minimum, hashes[i]);
    bool covered = false;
    for (const auto& fingerprint : fingerprints) {
      if (fingerprint.kgramIndex >= start && fingerprint.kgramIndex < start + window &&
          fingerprint.hash == minimum) {
        covered = true;
      }
    }
    CHECK(covered);
  }
}

void testIndexSimilarityGraphAndHeap() {
  std::vector<std::unordered_set<std::uint64_t>> sets = {{1, 2}, {2, 3}, {4}};
  const auto index = scpde::buildInvertedIndex(sets);
  CHECK(index.candidates.size() == 1);
  CHECK(index.candidates[0].first == 0);
  CHECK(index.candidates[0].second == 1);
  CHECK(index.documentFrequency.at(2) == 2);
  CHECK(index.documentFrequency.at(4) == 1);
  CHECK(scpde::idfWeight(4, 4) < scpde::idfWeight(1, 4));

  const auto scored = scpde::weightedJaccard(sets[0], sets[1], index.documentFrequency, 3);
  CHECK(scored.sharedFingerprints == 1);
  CHECK(std::fabs(scored.unweightedJaccard - (1.0 / 3.0)) < 1e-9);
  const double expected =
      scpde::idfWeight(2, 3) /
      (scpde::idfWeight(1, 3) + scpde::idfWeight(2, 3) + scpde::idfWeight(1, 3));
  CHECK(std::fabs(scored.weightedJaccard - expected) < 1e-9);

  scpde::Graph graph(5);
  graph.addUndirectedEdge(0, 1);
  graph.addUndirectedEdge(1, 2);
  graph.addUndirectedEdge(3, 4);
  CHECK(scpde::samePartition(graph.bfsComponents(), graph.dfsComponents()));
  int large = 0;
  for (const auto& component : graph.bfsComponents()) {
    if (component.size() == 3) ++large;
  }
  CHECK(large == 1);

  std::mt19937 rng(7);
  std::vector<int> values(50);
  for (int i = 0; i < 50; ++i) values[static_cast<std::size_t>(i)] = i;
  std::shuffle(values.begin(), values.end(), rng);
  auto lower = [](int a, int b) { return a < b; };
  scpde::BinaryHeap<int, decltype(lower)> heap(lower);
  for (int value : values) heap.push(value);
  for (int expected = 49; expected >= 0; --expected) CHECK(heap.pop() == expected);

  std::vector<scpde::RankKey> keys = {{0.2, 1}, {0.9, 0}, {0.9, 5}};
  const auto order = scpde::rankDescending(keys);
  CHECK(order.size() == 3);
  CHECK(order[0] == 2);
  CHECK(order[1] == 1);
  CHECK(order[2] == 0);
}

void testEngine() {
  const char* similarA =
      "int computeTotal(int values[], int length) {\n"
      "    int total = 0;\n"
      "    for (int index = 0; index < length; index = index + 1) {\n"
      "        if (values[index] > 0) {\n"
      "            total = total + values[index];\n"
      "        }\n"
      "    }\n"
      "    return total;\n"
      "}\n";
  const char* similarB =
      "// renamed and reformatted\n"
      "int addPositive(int data[], int count) {\n"
      "  int sum = 0;\n"
      "  for (int i = 0; i < count; i = i + 1) {\n"
      "    if (data[i] > 0) { sum = sum + data[i]; }\n"
      "  }\n"
      "  return sum;\n"
      "}\n";
  const char* unrelated =
      "struct Node { int value; Node* next; };\n"
      "int pushFront(Node** head, int value) {\n"
      "    Node* created = new Node();\n"
      "    created->value = value;\n"
      "    created->next = *head;\n"
      "    *head = created;\n"
      "    return value;\n"
      "}\n";

  scpde::Json request = scpde::Json::object();
  request["k"] = scpde::Json::number(5);
  request["window"] = scpde::Json::number(4);
  request["threshold"] = scpde::Json::number(0.6);
  scpde::Json submissions = scpde::Json::array();
  auto add = [&](const std::string& id, const std::string& filename, const char* source) {
    scpde::Json item = scpde::Json::object();
    item["id"] = scpde::Json::string(id);
    item["filename"] = scpde::Json::string(filename);
    item["source"] = scpde::Json::string(source);
    submissions.push(std::move(item));
  };
  add("a", "sum_a.cpp", similarA);
  add("b", "sum_b.cpp", similarB);
  add("c", "list_c.cpp", unrelated);
  request["submissions"] = std::move(submissions);

  const scpde::Json report = scpde::analyze(request);
  CHECK(report.at("ok").asBool());
  CHECK(report.at("disclaimer").asString().find("human review") != std::string::npos);
  CHECK(report.at("summary").at("flaggedCount").asInt() >= 1);

  const scpde::Json* similar = nullptr;
  double unrelatedScore = 0;
  for (const scpde::Json& match : report.at("matches").asArray()) {
    const std::string left = match.at("leftSubmissionId").asString();
    const std::string right = match.at("rightSubmissionId").asString();
    const bool pairAB = (left == "a" && right == "b") || (left == "b" && right == "a");
    const bool involvesC = left == "c" || right == "c";
    if (pairAB) similar = &match;
    if (involvesC) unrelatedScore = std::max(unrelatedScore, match.at("similarity").asNumber());
    CHECK(match.at("reviewLabel").asString() == "flagged_for_human_review" ||
          match.at("reviewLabel").asString() == "below_review_threshold");
    CHECK(match.at("reviewLabel").asString().find("plagiarism") == std::string::npos);
    CHECK(match.at("explanation").asString().find("not a determination of plagiarism") !=
          std::string::npos);
  }
  CHECK(similar != nullptr);
  if (similar) {
    CHECK(similar->at("similarity").asNumber() >= 0.95);
    CHECK(similar->at("similarity").asNumber() > unrelatedScore);
    CHECK(similar->at("flaggedForHumanReview").asBool());
    CHECK(similar->at("reviewLabel").asString() == "flagged_for_human_review");
    CHECK(!similar->at("fragments").asArray().empty());
    bool coversLoop = false;
    for (const scpde::Json& fragment : similar->at("fragments").asArray()) {
      const int start = fragment.at("left").at("startLine").asInt();
      const int end = fragment.at("left").at("endLine").asInt();
      CHECK(start >= 1);
      CHECK(end >= start);
      CHECK(!fragment.at("left").at("excerpt").asString().empty());
      if (start <= 3 && end >= 3) coversLoop = true;
    }
    CHECK(coversLoop);
  }

  bool clustered = false;
  for (const scpde::Json& cluster : report.at("clusters").asArray()) {
    CHECK(cluster.at("discoveredBy").asString() == "bfs");
    CHECK(cluster.at("confirmedByDfs").asBool());
    std::unordered_set<std::string> ids;
    for (const scpde::Json& id : cluster.at("submissionIds").asArray()) ids.insert(id.asString());
    if (ids.count("a") && ids.count("b") && !ids.count("c")) clustered = true;
  }
  CHECK(clustered);

  scpde::Json bad = scpde::Json::object();
  bad["k"] = scpde::Json::number(1);
  bad["submissions"] = scpde::Json::array();
  CHECK(scpde::analyze(bad).at("ok").asBool() == false);

  const auto directory = std::filesystem::temp_directory_path() / "scpde-engine-test";
  std::filesystem::create_directories(directory);
  const auto input = directory / "request.json";
  const auto output = directory / "report.json";
  {
    std::ofstream file(input);
    file << request.dump();
  }
  const std::string inputString = input.string();
  const std::string outputString = output.string();
  char* argv[] = {const_cast<char*>("detector"), const_cast<char*>("--input"),
                  const_cast<char*>(inputString.c_str()), const_cast<char*>("--output"),
                  const_cast<char*>(outputString.c_str())};
  CHECK(scpde::runCommandLine(5, argv) == 0);
  std::ifstream reportFile(output);
  std::stringstream buffer;
  buffer << reportFile.rdbuf();
  const scpde::Json fromDisk = scpde::Json::parse(buffer.str());
  CHECK(fromDisk.at("ok").asBool());
  CHECK(fromDisk.at("matches").asArray().size() >= 1);
}

}  // namespace

int main() {
  testJson();
  testTokenizer();
  testRabinKarp();
  testWinnowing();
  testIndexSimilarityGraphAndHeap();
  testEngine();
  if (g_failures) {
    std::cerr << g_failures << " assertion(s) failed\n";
    return 1;
  }
  std::cout << "all detector tests passed\n";
  return 0;
}
