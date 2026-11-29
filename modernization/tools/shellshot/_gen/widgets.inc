std::string Shell_Upper(char const * text)
{
	std::string out = text != nullptr ? text : "";
	for (char & ch : out) {
		ch = (char)toupper((unsigned char)ch);
	}
	return(out);
}


std::string Shell_From_Ansi(char const * text)
{
	if (text == nullptr || text[0] == '\0') {
		return(std::string());
	}
	int wide = MultiByteToWideChar(CP_ACP, 0, text, -1, nullptr, 0);
	if (wide <= 0) {
		return(std::string(text));
	}
	std::wstring buffer(wide, L'\0');
	MultiByteToWideChar(CP_ACP, 0, text, -1, &buffer[0], wide);
	int bytes = WideCharToMultiByte(CP_UTF8, 0, buffer.c_str(), -1, nullptr, 0, nullptr, nullptr);
	std::string out(bytes, '\0');
	WideCharToMultiByte(CP_UTF8, 0, buffer.c_str(), -1, &out[0], bytes, nullptr, nullptr);
	if (!out.empty() && out.back() == '\0') {
		out.pop_back();
	}
	return(out);
}


std::vector<std::string> Shell_Wrap(ShellCanvasClass & canvas, char const * text, ShellFontType font, float size, float width)
{
	std::vector<std::string> lines;
	std::string source = text != nullptr ? text : "";
	size_t start = 0;
	while (start <= source.size()) {
		size_t end = source.find('\n', start);
		std::string paragraph = source.substr(start, end == std::string::npos ? std::string::npos : end - start);
		if (!paragraph.empty() && paragraph.back() == '\r') {
			paragraph.pop_back();
		}

		std::string line;
		size_t at = 0;
		while (at < paragraph.size()) {
			size_t space = paragraph.find(' ', at);
			std::string word = paragraph.substr(at, space == std::string::npos ? std::string::npos : space - at);
			std::string trial = line.empty() ? word : line + " " + word;
			if (!line.empty() && canvas.Measure(trial.c_str(), font, size) > width) {
				lines.push_back(line);
				line = word;
			} else {
				line = trial;
			}
			if (space == std::string::npos) break;
			at = space + 1;
		}
		lines.push_back(line);

		if (end == std::string::npos) break;
		start = end + 1;
	}
	return(lines);
}


ShellScreenClass::ShellScreenClass(void) :
	Dirty(true),
	MouseX(0.0f),
	MouseY(0.0f),
	ScreenWidth(0),
	ScreenHeight(0),
	Scale(1.0f),
	OffX(0.0f),
	OffY(0.0f),
	Canvas(),
	Frame16(),
	GridPixels(),
	LastPresent(0),
	Animating(false),
	LastAnimate(0),
	RepeatCode(0),
	RepeatKey(0),
	RepeatNext(0),
	Hits(),
	HoverId(-1),
	HoverArg(0),
	Dragging(false),
	DragId(-1),
	DragArg(0),
	DragX(0.0f),
	DragY(0.0f),
	DragW(1.0f),
	DragH(1.0f),
	DragVertical(false),
	Backdrop(false),
	BackdropDarkness(0),
	BackPixels(),
	BackWidth(0),
	BackHeight(0)
{
}


void ShellScreenClass::Hit(float x, float y, float w, float h, int id, int arg, int flags)
{
	Hits.push_back({x, y, w, h, id, arg, flags});
}


void ShellScreenClass::Header(ShellCanvasClass & canvas, char const * title, char const * code, std::vector<ShellTileType> const & tiles)
{
	Shell_Draw_Brand(canvas);

	float width = 300.0f;
	float x = SHELL_DESIGN_WIDTH - SHELL_MARGIN - (width * tiles.size() + 12.0f * (tiles.size() - 1));
	bool const nodlogo = Header_Nod();
	Shell_Draw_EVA_Tile(canvas, x - 12.0f, nodlogo);
	Hit(x - 12.0f - 300.0f, 96.0f, 300.0f, 104.0f, SHELL_LOGO_HIT, nodlogo ? 1 : 0);
	if (Shell_Logo_Speaking()) Animating = true;
	Shell_Draw_Version(canvas);
	for (ShellTileType const & tile : tiles) {
		canvas.Fill(x, 96.0f, width, 104.0f, tile.Background);
		canvas.Text(x + 18.0f, 110.0f, tile.Code, SHELL_FONT_MONO, 20.0f, tile.Ink, SHELL_ALIGN_LEFT, 0.14f);
		float valuex = x + 18.0f;
		if (tile.Icon != SHELL_ICON_NONE) {
			Icon(canvas, tile.Icon, valuex + 15.0f, 168.0f, 15.0f, tile.Ink);
			valuex += 44.0f;
		}
		Marquee(canvas, valuex, 152.0f, x + width - 18.0f - valuex, tile.Value.c_str(), SHELL_FONT_DISPLAY, 26.0f, tile.Ink);
		if (tile.Hit >= 0) {
			if (Is_Hover(tile.Hit, 0)) {
				canvas.Frame(x, 96.0f, width, 104.0f, 4.0f, SHELL_WHITE);
			}
			Hit(x, 96.0f, width, 104.0f, tile.Hit, 0);
		}
		x += width + 12.0f;
	}

	float titlewidth = canvas.Text(SHELL_MARGIN, SHELL_TITLE_Y, title, SHELL_FONT_DISPLAY, 44.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.12f);
	canvas.Text(SHELL_MARGIN + titlewidth + 32.0f, SHELL_TITLE_Y + 16.0f, code, SHELL_FONT_MONO, 24.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.2f);
}


void ShellScreenClass::Panel(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	canvas.Fill(x, y, w, h, SHELL_PANEL);
	canvas.Frame(x, y, w, h, 2.0f, SHELL_RULE);
}


float ShellScreenClass::Panel_Head(ShellCanvasClass & canvas, float x, float y, float w, char const * code, char const * title, unsigned bar)
{
	float codewidth = canvas.Measure(code, SHELL_FONT_MONO, 22.0f, 0.16f) + 48.0f;
	canvas.Fill(x, y, codewidth, 68.0f, bar);
	canvas.Text(x + 24.0f, y + 20.0f, code, SHELL_FONT_MONO, 22.0f, SHELL_BLACK, SHELL_ALIGN_LEFT, 0.16f);
	canvas.Text(x + codewidth + 24.0f, y + 20.0f, title, SHELL_FONT_DISPLAY, 24.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.1f);
	canvas.Fill(x, y + 68.0f, w, 2.0f, SHELL_RULE);
	return(y + 70.0f);
}


void ShellScreenClass::Button(ShellCanvasClass & canvas, float x, float y, float w, float h, char const * label, int id, int arg, bool primary, bool enabled)
{
	bool hover = enabled && Is_Hover(id, arg);
	unsigned background = primary ? (hover ? SHELL_GREEN : SHELL_WHITE) : (hover ? SHELL_WHITE : SHELL_BLACK);
	unsigned ink = primary || hover ? SHELL_BLACK : SHELL_WHITE;
	if (!enabled) {
		background = SHELL_PANEL;
		ink = SHELL_RULE2;
	}
	canvas.Fill(x, y, w, h, background);
	canvas.Frame(x, y, w, h, 2.0f, enabled ? (primary || hover ? background : SHELL_RULE2) : SHELL_RULE);
	// The label shrinks to fit a narrow button rather than running past its edges.
	float size = 32.0f;
	float room = w - 32.0f;
	float wide = canvas.Measure(label, SHELL_FONT_DISPLAY, size, 0.12f);
	if (wide > room && wide > 0.0f) {
		size = std::max(16.0f, size * room / wide);
	}
	canvas.Text(x + w / 2.0f, y + h / 2.0f - size * 0.5625f, label, SHELL_FONT_DISPLAY, size, ink, SHELL_ALIGN_CENTER, 0.12f);
	if (enabled) {
		Hit(x, y, w, h, id, arg);
	}
}


void ShellScreenClass::Cycler(ShellCanvasClass & canvas, float x, float y, float w, float h, char const * value, int id, int arg, bool enabled, unsigned swatch)
{
	bool hover = enabled && Is_Hover(id, arg);
	canvas.Fill(x, y, w, h, hover ? SHELL_PANEL2 : SHELL_PANEL);
	canvas.Frame(x, y, w, h, 2.0f, hover ? SHELL_SOFT : SHELL_RULE);
	unsigned ink = enabled ? SHELL_WHITE : SHELL_RULE2;
	float textx = x + SHELL_CYCLER_ARROW;
	if (swatch != 0xFFFFFFFF) {
		canvas.Fill(textx, y + (h - 36.0f) / 2.0f, 36.0f, 36.0f, swatch);
		canvas.Frame(textx, y + (h - 36.0f) / 2.0f, 36.0f, 36.0f, 2.0f, SHELL_RULE2);
		textx += 56.0f;
	}
	Marquee(canvas, textx, y + h / 2.0f - 18.0f, x + w - SHELL_CYCLER_ARROW - textx, value, SHELL_FONT_BODY, 28.0f, ink);
	if (enabled) {
		unsigned arrow = hover ? SHELL_WHITE : SHELL_MUTED;
		canvas.Text(x + SHELL_CYCLER_ARROW / 2.0f, y + h / 2.0f - 22.0f, SHELL_LCHEVRON, SHELL_FONT_BODY_BOLD, 34.0f, arrow, SHELL_ALIGN_CENTER);
		canvas.Text(x + w - SHELL_CYCLER_ARROW / 2.0f, y + h / 2.0f - 22.0f, SHELL_RCHEVRON, SHELL_FONT_BODY_BOLD, 34.0f, arrow, SHELL_ALIGN_CENTER);
		Hit(x, y, w, h, id, arg, SHELL_HIT_CYCLE);
	}
}


void ShellScreenClass::Icon(ShellCanvasClass & canvas, int icon, float cx, float cy, float r, unsigned rgb)
{
	float stroke = std::max(2.0f, r * 0.18f);
	switch (icon) {
		case SHELL_ICON_ONLINE: {
			canvas.Ellipse_Outline(cx, cy, r - stroke / 2.0f, r - stroke / 2.0f, stroke, rgb);
			float tick[] = {cx - r * 0.45f, cy + r * 0.02f, cx - r * 0.1f, cy + r * 0.38f, cx + r * 0.5f, cy - r * 0.35f};
			canvas.Polyline(tick, 3, stroke, rgb);
			break;
		}
		case SHELL_ICON_BUSY: {
			float start = (float)((GetTickCount() / 4) % 360);
			canvas.Ellipse_Outline(cx, cy, r - stroke / 2.0f, r - stroke / 2.0f, stroke, rgb, 60);
			canvas.Arc(cx, cy, r - stroke / 2.0f, r - stroke / 2.0f, start, 100.0f, stroke, rgb);
			Animating = true;
			break;
		}
		case SHELL_ICON_OFFLINE: {
			canvas.Ellipse_Outline(cx, cy, r - stroke / 2.0f, r - stroke / 2.0f, stroke, rgb);
			float d = r * 0.38f;
			canvas.Line(cx - d, cy - d, cx + d, cy + d, stroke, rgb);
			canvas.Line(cx - d, cy + d, cx + d, cy - d, stroke, rgb);
			break;
		}
		case SHELL_ICON_WARNING: {
			float tri[] = {cx, cy - r, cx + r, cy + r * 0.85f, cx - r, cy + r * 0.85f};
			canvas.Polyline(tri, 3, stroke, rgb, 255, true);
			canvas.Line(cx, cy - r * 0.35f, cx, cy + r * 0.3f, stroke, rgb);
			canvas.Fill(cx - stroke / 2.0f, cy + r * 0.5f, stroke, stroke, rgb);
			break;
		}
		case SHELL_ICON_HOST: {
			float star[20];
			for (int point = 0; point < 10; point++) {
				float angle = -1.5707963f + point * 0.6283185f;
				float radius = (point % 2 == 0) ? r : r * 0.45f;
				star[point * 2] = cx + cosf(angle) * radius;
				star[point * 2 + 1] = cy + sinf(angle) * radius;
			}
			canvas.Polygon_Any(star, 10, rgb);
			break;
		}
		case SHELL_ICON_READY: {
			canvas.Ellipse(cx, cy, r, r, rgb);
			float tick[] = {cx - r * 0.45f, cy + r * 0.02f, cx - r * 0.1f, cy + r * 0.38f, cx + r * 0.5f, cy - r * 0.35f};
			canvas.Polyline(tick, 3, stroke, SHELL_BLACK);
			break;
		}
		case SHELL_ICON_WAITING:
			canvas.Ellipse_Outline(cx, cy, r - stroke / 2.0f, r - stroke / 2.0f, stroke, rgb);
			break;
		case SHELL_ICON_LOCK:
			canvas.Fill(cx - r * 0.7f, cy - r * 0.1f, r * 1.4f, r * 1.05f, rgb);
			canvas.Arc(cx, cy - r * 0.1f, r * 0.45f, r * 0.55f, 180.0f, 180.0f, stroke, rgb);
			break;
		case SHELL_ICON_COMPUTER:
			canvas.Frame(cx - r * 0.8f, cy - r * 0.7f, r * 1.6f, r * 1.4f, stroke, rgb);
			canvas.Fill(cx - r * 0.4f, cy - r * 0.2f, r * 0.25f, r * 0.25f, rgb);
			canvas.Fill(cx + r * 0.15f, cy - r * 0.2f, r * 0.25f, r * 0.25f, rgb);
			canvas.Line(cx - r * 0.35f, cy + r * 0.3f, cx + r * 0.35f, cy + r * 0.3f, stroke, rgb);
			break;
		case SHELL_ICON_SHIELD: {
			float shield[] = {cx - r * 0.8f, cy - r * 0.75f, cx + r * 0.8f, cy - r * 0.75f, cx + r * 0.8f, cy + r * 0.05f, cx, cy + r, cx - r * 0.8f, cy + r * 0.05f};
			canvas.Polygon_Any(shield, 5, rgb);
			break;
		}
		case SHELL_ICON_PERSON:
			canvas.Ellipse(cx, cy - r * 0.38f, r * 0.42f, r * 0.42f, rgb);
			canvas.Pie(cx, cy + r * 0.95f, r * 0.85f, r * 0.8f, 180.0f, 180.0f, rgb);
			break;
		case SHELL_ICON_SETTINGS: {
			canvas.Ellipse_Outline(cx, cy, r * 0.5f, r * 0.5f, stroke * 1.4f, rgb);
			for (int tooth = 0; tooth < 8; tooth++) {
				float angle = tooth * 0.7853982f;
				float c = cosf(angle);
				float s2 = sinf(angle);
				canvas.Line(cx + c * r * 0.62f, cy + s2 * r * 0.62f, cx + c * r * 0.98f, cy + s2 * r * 0.98f, stroke * 1.6f, rgb);
			}
			break;
		}
		case SHELL_ICON_EDIT: {
			float body[] = {cx - r * 0.75f, cy + r * 0.45f, cx + r * 0.45f, cy - r * 0.75f, cx + r * 0.75f, cy - r * 0.45f, cx - r * 0.45f, cy + r * 0.75f};
			canvas.Polygon_Any(body, 4, rgb);
			float tip[] = {cx - r * 0.75f, cy + r * 0.45f, cx - r * 0.45f, cy + r * 0.75f, cx - r * 0.9f, cy + r * 0.9f};
			canvas.Polygon_Any(tip, 3, rgb);
			break;
		}
	}
}


std::string ShellScreenClass::Fit(ShellCanvasClass & canvas, char const * text, ShellFontType font, float size, float width, float tracking)
{
	std::string source = text != nullptr ? text : "";
	if (canvas.Measure(source.c_str(), font, size, tracking) <= width) {
		return(source);
	}

	// The cut points that keep whole UTF-8 sequences, searched by halves.
	std::vector<size_t> cuts;
	for (size_t at = 0; at < source.size(); at++) {
		if (((unsigned char)source[at] & 0xC0) != 0x80) cuts.push_back(at);
	}
	int low = 0;
	int high = (int)cuts.size() - 1;
	std::string best = SHELL_ELLIPSIS;
	while (low <= high) {
		int middle = (low + high) / 2;
		std::string trial = source.substr(0, cuts[middle]) + SHELL_ELLIPSIS;
		if (canvas.Measure(trial.c_str(), font, size, tracking) <= width) {
			best = trial;
			low = middle + 1;
		} else {
			high = middle - 1;
		}
	}
	return(best);
}


float ShellScreenClass::Marquee(ShellCanvasClass & canvas, float x, float y, float w, char const * text, ShellFontType font, float size, unsigned rgb, float tracking)
{
	if (text == nullptr || *text == '\0') return(0.0f);
	float full = canvas.Measure(text, font, size, tracking);
	if (full <= w) {
		return(canvas.Text(x, y, text, font, size, rgb, SHELL_ALIGN_LEFT, tracking));
	}

	// Hold, glide to the end at a reading pace, hold, then jump back.
	float overflow = full - w;
	DWORD const hold = 1600;
	DWORD glide = (DWORD)(overflow / 140.0f * 1000.0f);
	DWORD period = hold * 2 + glide;
	DWORD phase = GetTickCount() % period;
	float offset = 0.0f;
	if (phase >= hold + glide) {
		offset = overflow;
	} else if (phase > hold) {
		offset = overflow * (phase - hold) / (float)std::max<DWORD>(glide, 1);
	}

	canvas.Set_Clip(x, y - size * 0.4f, w, size * 2.0f);
	canvas.Text(x - offset, y, text, font, size, rgb, SHELL_ALIGN_LEFT, tracking);
	canvas.Clear_Clip();
	Animating = true;
	return(w);
}


