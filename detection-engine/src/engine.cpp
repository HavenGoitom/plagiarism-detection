#include "engine.hpp"

#include "graph.hpp"
#include "inverted_index.hpp"
#include "rabin_karp.hpp"
#include "ranking.hpp"
#include "similarity.hpp"
#include "tokenizer.hpp"
#include "winnowing.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace scpde {
namespace {

constexpr int kMinK = 3;
constexpr int kMaxK = 15;
constexpr int kMinWindow = 1;
constexpr int kMaxWindow = 20;
constexpr int kMaxTopK = 100;
constexpr int kMaxSubmissions = 100;
constexpr int kMaxSourceBytes = 2000000;
constexpr int kMaxReportedFingerprints = 2000;
constexpr int kMaxFragments = 12;

struct Parameters {
  int k = 5;
  int window = 4;
  double threshold = 0.6;
  int topK = 25;
};

struct Span {
  int startLine = 1;
  int endLine = 1;
};

struct Document {
  std::string id;
  std::string filename;
  std::string source;
  std::vector<Token> tokens;
  std::vector<KGram> grams;
  std::vector<Fingerprint> fingerprints;
  std::unordered_set<std::uint64_t> hashes;
  std::unordered_map<std::uint64_t, std::vector<Span>> spans;
  std::string note;
};

struct RawFragment {
  int leftStart = 1;
  int leftEnd = 1;
  int rightStart = 1;
  int rightEnd = 1;
  std::uint64_t hash = 0;
};

struct MergedFragment {
  int leftStart = 1;
  int leftEnd = 1;
  int rightStart = 1;
  int rightEnd = 1;
  std::vector<std::uint64_t> hashes;
};

struct PairScore {
  int left = 0;
  int right = 0;
  double similarity = 0;
  double unweighted = 0;
  int shared = 0;
  std::vector<std::uint64_t> hashes;
};

double round6(double value) { return std::round(value * 1000000.0) / 1000000.0; }

std::string hexHash(std::uint64_t hash) {
  std::ostringstream out;
  out << std::hex << std::setfill('0') << std::setw(16)
      << static_cast<unsigned long long>(hash);
  return out.str();
}

int readInt(const Json& json, const char* primary, const char* alternate, int fallback) {
  const Json* value = json.find(primary);
  if ((!value || value->isNull()) && alternate) value = json.find(alternate);
  if (!value || value->isNull()) return fallback;
  return value->asInt();
}

double readNumber(const Json& json, const char* key, double fallback) {
  const Json* value = json.find(key);
  if (!value || value->isNull()) return fallback;
  return value->asNumber();
}

Parameters readParameters(const Json& request) {
  if (request.type() != Json::Type::Object) {
    throw std::runtime_error("request must be a JSON object");
  }
  Parameters params;
  params.k = readInt(request, "k", nullptr, params.k);
  params.window = readInt(request, "window", "windowSize", params.window);
  params.topK = readInt(request, "topK", nullptr, params.topK);
  params.threshold = readNumber(request, "threshold", params.threshold);
  if (params.k < kMinK || params.k > kMaxK) {
    throw std::runtime_error("k must be an integer from 3 to 15");
  }
  if (params.window < kMinWindow || params.window > kMaxWindow) {
    throw std::runtime_error("window must be an integer from 1 to 20");
  }
  if (params.topK < 1 || params.topK > kMaxTopK) {
    throw std::runtime_error("topK must be an integer from 1 to 100");
  }
  if (!std::isfinite(params.threshold) || params.threshold < 0 || params.threshold > 1) {
    throw std::runtime_error("threshold must be a number from 0 to 1");
  }
  params.threshold = round6(params.threshold);
  return params;
}

std::vector<std::string> splitLines(const std::string& source) {
  std::vector<std::string> lines;
  std::string current;
  for (char c : source) {
    if (c == '\n') {
      lines.push_back(current);
      current.clear();
    } else if (c != '\r') {
      current.push_back(c);
    }
  }
  if (!current.empty() || lines.empty()) lines.push_back(current);
  return lines;
}

std::string excerpt(const std::vector<std::string>& lines, int startLine, int endLine) {
  if (lines.empty()) return "";
  startLine = std::max(1, std::min(startLine, static_cast<int>(lines.size())));
  endLine = std::max(startLine, std::min(endLine, static_cast<int>(lines.size())));
  std::string text;
  for (int line = startLine; line <= endLine; ++line) {
    std::string piece = lines[static_cast<std::size_t>(line - 1)];
    if (piece.size() > 180) piece.resize(180);
    if (!text.empty()) text.push_back('\n');
    text += piece;
    if (text.size() > 600) {
      text.resize(600);
      text += "...";
      break;
    }
  }
  return text;
}

std::vector<Document> readDocuments(const Json& request, const Parameters& params) {
  const Json* submissions = request.find("submissions");
  if (!submissions || submissions->type() != Json::Type::Array) {
    throw std::runtime_error("submissions must be an array");
  }
  const auto& items = submissions->asArray();
  if (items.size() > static_cast<std::size_t>(kMaxSubmissions)) {
    throw std::runtime_error("too many submissions");
  }
  std::vector<Document> documents;
  std::unordered_set<std::string> seenIds;
  for (const Json& item : items) {
    if (item.type() != Json::Type::Object) {
      throw std::runtime_error("each submission must be an object");
    }
    const Json* id = item.find("id");
    const Json* source = item.find("source");
    if (!id || id->type() != Json::Type::String || id->asString().empty()) {
      throw std::runtime_error("each submission needs a non-empty string id");
    }
    if (!source || source->type() != Json::Type::String) {
      throw std::runtime_error("each submission needs a string source");
    }
    if (!seenIds.insert(id->asString()).second) {
      throw std::runtime_error("duplicate submission id: " + id->asString());
    }
    if (source->asString().size() > static_cast<std::size_t>(kMaxSourceBytes)) {
      throw std::runtime_error("submission source is too large: " + id->asString());
    }
    Document document;
    document.id = id->asString();
    const Json* filename = item.find("filename");
    document.filename = filename && filename->type() == Json::Type::String &&
                                !filename->asString().empty()
                            ? filename->asString()
                            : "submission.cpp";
    document.source = source->asString();
    document.tokens = tokenize(document.source);
    document.grams = rabinKarpKGrams(document.tokens, params.k);
    document.fingerprints = winnow(document.grams, params.window);
    for (const Fingerprint& fingerprint : document.fingerprints) {
      document.hashes.insert(fingerprint.hash);
      document.spans[fingerprint.hash].push_back(
          Span{fingerprint.startLine, fingerprint.endLine});
    }
    if (static_cast<int>(document.tokens.size()) < params.k) {
      document.note = "Fewer than k tokens, so this file produced no k-grams.";
    }
    documents.push_back(std::move(document));
  }
  return documents;
}

std::vector<MergedFragment> mergeFragments(std::vector<RawFragment> raw) {
  std::sort(raw.begin(), raw.end(), [](const RawFragment& a, const RawFragment& b) {
    if (a.leftStart != b.leftStart) return a.leftStart < b.leftStart;
    if (a.rightStart != b.rightStart) return a.rightStart < b.rightStart;
    return a.leftEnd < b.leftEnd;
  });
  std::vector<MergedFragment> merged;
  for (const RawFragment& item : raw) {
    if (!merged.empty() && item.leftStart <= merged.back().leftEnd + 2 &&
        item.rightStart <= merged.back().rightEnd + 2) {
      MergedFragment& last = merged.back();
      last.leftStart = std::min(last.leftStart, item.leftStart);
      last.rightStart = std::min(last.rightStart, item.rightStart);
      last.leftEnd = std::max(last.leftEnd, item.leftEnd);
      last.rightEnd = std::max(last.rightEnd, item.rightEnd);
      last.hashes.push_back(item.hash);
      continue;
    }
    merged.push_back(
        MergedFragment{item.leftStart, item.leftEnd, item.rightStart, item.rightEnd, {item.hash}});
  }
  std::sort(merged.begin(), merged.end(), [](const MergedFragment& a, const MergedFragment& b) {
    const int spanA = (a.leftEnd - a.leftStart) + (a.rightEnd - a.rightStart);
    const int spanB = (b.leftEnd - b.leftStart) + (b.rightEnd - b.rightStart);
    return spanA > spanB;
  });
  if (merged.size() > static_cast<std::size_t>(kMaxFragments)) {
    merged.resize(static_cast<std::size_t>(kMaxFragments));
  }
  std::sort(merged.begin(), merged.end(), [](const MergedFragment& a, const MergedFragment& b) {
    if (a.leftStart != b.leftStart) return a.leftStart < b.leftStart;
    return a.rightStart < b.rightStart;
  });
  return merged;
}

Json fragmentJson(const Document& left, const Document& right, const MergedFragment& fragment,
                  const std::vector<std::string>& leftLines,
                  const std::vector<std::string>& rightLines) {
  Json json = Json::object();
  Json leftSide = Json::object();
  leftSide["startLine"] = Json::number(fragment.leftStart);
  leftSide["endLine"] = Json::number(fragment.leftEnd);
  leftSide["excerpt"] = Json::string(excerpt(leftLines, fragment.leftStart, fragment.leftEnd));
  Json rightSide = Json::object();
  rightSide["startLine"] = Json::number(fragment.rightStart);
  rightSide["endLine"] = Json::number(fragment.rightEnd);
  rightSide["excerpt"] =
      Json::string(excerpt(rightLines, fragment.rightStart, fragment.rightEnd));
  Json hashes = Json::array();
  std::vector<std::uint64_t> unique = fragment.hashes;
  std::sort(unique.begin(), unique.end());
  unique.erase(std::unique(unique.begin(), unique.end()), unique.end());
  for (std::size_t i = 0; i < unique.size() && i < 8; ++i) {
    hashes.push(Json::string(hexHash(unique[i])));
  }
  json["left"] = std::move(leftSide);
  json["right"] = std::move(rightSide);
  json["fingerprintHashes"] = std::move(hashes);
  json["note"] = Json::string(
      "Shared winnowed fingerprints cover these original lines in " + left.filename +
      " and " + right.filename + ".");
  return json;
}

std::string reviewExplanation(const PairScore& pair, int leftCount, int rightCount,
                              double threshold, bool flagged) {
  std::ostringstream text;
  text << std::fixed << std::setprecision(4);
  text << "Weighted Jaccard similarity is " << pair.similarity
       << " across IDF-weighted winnowed fingerprints (" << pair.shared
       << " shared, " << leftCount << " on the left, " << rightCount
       << " on the right). Unweighted Jaccard is " << pair.unweighted << ". ";
  if (flagged) {
    text << "The score meets the review threshold of " << threshold
         << " and is flagged for human review. This is not a determination of plagiarism.";
  } else {
    text << "The score is below the review threshold of " << threshold
         << " and is not flagged. This is not a determination of plagiarism.";
  }
  return text.str();
}

Json failure(const std::string& message) {
  Json json = Json::object();
  json["ok"] = Json::boolean(false);
  json["error"] = Json::string(message);
  json["disclaimer"] = Json::string(kDisclaimer);
  return json;
}

}  // namespace

Json analyze(const Json& request) {
  try {
    const Parameters params = readParameters(request);
    std::vector<Document> documents = readDocuments(request, params);

    std::vector<std::unordered_set<std::uint64_t>> sets;
    sets.reserve(documents.size());
    for (const Document& document : documents) sets.push_back(document.hashes);
    const InvertedIndex index = buildInvertedIndex(sets);

    std::vector<PairScore> pairs;
    pairs.reserve(index.candidates.size());
    double maxSimilarity = 0;
    for (const auto& candidate : index.candidates) {
      const Document& left = documents[static_cast<std::size_t>(candidate.first)];
      const Document& right = documents[static_cast<std::size_t>(candidate.second)];
      SimilarityScore scored = weightedJaccard(left.hashes, right.hashes,
                                               index.documentFrequency,
                                               static_cast<int>(documents.size()));
      scored.weightedJaccard = round6(scored.weightedJaccard);
      scored.unweightedJaccard = round6(scored.unweightedJaccard);
      if (scored.weightedJaccard <= 0) continue;
      maxSimilarity = std::max(maxSimilarity, scored.weightedJaccard);
      pairs.push_back(PairScore{candidate.first, candidate.second, scored.weightedJaccard,
                                scored.unweightedJaccard, scored.sharedFingerprints,
                                std::move(scored.sharedHashes)});
    }

    Graph graph(static_cast<int>(documents.size()));
    int flaggedCount = 0;
    for (const PairScore& pair : pairs) {
      if (pair.similarity < params.threshold) continue;
      ++flaggedCount;
      graph.addUndirectedEdge(pair.left, pair.right);
    }
    const auto bfs = graph.bfsComponents();
    const auto dfs = graph.dfsComponents();
    const bool confirmed = samePartition(bfs, dfs);

    std::vector<RankKey> keys;
    keys.reserve(pairs.size());
    for (const PairScore& pair : pairs) {
      keys.push_back(RankKey{pair.similarity, pair.shared});
    }
    const std::vector<std::size_t> ranked = rankDescending(keys);
    const std::size_t keep = std::min(
        ranked.size(),
        std::max(static_cast<std::size_t>(params.topK), static_cast<std::size_t>(flaggedCount)));

    std::vector<std::vector<std::string>> lines;
    lines.reserve(documents.size());
    for (const Document& document : documents) lines.push_back(splitLines(document.source));

    Json matches = Json::array();
    for (std::size_t rank = 0; rank < keep; ++rank) {
      const PairScore& pair = pairs[ranked[rank]];
      const Document& left = documents[static_cast<std::size_t>(pair.left)];
      const Document& right = documents[static_cast<std::size_t>(pair.right)];
      const bool flagged = pair.similarity >= params.threshold;
      std::vector<RawFragment> raw;
      for (const std::uint64_t hash : pair.hashes) {
        const auto leftSpans = left.spans.find(hash);
        const auto rightSpans = right.spans.find(hash);
        if (leftSpans == left.spans.end() || rightSpans == right.spans.end()) continue;
        const std::size_t occurrences =
            std::min<std::size_t>({leftSpans->second.size(), rightSpans->second.size(), 3});
        for (std::size_t i = 0; i < occurrences; ++i) {
          const Span& a = leftSpans->second[i];
          const Span& b = rightSpans->second[i];
          raw.push_back(RawFragment{a.startLine, a.endLine, b.startLine, b.endLine, hash});
        }
      }
      Json fragments = Json::array();
      for (const MergedFragment& fragment : mergeFragments(std::move(raw))) {
        fragments.push(fragmentJson(left, right, fragment, lines[static_cast<std::size_t>(pair.left)],
                                    lines[static_cast<std::size_t>(pair.right)]));
      }

      Json match = Json::object();
      match["rank"] = Json::number(static_cast<double>(rank + 1));
      match["leftSubmissionId"] = Json::string(left.id);
      match["rightSubmissionId"] = Json::string(right.id);
      match["leftFilename"] = Json::string(left.filename);
      match["rightFilename"] = Json::string(right.filename);
      match["similarity"] = Json::number(pair.similarity);
      match["unweightedJaccard"] = Json::number(pair.unweighted);
      match["sharedFingerprints"] = Json::number(pair.shared);
      match["leftFingerprintCount"] = Json::number(static_cast<double>(left.hashes.size()));
      match["rightFingerprintCount"] = Json::number(static_cast<double>(right.hashes.size()));
      match["flaggedForHumanReview"] = Json::boolean(flagged);
      match["reviewLabel"] = Json::string(flagged ? "flagged_for_human_review"
                                                  : "below_review_threshold");
      match["explanation"] = Json::string(reviewExplanation(
          pair, static_cast<int>(left.hashes.size()), static_cast<int>(right.hashes.size()),
          params.threshold, flagged));
      match["fragments"] = std::move(fragments);
      matches.push(std::move(match));
    }

    Json clusters = Json::array();
    int clusterId = 0;
    std::vector<std::vector<int>> ordered = bfs;
    for (std::vector<int>& component : ordered) {
      std::sort(component.begin(), component.end());
    }
    std::sort(ordered.begin(), ordered.end(), [](const std::vector<int>& a, const std::vector<int>& b) {
      if (a.size() != b.size()) return a.size() > b.size();
      return a < b;
    });
    for (const std::vector<int>& component : ordered) {
      if (component.size() < 2) continue;
      ++clusterId;
      double strongest = 0;
      for (const PairScore& pair : pairs) {
        if (pair.similarity < params.threshold) continue;
        if (!std::binary_search(component.begin(), component.end(), pair.left)) continue;
        if (!std::binary_search(component.begin(), component.end(), pair.right)) continue;
        strongest = std::max(strongest, pair.similarity);
      }
      Json ids = Json::array();
      Json filenames = Json::array();
      for (const int index : component) {
        ids.push(Json::string(documents[static_cast<std::size_t>(index)].id));
        filenames.push(Json::string(documents[static_cast<std::size_t>(index)].filename));
      }
      Json cluster = Json::object();
      cluster["clusterId"] = Json::number(clusterId);
      cluster["submissionIds"] = std::move(ids);
      cluster["filenames"] = std::move(filenames);
      cluster["size"] = Json::number(static_cast<double>(component.size()));
      cluster["strongestSimilarity"] = Json::number(strongest);
      cluster["discoveredBy"] = Json::string("bfs");
      cluster["confirmedByDfs"] = Json::boolean(confirmed);
      cluster["explanation"] = Json::string(
          "These submissions form a connected group of pairwise scores at or above the "
          "review threshold. The group was found with BFS on an adjacency list and "
          "cross-checked with DFS. A person should review the group before any academic "
          "decision. This is not a determination of plagiarism.");
      clusters.push(std::move(cluster));
    }

    Json documentJson = Json::array();
    for (const Document& document : documents) {
      Json entry = Json::object();
      entry["submissionId"] = Json::string(document.id);
      entry["filename"] = Json::string(document.filename);
      entry["tokenCount"] = Json::number(static_cast<double>(document.tokens.size()));
      entry["kgramCount"] = Json::number(static_cast<double>(document.grams.size()));
      entry["fingerprintCount"] = Json::number(static_cast<double>(document.fingerprints.size()));
      entry["note"] = Json::string(document.note);
      const bool truncated =
          document.fingerprints.size() > static_cast<std::size_t>(kMaxReportedFingerprints);
      entry["fingerprintsTruncated"] = Json::boolean(truncated);
      Json fingerprints = Json::array();
      const std::size_t limit = std::min(document.fingerprints.size(),
                                         static_cast<std::size_t>(kMaxReportedFingerprints));
      for (std::size_t i = 0; i < limit; ++i) {
        const Fingerprint& fingerprint = document.fingerprints[i];
        Json item = Json::object();
        item["hash"] = Json::string(hexHash(fingerprint.hash));
        item["startLine"] = Json::number(fingerprint.startLine);
        item["endLine"] = Json::number(fingerprint.endLine);
        fingerprints.push(std::move(item));
      }
      entry["fingerprints"] = std::move(fingerprints);
      documentJson.push(std::move(entry));
    }

    Json algorithms = Json::object();
    algorithms["tokenization"] = Json::string("comment-removal-and-identifier-normalization");
    algorithms["kgrams"] = Json::string("rabin-karp-mod-2^64");
    algorithms["fingerprints"] = Json::string("winnowing-monotonic-deque");
    algorithms["retrieval"] = Json::string("inverted-index");
    algorithms["scoring"] = Json::string("weighted-jaccard-idf");
    algorithms["clustering"] = Json::string("adjacency-list-bfs-checked-by-dfs");
    algorithms["ranking"] = Json::string("binary-heap");

    Json parameters = Json::object();
    parameters["k"] = Json::number(params.k);
    parameters["window"] = Json::number(params.window);
    parameters["threshold"] = Json::number(params.threshold);
    parameters["topK"] = Json::number(params.topK);

    Json summary = Json::object();
    summary["comparisons"] = Json::number(static_cast<double>(pairs.size()));
    summary["reportedMatches"] = Json::number(static_cast<double>(keep));
    summary["flaggedCount"] = Json::number(flaggedCount);
    summary["clusterCount"] = Json::number(clusterId);
    summary["maxSimilarity"] = Json::number(maxSimilarity);

    Json report = Json::object();
    report["ok"] = Json::boolean(true);
    report["engineVersion"] = Json::string(kEngineVersion);
    report["disclaimer"] = Json::string(kDisclaimer);
    report["scoringNote"] = Json::string(
        "The primary score is weighted Jaccard similarity over winnowed Rabin-Karp "
        "k-gram fingerprints. Weights are inverse document frequencies. Code identifiers "
        "are normalized before hashing; excerpts keep the original source and line numbers. "
        "A score at or above the threshold flags the pair for human review.");
    report["algorithms"] = std::move(algorithms);
    report["parameters"] = std::move(parameters);
    report["summary"] = std::move(summary);
    report["documents"] = std::move(documentJson);
    report["matches"] = std::move(matches);
    report["clusters"] = std::move(clusters);
    return report;
  } catch (const std::exception& ex) {
    return failure(ex.what());
  }
}

}  // namespace scpde
