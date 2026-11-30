#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Utils {
namespace Spell {

// An English dictionary ranked by how common each word is, used offline for autocorrect,
// suggestions and small grammar fixes. Words are kept in one buffer to stay small on the 3DS.
class Dictionary {
  public:
	// Lines of "word<TAB>rank", alphabetically sorted; rank 1 (most common) to 5.
	bool loadFromText(const std::string &text);
	bool loaded() const { return !offsets.empty(); }
	size_t size() const { return offsets.size(); }

	// Case-insensitive; also true for words the user taught it.
	bool contains(const std::string &word) const;
	void addUserWord(const std::string &word);
	const std::vector<std::string> &userWords() const { return user; }

	// Up to `count` words starting with prefix, most common first.
	std::vector<std::string> completions(const std::string &prefix, size_t count) const;
	// The best correction for a misspelt word, or empty when nothing is close enough.
	std::string correction(const std::string &word) const;
	// Close words, best first (for the suggestion bar).
	std::vector<std::string> corrections(const std::string &word, size_t count) const;

  private:
	std::string buffer;
	std::vector<uint32_t> offsets;
	std::vector<uint8_t> ranks;
	std::vector<uint32_t> masks;
	// Word indices by length, for corrections.
	std::vector<std::vector<uint32_t>> byLength;
	std::vector<std::string> user;

	const char *wordAt(size_t i) const { return buffer.c_str() + offsets[i]; }
	size_t lowerBound(const std::string &key) const;
	struct Scored {
		float cost;
		uint8_t rank;
		uint32_t index;
	};
	std::vector<Scored> scoreCandidates(const std::string &lower, float limit) const;
};

std::string toLower(const std::string &s);
// True for a word autocorrect may touch: letters (and apostrophes) only.
bool isPlainWord(const std::string &s);
// Copies the capitalisation of `like` (Capitalised or ALL CAPS) onto `word`.
std::string matchCase(const std::string &word, const std::string &like);
// How far apart two words are, cheaper for neighbouring QWERTY keys and swapped letters.
float typoDistance(const std::string &a, const std::string &b, float limit);

// Grammar fixes for the word just finished (before the space or punctuation that ended it).
// `before` is the text in front of the word. Returns the replacement, or the word unchanged.
std::string fixWord(const std::string &word, const std::string &before, bool capitalise);
// "a apple" -> "an apple": the article to use before `nextWord`, or empty when it is fine.
std::string articleFor(const std::string &article, const std::string &nextWord);
// Tidies a whole message before it is sent: doubled spaces and spaces before punctuation,
// leaving code, links and mentions alone.
std::string tidyMessage(const std::string &text);

} // namespace Spell
} // namespace Utils
