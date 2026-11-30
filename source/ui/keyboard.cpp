#include "ui/keyboard.h"
#include "core/config.h"
#include "core/i18n.h"
#include "ui/screen_manager.h"
#include "utils/redraw.h"
#include "utils/utf8_utils.h"
#include <3ds.h>
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

namespace UI {

namespace {

// ---- The 3DS system keyboard -----------------------------------------------------------------

KeyboardResult systemKeyboard(const KeyboardOptions &opt) {
	SwkbdState swkbd;
	const bool numeric = opt.mode == KeyboardOptions::Mode::NUMBER || opt.mode == KeyboardOptions::Mode::PHONE;
	swkbdInit(&swkbd, numeric ? SWKBD_TYPE_NUMPAD : SWKBD_TYPE_NORMAL, 2, opt.maxLength);
	u32 features = SWKBD_DARKEN_TOP_SCREEN | SWKBD_ALLOW_HOME | SWKBD_ALLOW_RESET | SWKBD_ALLOW_POWER;
	if (opt.mode == KeyboardOptions::Mode::TEXT) {
		features |= SWKBD_PREDICTIVE_INPUT;
	} else if (!numeric) {
		features |= SWKBD_DEFAULT_QWERTY;
	}
	if (opt.multiline) {
		features |= SWKBD_MULTILINE;
	}
	swkbdSetFeatures(&swkbd, features);
	if (opt.mode == KeyboardOptions::Mode::PHONE) {
		swkbdSetNumpadKeys(&swkbd, '+', 0);
	}
	if (opt.mode == KeyboardOptions::Mode::PASSWORD) {
		swkbdSetPasswordMode(&swkbd, SWKBD_PASSWORD_HIDE_DELAY);
	}
	if (!opt.initialText.empty() && opt.mode != KeyboardOptions::Mode::PASSWORD) {
		swkbdSetInitialText(&swkbd, opt.initialText.c_str());
	}
	swkbdSetHintText(&swkbd, opt.hint.c_str());
	swkbdSetButton(&swkbd, SWKBD_BUTTON_LEFT, TR("common.cancel").c_str(), true);
	const std::string right = opt.confirmLabel.empty() ? TR("common.ok") : opt.confirmLabel;
	swkbdSetButton(&swkbd, SWKBD_BUTTON_RIGHT, right.c_str(), true);

	std::vector<char> buffer(4096, 0);
	KeyboardResult result;
	result.confirmed = swkbdInputText(&swkbd, buffer.data(), buffer.size()) == SWKBD_BUTTON_RIGHT;
	result.text = buffer.data();
	return result;
}

// ---- TriCord's keyboard ------------------------------------------------------------------------

enum class Act { CHAR, SHIFT, BACKSPACE, LAYER_ABC, LAYER_SYM, LAYER_MORE, SPACE, ENTER };

struct Key {
	std::string label;
	Act act = Act::CHAR;
	float units = 1.0f;
	// Placed geometry.
	float x = 0, y = 0, w = 0, h = 0;
};

using Row = std::vector<Key>;

Key ch(const char *c) { return Key{c, Act::CHAR, 1.0f}; }
Key wide(const char *label, Act act, float units) { return Key{label, act, units}; }

enum class Layer { LETTERS, SYMBOLS, MORE, NUMPAD };

std::vector<Row> buildLayer(Layer layer, const KeyboardOptions &opt) {
	const bool email = opt.mode == KeyboardOptions::Mode::EMAIL;
	switch (layer) {
	case Layer::LETTERS:
		return {
		    {ch("q"), ch("w"), ch("e"), ch("r"), ch("t"), ch("y"), ch("u"), ch("i"), ch("o"), ch("p")},
		    {ch("a"), ch("s"), ch("d"), ch("f"), ch("g"), ch("h"), ch("j"), ch("k"), ch("l"), ch(email ? "@" : "'")},
		    {wide("shift", Act::SHIFT, 1.5f), ch("z"), ch("x"), ch("c"), ch("v"), ch("b"), ch("n"), ch("m"),
		     wide("del", Act::BACKSPACE, 1.5f)},
		    {wide("?123", Act::LAYER_SYM, 1.5f), ch(email ? "_" : ","), wide("space", Act::SPACE, 5.0f), ch("."),
		     wide("enter", Act::ENTER, 1.5f)},
		};
	case Layer::SYMBOLS:
		return {
		    {ch("1"), ch("2"), ch("3"), ch("4"), ch("5"), ch("6"), ch("7"), ch("8"), ch("9"), ch("0")},
		    {ch("@"), ch("#"), ch("$"), ch("%"), ch("&"), ch("-"), ch("+"), ch("("), ch(")"), ch("/")},
		    {wide("=\\<", Act::LAYER_MORE, 1.5f), ch("*"), ch("\""), ch("'"), ch(":"), ch(";"), ch("!"), ch("?"),
		     wide("del", Act::BACKSPACE, 1.5f)},
		    {wide("ABC", Act::LAYER_ABC, 1.5f), ch(","), wide("space", Act::SPACE, 5.0f), ch("."),
		     wide("enter", Act::ENTER, 1.5f)},
		};
	case Layer::MORE:
		return {
		    {ch("~"), ch("`"), ch("|"), ch("\\"), ch("^"), ch("_"), ch("="), ch("{"), ch("}"), ch("<")},
		    {ch("["), ch("]"), ch(">"), ch("\xE2\x80\xA2"), ch("\xC2\xB0"), ch("\xE2\x82\xAC"), ch("\xC2\xA3"),
		     ch("\xC2\xA5"), ch("\xC2\xA9"), ch("\xE2\x84\xA2")},
		    {wide("?123", Act::LAYER_SYM, 1.5f), ch("\xE2\x80\xA6"), ch("\xC2\xBF"), ch("\xC2\xA1"), ch("\xC2\xA7"),
		     ch("\xC3\x97"), ch("\xC3\xB7"), ch("\xC2\xB1"), wide("del", Act::BACKSPACE, 1.5f)},
		    {wide("ABC", Act::LAYER_ABC, 1.5f), ch(","), wide("space", Act::SPACE, 5.0f), ch("."),
		     wide("enter", Act::ENTER, 1.5f)},
		};
	case Layer::NUMPAD:
	default: {
		Row last = {opt.mode == KeyboardOptions::Mode::PHONE ? ch("+") : wide("", Act::CHAR, 1.0f), ch("0"),
		            wide("del", Act::BACKSPACE, 1.0f)};
		return {{ch("1"), ch("2"), ch("3")}, {ch("4"), ch("5"), ch("6")}, {ch("7"), ch("8"), ch("9")}, last};
	}
	}
}

const float HEADER_H = 30.0f;
const float MARGIN = 4.0f;
const float GAP = 4.0f;

void placeKeys(std::vector<Row> &rows) {
	const float top = HEADER_H + 6.0f;
	const float rowH = (240.0f - top - MARGIN - GAP * (rows.size() - 1)) / rows.size();
	for (size_t r = 0; r < rows.size(); r++) {
		float units = 0;
		for (const auto &k : rows[r]) {
			units += k.units;
		}
		// Rows of 9 keys (the home row on letters) sit centred, like a real keyboard.
		float fullUnits = std::max(units, rows.size() == 4 && rows[0].size() == 3 ? 3.0f : 10.0f);
		float unitW = (320.0f - MARGIN * 2 - GAP * (fullUnits - 1)) / fullUnits;
		float rowW = units * unitW + GAP * (rows[r].size() - 1);
		float x = (320.0f - rowW) / 2.0f;
		for (auto &k : rows[r]) {
			k.x = x;
			k.y = top + r * (rowH + GAP);
			k.w = k.units * unitW + GAP * (k.units - 1.0f);
			k.h = rowH;
			x += k.w + GAP;
		}
	}
}

size_t prevBoundary(const std::string &s, size_t pos) {
	if (pos == 0) {
		return 0;
	}
	pos--;
	while (pos > 0 && ((unsigned char)s[pos] & 0xC0) == 0x80) {
		pos--;
	}
	return pos;
}

size_t nextBoundary(const std::string &s, size_t pos) {
	if (pos >= s.size()) {
		return s.size();
	}
	pos++;
	while (pos < s.size() && ((unsigned char)s[pos] & 0xC0) == 0x80) {
		pos++;
	}
	return pos;
}

size_t charCount(const std::string &s) {
	size_t n = 0;
	for (unsigned char c : s) {
		if ((c & 0xC0) != 0x80) {
			n++;
		}
	}
	return n;
}

std::string upper(const std::string &s) {
	std::string out = s;
	if (out.size() == 1 && out[0] >= 'a' && out[0] <= 'z') {
		out[0] = (char)(out[0] - 'a' + 'A');
	}
	return out;
}

class TouchKeyboard {
  public:
	explicit TouchKeyboard(const KeyboardOptions &o) : opt(o) {
		numeric = opt.mode == KeyboardOptions::Mode::NUMBER || opt.mode == KeyboardOptions::Mode::PHONE;
		text = opt.mode == KeyboardOptions::Mode::PASSWORD ? "" : opt.initialText;
		cursor = text.size();
		setLayer(numeric ? Layer::NUMPAD : Layer::LETTERS);
	}

	KeyboardResult run() {
		KeyboardResult result;
		while (true) {
			if (!aptMainLoop()) {
				ScreenManager::getInstance().requestAppExit();
				return result;
			}
			hidScanInput();
			int outcome = handleInput();
			if (outcome != 0) {
				result.confirmed = outcome > 0;
				result.text = text;
				return result;
			}
			ScreenManager::getInstance().renderModal([this] { drawTop(); }, [this] { drawBottom(); });
		}
	}

  private:
	KeyboardOptions opt;
	bool numeric = false;
	std::string text;
	size_t cursor = 0;
	Layer layer = Layer::LETTERS;
	std::vector<Row> rows;
	int shift = 0; // 0 off, 1 next letter, 2 caps lock
	u64 lastShiftTap = 0;
	int selRow = 0, selCol = 0;
	bool padActive = false;
	// Touch: the key under the stylus, and when it was pressed (for held backspace).
	int touchRow = -1, touchCol = -1;
	u64 heldSince = 0, lastRepeat = 0;
	std::unordered_map<std::string, float> widths;

	void setLayer(Layer l) {
		layer = l;
		rows = buildLayer(l, opt);
		placeKeys(rows);
		selRow = std::min(selRow, (int)rows.size() - 1);
		selCol = std::min(selCol, (int)rows[selRow].size() - 1);
	}

	bool full() const { return opt.maxLength > 0 && (int)charCount(text) >= opt.maxLength; }

	void insert(const std::string &s) {
		if (s.empty() || full()) {
			return;
		}
		text.insert(cursor, s);
		cursor += s.size();
	}

	void backspace() {
		if (cursor == 0) {
			return;
		}
		size_t from = prevBoundary(text, cursor);
		text.erase(from, cursor - from);
		cursor = from;
	}

	// 1: confirm, -1: cancel, 0: keep going.
	int activate(const Key &k) {
		switch (k.act) {
		case Act::CHAR: {
			std::string s = (layer == Layer::LETTERS && shift) ? upper(k.label) : k.label;
			insert(s);
			if (shift == 1) {
				shift = 0;
			}
			break;
		}
		case Act::SPACE:
			insert(" ");
			break;
		case Act::BACKSPACE:
			backspace();
			break;
		case Act::SHIFT: {
			u64 now = osGetTime();
			if (shift == 0) {
				shift = 1;
			} else if (shift == 1 && now - lastShiftTap < 400) {
				shift = 2;
			} else {
				shift = 0;
			}
			lastShiftTap = now;
			break;
		}
		case Act::LAYER_ABC:
			setLayer(Layer::LETTERS);
			break;
		case Act::LAYER_SYM:
			setLayer(Layer::SYMBOLS);
			break;
		case Act::LAYER_MORE:
			setLayer(Layer::MORE);
			break;
		case Act::ENTER:
			if (opt.multiline) {
				insert("\n");
			} else {
				return 1;
			}
			break;
		}
		return 0;
	}

	bool hit(float px, float py, float x, float y, float w, float h) const {
		return px >= x && px < x + w && py >= y && py < y + h;
	}

	int handleInput() {
		u32 down = hidKeysDown();
		u32 held = hidKeysHeld();
		u64 now = osGetTime();
		touchPosition t;
		hidTouchRead(&t);

		if (down & KEY_SELECT) {
			return -1;
		}

		// Header buttons.
		if (down & KEY_TOUCH) {
			if (hit(t.px, t.py, 0, 0, 84, HEADER_H)) {
				return -1;
			}
			if (hit(t.px, t.py, 236, 0, 84, HEADER_H)) {
				return 1;
			}
			touchRow = touchCol = -1;
			for (int r = 0; r < (int)rows.size(); r++) {
				for (int c = 0; c < (int)rows[r].size(); c++) {
					const Key &k = rows[r][c];
					// Gaps count towards the nearest key, so taps never fall through.
					if (hit(t.px, t.py, k.x - GAP / 2, k.y - GAP / 2, k.w + GAP, k.h + GAP)) {
						touchRow = r;
						touchCol = c;
					}
				}
			}
			if (touchRow >= 0) {
				padActive = false;
				heldSince = lastRepeat = now;
				int outcome = activate(rows[touchRow][touchCol]);
				if (outcome != 0) {
					return outcome;
				}
			}
		} else if ((held & KEY_TOUCH) && touchRow >= 0 && touchRow < (int)rows.size() &&
		           touchCol < (int)rows[touchRow].size()) {
			// Holding delete repeats.
			if (rows[touchRow][touchCol].act == Act::BACKSPACE && now - heldSince > 450 && now - lastRepeat > 60) {
				lastRepeat = now;
				backspace();
			}
		} else if (!(held & KEY_TOUCH)) {
			touchRow = touchCol = -1;
		}

		// Buttons.
		if (down & KEY_B) {
			heldSince = lastRepeat = now;
			backspace();
		} else if ((held & KEY_B) && now - heldSince > 450 && now - lastRepeat > 60) {
			lastRepeat = now;
			backspace();
		}
		if ((down & KEY_X) && layer == Layer::LETTERS) {
			activate(wide("shift", Act::SHIFT, 1));
		}
		if ((down & KEY_Y) && !numeric) {
			setLayer(layer == Layer::LETTERS ? Layer::SYMBOLS : Layer::LETTERS);
		}
		if (opt.mode != KeyboardOptions::Mode::PASSWORD) {
			if (down & KEY_L) {
				cursor = prevBoundary(text, cursor);
			}
			if (down & KEY_R) {
				cursor = nextBoundary(text, cursor);
			}
		}

		// D-pad picks a key, A presses it.
		u32 dirs = down & (KEY_DUP | KEY_DDOWN | KEY_DLEFT | KEY_DRIGHT | KEY_CPAD_UP | KEY_CPAD_DOWN |
		                   KEY_CPAD_LEFT | KEY_CPAD_RIGHT);
		if (dirs) {
			if (!padActive) {
				padActive = true;
			} else {
				float cx = rows[selRow][selCol].x + rows[selRow][selCol].w / 2;
				if (dirs & (KEY_DLEFT | KEY_CPAD_LEFT)) {
					selCol = (selCol + (int)rows[selRow].size() - 1) % (int)rows[selRow].size();
				} else if (dirs & (KEY_DRIGHT | KEY_CPAD_RIGHT)) {
					selCol = (selCol + 1) % (int)rows[selRow].size();
				} else {
					selRow = (selRow + ((dirs & (KEY_DDOWN | KEY_CPAD_DOWN)) ? 1 : (int)rows.size() - 1)) %
					         (int)rows.size();
					// Keep to the column under the old key.
					int best = 0;
					float bestDist = 1e9f;
					for (int c = 0; c < (int)rows[selRow].size(); c++) {
						float d = std::fabs(rows[selRow][c].x + rows[selRow][c].w / 2 - cx);
						if (d < bestDist) {
							bestDist = d;
							best = c;
						}
					}
					selCol = best;
				}
			}
		}
		if ((down & KEY_A) && padActive) {
			return activate(rows[selRow][selCol]);
		}
		return 0;
	}

	float widthOf(const std::string &glyph, float scale) {
		auto it = widths.find(glyph);
		if (it != widths.end()) {
			return it->second * scale;
		}
		float w = measureText(glyph, 1.0f, 1.0f);
		widths[glyph] = w;
		return w * scale;
	}

	std::string shown() const {
		if (opt.mode != KeyboardOptions::Mode::PASSWORD) {
			return text;
		}
		std::string dots;
		for (size_t i = 0, n = charCount(text); i < n; i++) {
			dots += "\xE2\x80\xA2";
		}
		return dots;
	}

	void drawTop() {
		const float scale = 0.55f, lineH = 19.0f;
		const float boxX = 16.0f, boxY = 34.0f, boxW = 368.0f, boxH = 172.0f;
		const float textW = boxW - 24.0f;

		std::string title = opt.hint.empty() ? TR("keyboard.title") : opt.hint;
		drawText(boxX, 10.0f, 0.5f, 0.5f, 0.5f, ScreenManager::colorTextMuted(),
		         getTruncatedText(title, 300.0f, 0.5f, 0.5f));
		if (opt.maxLength > 0) {
			std::string count = std::to_string(charCount(text)) + " / " + std::to_string(opt.maxLength);
			float w = measureText(count, 0.42f, 0.42f);
			drawText(boxX + boxW - w, 12.0f, 0.5f, 0.42f, 0.42f,
			         full() ? ScreenManager::colorError() : ScreenManager::colorTextMuted(), count);
		}

		drawRoundedRect(boxX, boxY, 0.3f, boxW, boxH, 12.0f, ScreenManager::colorBackgroundDark());
		drawRoundedRect(boxX, boxY + boxH - 3.0f, 0.31f, boxW, 3.0f, 1.5f, ScreenManager::colorAccent());

		// Lines with their byte ranges, so the cursor can be placed.
		const std::string body = shown();
		const size_t caret = opt.mode == KeyboardOptions::Mode::PASSWORD ? body.size() : cursor;
		struct Line {
			size_t start, end;
		};
		std::vector<Line> lines;
		size_t start = 0, lastSpace = std::string::npos;
		float w = 0, wAtSpace = 0;
		size_t i = 0;
		while (i < body.size()) {
			size_t next = nextBoundary(body, i);
			if (body[i] == '\n') {
				lines.push_back({start, i});
				start = next;
				w = 0;
				lastSpace = std::string::npos;
				i = next;
				continue;
			}
			float cw = widthOf(body.substr(i, next - i), scale);
			if (w + cw > textW && i > start) {
				if (lastSpace != std::string::npos && lastSpace > start) {
					lines.push_back({start, lastSpace + 1});
					start = lastSpace + 1;
					w -= wAtSpace;
				} else {
					lines.push_back({start, i});
					start = i;
					w = 0;
				}
				lastSpace = std::string::npos;
			}
			if (body[i] == ' ') {
				lastSpace = i;
				wAtSpace = w + cw;
			}
			w += cw;
			i = next;
		}
		lines.push_back({start, body.size()});

		int caretLine = (int)lines.size() - 1;
		for (int l = 0; l < (int)lines.size(); l++) {
			if (caret >= lines[l].start && caret <= lines[l].end) {
				caretLine = l;
				if (caret < lines[l].end || l == (int)lines.size() - 1 || lines[l + 1].start != caret) {
					break;
				}
			}
		}
		const int visible = (int)((boxH - 20.0f) / lineH);
		int first = std::max(0, caretLine - visible + 1);

		float ty = boxY + 10.0f;
		if (body.empty()) {
			drawText(boxX + 12.0f, ty, 0.4f, scale, scale, ScreenManager::colorTextMuted(),
			         opt.hint.empty() ? TR("keyboard.placeholder") : opt.hint);
		}
		for (int l = first; l < (int)lines.size() && l < first + visible; l++) {
			std::string part = body.substr(lines[l].start, lines[l].end - lines[l].start);
			drawText(boxX + 12.0f, ty, 0.4f, scale, scale, ScreenManager::colorText(), part);
			if (l == caretLine && (osGetTime() / 500) % 2 == 0) {
				float cx = boxX + 12.0f;
				for (size_t p = lines[l].start; p < caret && p < lines[l].end;) {
					size_t q = nextBoundary(body, p);
					cx += widthOf(body.substr(p, q - p), scale);
					p = q;
				}
				C2D_DrawRectSolid(cx, ty + 1.0f, 0.45f, 2.0f, lineH - 3.0f, ScreenManager::colorAccent());
			}
			ty += lineH;
		}

		std::string help = numeric ? ": " + TR("keyboard.delete") + "   SELECT: " + TR("common.cancel")
		                           : ": " + TR("keyboard.delete") + "  : " + TR("keyboard.shift") +
		                                 "  : " + TR("keyboard.symbols") + "  L/R: " + TR("keyboard.move") +
		                                 "  SELECT: " + TR("common.cancel");
		drawCenteredText(216.0f, 0.5f, 0.38f, 0.38f, ScreenManager::colorTextMuted(),
		                 getTruncatedText(help, 390.0f, 0.38f, 0.38f), 400.0f);
	}

	void drawIconShift(const Key &k, u32 color) {
		float cx = k.x + k.w / 2, cy = k.y + k.h / 2;
		C2D_DrawTriangle(cx, cy - 9, color, cx - 8, cy, color, cx + 8, cy, color, 0.6f);
		C2D_DrawRectSolid(cx - 4, cy, 0.6f, 8, 7, color);
		if (shift == 2) {
			C2D_DrawRectSolid(cx - 6, cy + 9, 0.6f, 12, 2, color);
		}
	}

	void drawIconBackspace(const Key &k, u32 color, u32 bg) {
		float cx = k.x + k.w / 2 + 3, cy = k.y + k.h / 2;
		C2D_DrawTriangle(cx - 14, cy, color, cx - 6, cy - 8, color, cx - 6, cy + 8, color, 0.6f);
		C2D_DrawRectSolid(cx - 6, cy - 8, 0.6f, 15, 16, color);
		// The cross, cut out of the shape.
		for (int d = -3; d <= 3; d++) {
			C2D_DrawRectSolid(cx + d - 0.5f, cy + d - 0.5f, 0.61f, 1.6f, 1.6f, bg);
			C2D_DrawRectSolid(cx + d - 0.5f, cy - d - 0.5f, 0.61f, 1.6f, 1.6f, bg);
		}
	}

	void drawBottom() {
		const u32 bg = ScreenManager::colorBackgroundDark();
		const u32 keyBg = ScreenManager::colorBackgroundLight();
		const u32 specialBg = ScreenManager::colorBackground();
		const u32 textCol = ScreenManager::colorText();
		const u32 accent = ScreenManager::colorAccent();
		C2D_DrawRectSolid(0, 0, 0.1f, 320, 240, bg);

		// Header: Cancel and the confirm button.
		drawRoundedRect(6, 4, 0.3f, 74, HEADER_H - 6, 8, specialBg);
		std::string cancel = TR("common.cancel");
		drawText(6 + (74 - measureText(cancel, 0.42f, 0.42f)) / 2, 9, 0.4f, 0.42f, 0.42f, textCol, cancel);
		std::string ok = opt.confirmLabel.empty() ? TR("common.ok") : opt.confirmLabel;
		drawRoundedRect(240, 4, 0.3f, 74, HEADER_H - 6, 8, accent);
		drawText(240 + (74 - measureText(ok, 0.42f, 0.42f)) / 2, 9, 0.4f, 0.42f, 0.42f, ScreenManager::colorWhite(),
		         getTruncatedText(ok, 70, 0.42f, 0.42f));
		if (shift == 2) {
			drawCenteredText(9, 0.4f, 0.38f, 0.38f, accent, TR("keyboard.caps"), 320.0f);
		}

		for (int r = 0; r < (int)rows.size(); r++) {
			for (int c = 0; c < (int)rows[r].size(); c++) {
				const Key &k = rows[r][c];
				if (k.label.empty() && k.act == Act::CHAR) {
					continue;
				}
				bool special = k.act != Act::CHAR && k.act != Act::SPACE;
				bool pressed = r == touchRow && c == touchCol;
				bool active = k.act == Act::SHIFT && shift > 0;
				u32 fill = pressed ? accent : (active ? accent : (special ? specialBg : keyBg));
				drawRoundedRect(k.x, k.y + 1.5f, 0.3f, k.w, k.h, 7, (bg & 0x00FFFFFF) | 0x80000000);
				drawRoundedRect(k.x, k.y, 0.31f, k.w, k.h, 7, fill);
				if (padActive && r == selRow && c == selCol) {
					drawRoundedRect(k.x - 2, k.y - 2, 0.29f, k.w + 4, k.h + 4, 9, accent);
					drawRoundedRect(k.x, k.y, 0.31f, k.w, k.h, 7, pressed ? accent : fill);
				}
				u32 labelCol = (pressed || active) ? ScreenManager::colorWhite() : textCol;
				if (k.act == Act::SHIFT) {
					drawIconShift(k, labelCol);
					continue;
				}
				if (k.act == Act::BACKSPACE) {
					drawIconBackspace(k, labelCol, fill);
					continue;
				}
				std::string label = k.label;
				float scale = 0.6f;
				if (k.act == Act::SPACE) {
					label = TR("keyboard.space");
					scale = 0.42f;
					labelCol = ScreenManager::colorTextMuted();
				} else if (k.act == Act::ENTER) {
					label = opt.multiline ? TR("keyboard.newline") : ok;
					scale = 0.42f;
				} else if (k.act != Act::CHAR) {
					scale = 0.45f;
				} else if (layer == Layer::LETTERS && shift) {
					label = upper(label);
				}
				label = getTruncatedText(label, k.w - 4, scale, scale);
				float lw = measureText(label, scale, scale);
				drawText(k.x + (k.w - lw) / 2, k.y + k.h / 2 - 15.0f * scale - 1.0f, 0.4f, scale, scale, labelCol,
				         label);
			}
		}
	}
};

} // namespace

KeyboardResult showKeyboard(const KeyboardOptions &options) {
	if (Config::getInstance().isSystemKeyboardEnabled()) {
		return systemKeyboard(options);
	}
	TouchKeyboard keyboard(options);
	KeyboardResult result = keyboard.run();
	Utils::requestRedraw();
	return result;
}

} // namespace UI
