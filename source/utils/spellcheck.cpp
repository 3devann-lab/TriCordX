#include "utils/spellcheck.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>

namespace Utils {
namespace Spell {

namespace {

// QWERTY key positions, rows staggered like the real thing.
bool keyPos(char c, float &x, float &y) {
	static const char *rows[] = {"qwertyuiop", "asdfghjkl", "zxcvbnm"};
	static const float offset[] = {0.0f, 0.3f, 0.8f};
	for (int r = 0; r < 3; r++) {
		const char *p = strchr(rows[r], c);
		if (p && c) {
			x = (float)(p - rows[r]) + offset[r];
			y = (float)r;
			return true;
		}
	}
	return false;
}

// Built once: 0 for the same letter, 0.55 for neighbouring keys, 1 otherwise.
struct SubstitutionTable {
	float cost[26][26];
	SubstitutionTable() {
		for (int i = 0; i < 26; i++) {
			for (int j = 0; j < 26; j++) {
				float ax, ay, bx, by;
				float c = 1.0f;
				if (i == j) {
					c = 0.0f;
				} else if (keyPos((char)('a' + i), ax, ay) && keyPos((char)('a' + j), bx, by) &&
				           std::hypot(ax - bx, ay - by) < 1.35f) {
					c = 0.55f;
				}
				cost[i][j] = c;
			}
		}
	}
};

inline float substituteCost(char a, char b) {
	static const SubstitutionTable table;
	if (a == b) {
		return 0.0f;
	}
	unsigned ia = (unsigned)(a - 'a'), ib = (unsigned)(b - 'a');
	return (ia < 26 && ib < 26) ? table.cost[ia][ib] : 1.0f;
}

float indelCost(const std::string &s, size_t i) {
	char c = s[i];
	if (c == '\'') {
		return 0.3f;
	}
	// A doubled or missing double letter ("tommorow", "acomodate").
	if ((i > 0 && s[i - 1] == c) || (i + 1 < s.size() && s[i + 1] == c)) {
		return 0.5f;
	}
	return 1.0f;
}

bool firstLetterPlausible(const std::string &typed, const char *cand) {
	if (cand[0] == typed[0]) {
		return true;
	}
	if (typed.size() > 1 && cand[0] == typed[1] && cand[1] == typed[0]) {
		return true;
	}
	return substituteCost(typed[0], cand[0]) < 1.0f;
}

uint32_t letterMask(const char *w) {
	uint32_t mask = 0;
	for (; *w; w++) {
		if (*w >= 'a' && *w <= 'z') {
			mask |= 1u << (*w - 'a');
		}
	}
	return mask;
}

float limitFor(size_t length) {
	if (length <= 2) {
		return 0.0f;
	}
	if (length <= 4) {
		return 1.0f;
	}
	if (length <= 7) {
		return 1.6f;
	}
	return 2.2f;
}

} // namespace

std::string toLower(const std::string &s) {
	std::string out = s;
	for (auto &c : out) {
		if (c >= 'A' && c <= 'Z') {
			c = (char)(c - 'A' + 'a');
		}
	}
	return out;
}

bool isPlainWord(const std::string &s) {
	if (s.empty()) {
		return false;
	}
	for (char c : s) {
		bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
		if (!letter && c != '\'') {
			return false;
		}
	}
	return s[0] != '\'';
}

std::string matchCase(const std::string &word, const std::string &like) {
	if (like.empty() || word.empty()) {
		return word;
	}
	bool allUpper = like.size() > 1;
	for (char c : like) {
		if (c >= 'a' && c <= 'z') {
			allUpper = false;
		}
	}
	std::string out = word;
	if (allUpper) {
		for (auto &c : out) {
			if (c >= 'a' && c <= 'z') {
				c = (char)(c - 'a' + 'A');
			}
		}
	} else if (like[0] >= 'A' && like[0] <= 'Z' && out[0] >= 'a' && out[0] <= 'z') {
		out[0] = (char)(out[0] - 'a' + 'A');
	}
	return out;
}

float typoDistance(const std::string &a, const std::string &b, float limit) {
	const size_t n = a.size(), m = b.size();
	if (n > 31 || m > 31) {
		return limit + 1.0f;
	}
	float rows[3][32];
	float *prev2 = rows[0], *prev = rows[1], *cur = rows[2];
	prev[0] = 0;
	for (size_t j = 1; j <= m; j++) {
		prev[j] = prev[j - 1] + indelCost(b, j - 1);
	}
	for (size_t i = 1; i <= n; i++) {
		cur[0] = prev[0] + indelCost(a, i - 1);
		float rowMin = cur[0];
		for (size_t j = 1; j <= m; j++) {
			float best = prev[j - 1] + substituteCost(a[i - 1], b[j - 1]);
			best = std::min(best, prev[j] + indelCost(a, i - 1));
			best = std::min(best, cur[j - 1] + indelCost(b, j - 1));
			if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1]) {
				best = std::min(best, prev2[j - 2] + 0.45f);
			}
			cur[j] = best;
			rowMin = std::min(rowMin, best);
		}
		if (rowMin > limit) {
			return limit + 1.0f;
		}
		float *oldest = prev2;
		prev2 = prev;
		prev = cur;
		cur = oldest;
	}
	return prev[m];
}

bool Dictionary::loadFromText(const std::string &text) {
	buffer.clear();
	offsets.clear();
	ranks.clear();
	masks.clear();
	byLength.assign(26, {});
	buffer.reserve(text.size());
	size_t pos = 0;
	while (pos < text.size()) {
		size_t end = text.find('\n', pos);
		if (end == std::string::npos) {
			end = text.size();
		}
		size_t tab = text.find('\t', pos);
		if (tab != std::string::npos && tab < end && tab > pos) {
			uint32_t index = (uint32_t)offsets.size();
			size_t length = tab - pos;
			offsets.push_back((uint32_t)buffer.size());
			buffer.append(text, pos, length);
			buffer.push_back('\0');
			masks.push_back(letterMask(buffer.c_str() + offsets.back()));
			int rank = (tab + 1 < end) ? text[tab + 1] - '0' : 5;
			ranks.push_back((uint8_t)std::clamp(rank, 1, 5));
			if (length < byLength.size()) {
				byLength[length].push_back(index);
			}
		}
		pos = end + 1;
	}
	return !offsets.empty();
}

size_t Dictionary::lowerBound(const std::string &key) const {
	size_t lo = 0, hi = offsets.size();
	while (lo < hi) {
		size_t mid = (lo + hi) / 2;
		if (strcmp(wordAt(mid), key.c_str()) < 0) {
			lo = mid + 1;
		} else {
			hi = mid;
		}
	}
	return lo;
}

bool Dictionary::contains(const std::string &word) const {
	std::string lower = toLower(word);
	size_t i = lowerBound(lower);
	if (i < offsets.size() && lower == wordAt(i)) {
		return true;
	}
	return std::find(user.begin(), user.end(), lower) != user.end();
}

void Dictionary::addUserWord(const std::string &word) {
	std::string lower = toLower(word);
	if (!lower.empty() && std::find(user.begin(), user.end(), lower) == user.end()) {
		user.push_back(lower);
	}
}

std::vector<std::string> Dictionary::completions(const std::string &prefix, size_t count) const {
	std::vector<std::string> out;
	if (prefix.empty() || !loaded()) {
		return out;
	}
	std::string lower = toLower(prefix);
	std::vector<std::pair<int, uint32_t>> found;
	for (size_t i = lowerBound(lower); i < offsets.size() && found.size() < 4000; i++) {
		const char *w = wordAt(i);
		if (strncmp(w, lower.c_str(), lower.size()) != 0) {
			break;
		}
		if (strlen(w) > lower.size()) {
			// Shorter words first among equally common ones.
			found.push_back({ranks[i] * 64 + (int)std::min<size_t>(strlen(w), 63), (uint32_t)i});
		}
	}
	std::sort(found.begin(), found.end());
	for (size_t k = 0; k < found.size() && out.size() < count; k++) {
		out.push_back(matchCase(wordAt(found[k].second), prefix));
	}
	return out;
}

std::vector<Dictionary::Scored> Dictionary::scoreCandidates(const std::string &lower, float limit) const {
	std::vector<Scored> out;
	const size_t n = lower.size();
	// Swaps, doubled letters and apostrophes keep the set of letters; each substitution changes it
	// by at most two letters (cost >= 0.55) and each insertion or deletion by one (cost 1). So a
	// candidate whose letters differ by more than this cannot be within the limit.
	const uint32_t mask = letterMask(lower.c_str());
	const int maxDiff = (int)(limit / 0.55f * 2.0f);
	for (size_t len = n > 2 ? n - 2 : 1; len <= n + 2 && len < byLength.size(); len++) {
		for (uint32_t index : byLength[len]) {
			if (__builtin_popcount(mask ^ masks[index]) > maxDiff) {
				continue;
			}
			const char *cand = wordAt(index);
			if (!firstLetterPlausible(lower, cand)) {
				continue;
			}
			float d = typoDistance(lower, cand, limit);
			if (d <= limit) {
				out.push_back({d, ranks[index], index});
			}
		}
	}
	// Closeness first, but a common word wins over a rare one that is barely closer.
	std::sort(out.begin(), out.end(), [](const Scored &a, const Scored &b) {
		float sa = a.cost + 0.15f * (a.rank - 1), sb = b.cost + 0.15f * (b.rank - 1);
		return sa != sb ? sa < sb : a.index < b.index;
	});
	return out;
}

std::string Dictionary::correction(const std::string &word) const {
	if (!loaded() || !isPlainWord(word) || contains(word)) {
		return "";
	}
	std::string lower = toLower(word);
	float limit = limitFor(lower.size());
	if (limit <= 0.0f) {
		return "";
	}
	std::vector<Scored> found = scoreCandidates(lower, limit);
	if (found.empty()) {
		return "";
	}
	return matchCase(wordAt(found[0].index), word);
}

std::vector<std::string> Dictionary::corrections(const std::string &word, size_t count) const {
	std::vector<std::string> out;
	if (!loaded() || !isPlainWord(word) || word.size() < 2) {
		return out;
	}
	std::string lower = toLower(word);
	std::vector<Scored> found = scoreCandidates(lower, std::max(1.0f, limitFor(lower.size())));
	for (size_t i = 0; i < found.size() && out.size() < count; i++) {
		std::string w = wordAt(found[i].index);
		if (w != lower) {
			out.push_back(matchCase(w, word));
		}
	}
	return out;
}

std::string fixWord(const std::string &word, const std::string &before, bool capitalise) {
	static const std::unordered_map<std::string, std::string> fixes = {
	    {"i", "I"},           {"im", "I'm"},           {"i'm", "I'm"},         {"ive", "I've"},
	    {"i've", "I've"},     {"i'll", "I'll"},        {"i'd", "I'd"},         {"dont", "don't"},
	    {"cant", "can't"},    {"wont", "won't"},       {"doesnt", "doesn't"},  {"didnt", "didn't"},
	    {"isnt", "isn't"},    {"arent", "aren't"},     {"wasnt", "wasn't"},    {"werent", "weren't"},
	    {"havent", "haven't"}, {"hasnt", "hasn't"},    {"hadnt", "hadn't"},    {"couldnt", "couldn't"},
	    {"shouldnt", "shouldn't"}, {"wouldnt", "wouldn't"}, {"mustnt", "mustn't"}, {"thats", "that's"},
	    {"whats", "what's"},  {"theres", "there's"},   {"heres", "here's"},    {"wheres", "where's"},
	    {"whos", "who's"},    {"youre", "you're"},     {"theyre", "they're"},  {"youve", "you've"},
	    {"weve", "we've"},    {"theyve", "they've"},   {"youll", "you'll"},    {"theyll", "they'll"},
	    {"itll", "it'll"},    {"shouldve", "should've"}, {"couldve", "could've"}, {"wouldve", "would've"},
	    {"aint", "ain't"},
	};
	std::string out = word;
	std::string lower = toLower(word);
	auto it = fixes.find(lower);
	if (it != fixes.end() && isPlainWord(word)) {
		// "I" forms keep their capital I; others follow how the word was typed.
		out = (it->second[0] == 'I') ? it->second : matchCase(it->second, word);
	}
	if (capitalise && !out.empty() && out[0] >= 'a' && out[0] <= 'z' && isPlainWord(out)) {
		size_t end = before.find_last_not_of(" \t");
		bool sentenceStart = end == std::string::npos;
		if (!sentenceStart) {
			char c = before[end];
			// A new line or the end of a sentence (not "..." trailing off, not "e.g.").
			sentenceStart = c == '\n' || c == '!' || c == '?' ||
			                (c == '.' && end > 0 && before[end - 1] != '.' && end + 1 < before.size());
			if (c == '.' && end >= 2 && before[end - 2] == '.') {
				sentenceStart = false;
			}
		}
		if (sentenceStart) {
			out[0] = (char)(out[0] - 'a' + 'A');
		}
	}
	return out;
}

std::string articleFor(const std::string &article, const std::string &nextWord) {
	std::string a = toLower(article);
	if ((a != "a" && a != "an") || !isPlainWord(nextWord) || nextWord.size() < 2) {
		return "";
	}
	std::string w = toLower(nextWord);
	static const char *consonantSound[] = {"uni", "use", "usu", "usa", "uti", "ure", "eu", "one", "once", "ufo", "uk", "ewe", "ubi"};
	static const char *vowelSound[] = {"hour", "honest", "honor", "honour", "heir"};
	bool vowel = strchr("aeiou", w[0]) != nullptr;
	for (const char *p : consonantSound) {
		if (w.compare(0, strlen(p), p) == 0) {
			vowel = false;
		}
	}
	for (const char *p : vowelSound) {
		if (w.compare(0, strlen(p), p) == 0) {
			vowel = true;
		}
	}
	// All-caps words are usually read out letter by letter ("an FBI agent"); leave them alone.
	bool upperWord = nextWord.size() > 1 && nextWord[0] >= 'A' && nextWord[0] <= 'Z' && nextWord[1] >= 'A' &&
	                 nextWord[1] <= 'Z';
	if (upperWord) {
		return "";
	}
	std::string want = vowel ? "an" : "a";
	return want == a ? "" : matchCase(want, article);
}

std::string tidyMessage(const std::string &text) {
	std::string out;
	out.reserve(text.size());
	bool inBlock = false, inInline = false;
	for (size_t i = 0; i < text.size(); i++) {
		if (text.compare(i, 3, "```") == 0) {
			inBlock = !inBlock;
			out += "```";
			i += 2;
			continue;
		}
		char c = text[i];
		if (!inBlock && c == '`') {
			inInline = !inInline;
		}
		if (inBlock || inInline) {
			out += c;
			continue;
		}
		if (c == ' ') {
			// Doubled spaces.
			if (!out.empty() && out.back() == ' ') {
				continue;
			}
			// A space before , . ! ? ; that ends a word ("hi , there" -> "hi, there").
			size_t j = i + 1;
			while (j < text.size() && text[j] == ' ') {
				j++;
			}
			if (j < text.size() && strchr(",.!?;", text[j]) && !out.empty() && out.back() != '\n' &&
			    (j + 1 >= text.size() || text[j + 1] == ' ' || text[j + 1] == '\n' || strchr(",.!?;", text[j + 1]))) {
				continue;
			}
		}
		out += c;
	}
	return out;
}

} // namespace Spell
} // namespace Utils
