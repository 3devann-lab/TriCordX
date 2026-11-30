#pragma once

#include <string>

namespace UI {

struct KeyboardOptions {
	enum class Mode { TEXT, EMAIL, PASSWORD, NUMBER, PHONE };
	std::string hint;
	std::string initialText;
	// Empty: "OK".
	std::string confirmLabel;
	bool multiline = false;
	// In characters; -1 for no limit.
	int maxLength = -1;
	Mode mode = Mode::TEXT;
};

struct KeyboardResult {
	bool confirmed = false;
	std::string text;
};

// Asks for text and blocks until done: TriCord's own touch keyboard, or the 3DS system keyboard
// when Settings says so. The text comes back exactly as typed (callers trim if they want to).
KeyboardResult showKeyboard(const KeyboardOptions &options);

} // namespace UI
