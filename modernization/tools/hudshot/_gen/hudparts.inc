std::mutex _CameoNameLock;
std::unordered_map<void const *, std::string> _CameoNames;
size_t const HD_CAMEO_BUDGET = 24u * 1024u * 1024u;		// The 32-bit process keeps at most this much HD cameo art.


void Hud_Note_Shape_Name(char const * filename, void const * shape)
{
	if (filename == nullptr || shape == nullptr) return;
	char const * slash = strrchr(filename, '\\');
	char const * slash2 = strrchr(filename, '/');
	char const * base = std::max(slash, slash2);
	base = (base != nullptr) ? base + 1 : filename;
	size_t length = strlen(base);
	if (length <= 8 || length >= 32 || _stricmp(base + length - 8, "ICON.SHP") != 0) return;

	std::string name(base, length - 4);
	for (char & c : name) c = (char)toupper((unsigned char)c);
	std::lock_guard<std::mutex> lock(_CameoNameLock);
	_CameoNames[shape] = name;
}


bool Load_Hd_Cameo(ShapeSet const * shape, HudCameoStruct & entry)
{
	std::string name;
	{
		std::lock_guard<std::mutex> lock(_CameoNameLock);
		auto known = _CameoNames.find(shape);
		if (known == _CameoNames.end()) return(false);
		name = known->second;
	}

	char path[MAX_PATH];
	DWORD length = GetModuleFileNameA(NULL, path, MAX_PATH);
	char * slash = (length > 0 && length < MAX_PATH) ? strrchr(path, '\\') : nullptr;
	if (slash == nullptr) return(false);
	slash[1] = '\0';
	std::string file = std::string(path) + "Cameos\\" + name + ".PNG";

	if (GetFileAttributesA(file.c_str()) == INVALID_FILE_ATTRIBUTES) {
		DebugString("HUD cameo %s: no HD picture in the Cameos folder, using the original.\n", name.c_str());
		return(false);
	}
	std::vector<uint32_t> pixels;
	int width = 0;
	int height = 0;
	if (!Image_Read(file.c_str(), pixels, width, height)) {
		DebugString("HUD cameo %s: the HD picture could not be decoded, using the original.\n", name.c_str());
		return(false);
	}
	if (width < 64 || width > 512 || (width % 64) != 0 || height * 4 != width * 3) {
		DebugString("HUD cameo %s: the HD picture is %d x %d, not a whole multiple of 64 x 48 up to 512 x 384, using the original.\n", name.c_str(), width, height);
		return(false);
	}

	entry.SourceWidth = width;
	entry.SourceHeight = height;
	entry.Normal.resize(pixels.size());
	entry.Dim.resize(pixels.size());
	for (size_t at = 0; at < pixels.size(); at++) {
		uint32_t pixel = pixels[at];
		unsigned alpha = pixel >> 24;
		unsigned red = (((pixel >> 16) & 255) * alpha + 127) / 255;
		unsigned green = (((pixel >> 8) & 255) * alpha + 127) / 255;
		unsigned blue = ((pixel & 255) * alpha + 127) / 255;
		unsigned grey = (red * 77 + green * 150 + blue * 29) >> 8;
		unsigned dim = 5 + (grey * 90) / 255;
		entry.Normal[at] = 0xFF000000u | (red << 16) | (green << 8) | blue;
		entry.Dim[at] = 0xFF000000u | (dim << 16) | ((dim + 1) << 8) | (dim + 2);
	}
	return(true);
}


void Draw_Cameo(ShellCanvasClass & canvas, HudCameoStruct const & cameo, bool dim, float x, float y, float width, float height)
{
	std::vector<uint32_t> const & pixels = dim ? cameo.Dim : cameo.Normal;
	if (cameo.SourceWidth > 0) {
		canvas.Draw_Pixels(pixels.data(), cameo.SourceWidth, cameo.SourceHeight, x, y, width, height, 255, true);
	} else {
		canvas.Draw_Pixels(pixels.data(), cameo.Width, cameo.Height, x, y, width, height);
	}
}


void Blit_Cameo(std::vector<uint32_t> const & pixels, int width, int height, int dx, int dy, Rect const & clip)
{
	if (_Canvas == nullptr || pixels.empty()) return;
	_Canvas->Sync();
	uint32_t * dest = _Canvas->Get_Pixels();
	int pitch = _Canvas->Get_Width();
	int left = std::max(std::max(dx, clip.X), 0);
	int top = std::max(std::max(dy, clip.Y), 0);
	int right = std::min(std::min(dx + width, clip.X + clip.Width), _Canvas->Get_Width());
	int bottom = std::min(std::min(dy + height, clip.Y + clip.Height), _Canvas->Get_Height());
	for (int y = top; y < bottom; y++) {
		memcpy(dest + (size_t)y * pitch + left, pixels.data() + (size_t)(y - dy) * width + (left - dx), (size_t)(right - left) * sizeof(uint32_t));
	}
}


enum HudGlyphType {
	GLYPH_REPAIR,
	GLYPH_SELL,
	GLYPH_POWER,
	GLYPH_WAY,
	GLYPH_GEAR,
	GLYPH_BARRACKS,
	GLYPH_TURRET,
	GLYPH_INF,
	GLYPH_TANK,
	GLYPH_UP,
	GLYPH_DOWN,
	GLYPH_GDI,
	GLYPH_NOD,
	GLYPH_FLAGS,
	GLYPH_CHAT,
	GLYPH_GUARD,
	GLYPH_STOP,
	GLYPH_SCATTER,
	GLYPH_DEPLOY,
	GLYPH_GROUP,
	GLYPH_BEACON,
	GLYPH_TAUNT,
	GLYPH_ATTACKMOVE,
	GLYPH_HOLDGROUND,
	GLYPH_REVERSE,
	GLYPH_EYE,

	GLYPH_COUNT
};


char const * const _GlyphData[GLYPH_COUNT] = {
	"M32 6 A9 9 0 0 0 22 18 L6 34 L12 42 L28 26 A9 9 0 0 0 40 16 L33 22 L27 15 Z",
	"M18 5 H30 L43 18 V30 L30 43 H18 L5 30 V18 Z M24 12 V36 M29.5 17.5 C29.5 15 27 14 24 14 C21 14 18.5 15.5 18.5 18.5 C18.5 23 29.5 21.5 29.5 27 C29.5 30.5 27 32 24 32 C21 32 18.5 30.5 18.5 28",
	"M27 4 L11 27 H22 L20 44 L37 19 H26 Z",
	"M10 42 V6 H34 L28 14 L34 22 H10",
	"M39.0 20.0 L43.6 20.2 L43.6 27.8 L39.0 28.0 L38.3 29.9 L37.4 31.8 L40.6 35.2 L35.2 40.6 L31.8 37.4 L29.9 38.3 L28.0 39.0 L27.8 43.6 L20.2 43.6 L20.0 39.0 L18.1 38.3 L16.3 37.4 L12.8 40.6 L7.4 35.2 L10.6 31.8 L9.7 29.9 L9.0 28.0 L4.4 27.8 L4.4 20.2 L9.0 20.0 L9.7 18.1 L10.6 16.3 L7.4 12.8 L12.8 7.4 L16.2 10.6 L18.1 9.7 L20.0 9.0 L20.2 4.4 L27.8 4.4 L28.0 9.0 L29.9 9.7 L31.8 10.6 L35.2 7.4 L40.6 12.8 L37.4 16.2 L38.3 18.1 Z M18 24 A6 6 0 1 0 30 24 A6 6 0 1 0 18 24 Z",
	"M6 40 H42 M10 40 V18 H38 V40 M6 18 L24 6 L42 18 M20 40 V28 H28 V40",
	"M10 38 H38 M14 38 V28 H34 V38 M24 28 V18 M24 18 H42",
	"M20 8 A4 4 0 1 0 28 8 A4 4 0 1 0 20 8 Z M24 16 V30 M14 22 H34 M24 30 L16 42 M24 30 L32 42",
	"M6 36 H42 V28 H6 Z M12 28 V20 H32 V28 M32 24 H44 M10 36 V40 M38 36 V40",
	"M10 30 L24 16 L38 30",
	"M10 18 L24 32 L38 18",
	"M24 4 L40 14 V32 L24 44 L8 32 V14 Z M16 26 L24 18 L32 26",
	"M24 6 L42 40 H6 Z M24 18 V34",
	"M10 6 V42 M10 8 H34 L28 16 L34 24 H10",
	"M6 10 H42 V32 H20 L10 40 V32 H6 Z",
	"M24 4 L40 10 V24 C40 34 32 40 24 44 C16 40 8 34 8 24 V10 Z",
	"M16 6 H32 L42 16 V32 L32 42 H16 L6 32 V16 Z",
	"M24 24 L8 8 M24 24 L40 8 M24 24 L8 40 M24 24 L40 40",
	"M8 28 L24 12 L40 28 M8 40 H40",
	"M8 8 H20 V20 H8 Z M28 8 H40 V20 H28 Z M8 28 H20 V40 H8 Z M28 28 H40 V40 H28 Z",
	"M24 6 V32 M14 42 H34 M16 32 H32",
	"M6 6 H42 V34 H24 L14 43 V34 H6 Z M12 18 H17 L24 12 V28 L17 22 H12 Z M29 16 C33 20 33 20 29 24 M33 13 C39 20 39 20 33 27",
	"M4 24 H17 M11 18 L17 24 L11 30 M31 14 A10 10 0 1 0 31 34 A10 10 0 1 0 31 14 Z M31 8 V18 M31 30 V40 M37 24 H45",
	"M24 6 A4 4 0 1 0 24 14 A4 4 0 1 0 24 6 Z M24 14 V42 M16 20 H32 M9 30 C10 37 16 42 24 42 C32 42 38 37 39 30 M5 34 L9 30 L13 33 M43 34 L39 30 L35 33",
	"M19 11 H39 M19 33 H39 M21 16 H37 V28 H21 Z M37 22 H46 M13 22 H3 M8 17 L3 22 L8 27",
	"M4 24 C11 13 18 10 24 10 C30 10 37 13 44 24 C37 35 30 38 24 38 C18 38 11 35 4 24 Z M17 24 A7 7 0 1 0 31 24 A7 7 0 1 0 17 24 Z M22.5 24 A1.5 1.5 0 1 0 25.5 24 A1.5 1.5 0 1 0 22.5 24 Z",
};


HudGlyphStruct _Glyphs[GLYPH_COUNT];


short const _TraceWrench[] = {
	0, 115,
	415, -542, 402, -550, 370, -557, 302, -560, 245, -550, 188, -518, 133, -468, 107, -430, 97, -400, 88, -337, 88, -310, 97, -277, 97, -267, 92, -257, 33, -198, 5, -163, -17, -148, -33, -125, -75, -87, -95, -62, -135, -27, -150, -7, -182, 23, -188, 35, -267, 110, -280, 115, -290, 110, -335, 108, -403, 118, -418, 130, -447, 142, -475, 160, -513, 200, -518, 212, -527, 220, -528, 235, -543, 260, -555, 310, -553, 380, -543, 400, -540, 425, -530, 443, -522, 447, -512, 442, -395, 318, -377, 308, -365, 310, -353, 318, -322, 328, -313, 338, -287, 392, -290, 408, -315, 438, -328, 448, -335, 458, -363, 483, -370, 495, -402, 522, -415, 538, -417, 547, -407, 560, -363, 572, -288, 575, -277, 568, -238, 560, -202, 543, -158, 507, -125, 468, -98, 415, -93, 385, -95, 275, -65, 243, -57, 230, -42, 220, -27, 200, -17, 193, -8, 182, 3, 175, 62, 110, 140, 35, 203, -37, 223, -52, 235, -67, 268, -97, 338, -93, 370, -97, 392, -103, 452, -130, 512, -182, 518, -198, 532, -213, 542, -238, 547, -272, 555, -298, 555, -350, 545, -383, 542, -410, 532, -430, 520, -432, 463, -375, 455, -362, 380, -293, 372, -293, 365, -300, 355, -302, 325, -317, 305, -337, 295, -370, 285, -385, 287, -395, 315, -427, 323, -432, 395, -508, 413, -523, 417, -533,
	1, 99,
	318, -507, 322, -503, 320, -497, 283, -460, 265, -448, 263, -442, 238, -415, 232, -402, 232, -385, 243, -367, 247, -343, 267, -303, 272, -300, 277, -288, 295, -275, 325, -260, 362, -250, 388, -235, 410, -245, 435, -273, 452, -287, 492, -333, 503, -337, 508, -330, 503, -305, 503, -277, 500, -263, 482, -230, 438, -182, 392, -152, 360, -145, 318, -145, 282, -148, 260, -155, 247, -150, 172, -75, 138, -35, 37, 63, 10, 97, -77, 180, -110, 217, -150, 252, -155, 262, -155, 272, -142, 312, -140, 358, -157, 415, -173, 448, -188, 467, -247, 508, -290, 520, -315, 522, -320, 517, -317, 505, -265, 460, -260, 450, -237, 430, -232, 417, -237, 382, -247, 358, -262, 338, -277, 298, -305, 280, -317, 278, -328, 270, -370, 257, -398, 255, -437, 285, -470, 330, -493, 348, -500, 348, -503, 343, -502, 300, -487, 252, -458, 212, -418, 182, -395, 170, -355, 158, -303, 158, -273, 168, -257, 168, -240, 158, -228, 142, -198, 115, -167, 77, -92, 5, -83, -8, 85, -175, 92, -187, 148, -247, 150, -265, 140, -320, 142, -363, 157, -407, 180, -443, 212, -475, 245, -493, 252, -493, 273, -505,
	-1
};
// SELL: cell 164 x 169 reference pixels.
short const _TraceSell[] = {
	0, 32,
	-213, -522, -233, -505, -277, -457, -437, -298, -457, -273, -487, -250, -522, -215, -522, 228, -485, 270, -478, 272, -405, 343, -397, 358, -285, 463, -275, 482, -212, 537, -195, 540, 227, 538, 253, 518, 288, 480, 388, 385, 455, 312, 533, 237, 538, 222, 538, -177, 533, -217, 453, -302, 348, -402, 305, -450, 233, -520, 212, -523, -113, -522, -180, -525,
	1, 25,
	208, -470, 305, -377, 325, -352, 445, -237, 487, -187, 490, -57, 490, 158, 487, 207, 432, 267, 242, 458, 235, 462, 220, 480, 210, 487, -187, 487, -232, 448, -275, 400, -372, 307, -468, 207, -468, -188, -393, -270, -307, -352, -300, -363, -212, -452, -187, -472, 183, -473,
	2, 70,
	7, -273, -8, -268, -13, -252, -13, -230, -18, -223, -63, -213, -85, -202, -113, -177, -135, -135, -138, -115, -138, -73, -130, -53, -115, -32, -65, 7, -40, 12, -15, 27, -12, 42, -15, 168, -22, 173, -33, 173, -52, 168, -65, 160, -93, 127, -107, 90, -147, 90, -152, 100, -152, 115, -137, 157, -115, 187, -85, 208, -63, 218, -17, 228, -13, 233, -15, 273, -12, 287, 3, 292, 22, 292, 32, 288, 35, 283, 35, 232, 48, 225, 78, 222, 108, 207, 130, 190, 155, 158, 163, 118, 160, 60, 145, 30, 110, 0, 63, -18, 45, -18, 35, -25, 33, -160, 40, -168, 53, -170, 80, -157, 100, -132, 107, -115, 107, -102, 115, -92, 152, -92, 158, -102, 158, -127, 152, -148, 132, -180, 92, -210, 37, -223, 32, -233, 33, -253, 28, -268,
	3, 13,
	38, 32, 48, 32, 70, 40, 98, 65, 110, 85, 113, 112, 112, 127, 95, 153, 73, 170, 50, 180, 43, 180, 35, 173, 33, 50,
	3, 11,
	-33, -170, -18, -170, -13, -163, -13, -38, -18, -33, -35, -38, -68, -63, -82, -82, -85, -95, -85, -123, -70, -148,
	-1
};
// BOLT: cell 163 x 169 reference pixels.
short const _TraceBolt[] = {
	0, 67,
	115, -560, 107, -558, 97, -548, 55, -482, 40, -467, 28, -442, -18, -377, -23, -362, -50, -327, -88, -262, -110, -238, -113, -227, -138, -197, -152, -172, -163, -160, -182, -125, -190, -118, -212, -82, -230, -58, -230, -53, -252, -27, -273, 12, -283, 22, -290, 37, -302, 48, -322, 88, -322, 95, -317, 98, -68, 98, -62, 107, -75, 188, -77, 227, -87, 278, -90, 330, -100, 368, -108, 460, -122, 513, -127, 553, -123, 565, -117, 565, -110, 558, -78, 505, -55, 475, -17, 412, 67, 290, 88, 252, 97, 245, 148, 168, 168, 145, 178, 123, 227, 55, 245, 22, 258, 7, 270, -18, 307, -63, 318, -83, 322, -97, 318, -103, 82, -100, 63, -102, 58, -107, 70, -215, 80, -275, 83, -330, 100, -443, 100, -468, 108, -495,
	1, 48,
	32, -350, 37, -342, 37, -332, 32, -315, 30, -275, 15, -197, 10, -137, 0, -82, 2, -57, 13, -50, 227, -50, 230, -47, 230, -38, 192, 12, 175, 45, 160, 60, 147, 82, 143, 93, 128, 108, 90, 162, 57, 217, 30, 250, 10, 285, -20, 325, -25, 338, -38, 348, -40, 327, -32, 283, -25, 185, -15, 138, -10, 92, -3, 68, -7, 52, -195, 48, -223, 52, -230, 48, -232, 38, -210, 8, -192, -25, -183, -32, -132, -117, -122, -125, -102, -158, -53, -225, -30, -267, 8, -320, 12, -330, 23, -345,
	-1
};
// FLAG: cell 164 x 169 reference pixels.
short const _TraceFlag[] = {
	0, 29,
	248, -383, -285, -385, -297, -380, -298, 355, -297, 378, -293, 382, -257, 383, -252, 382, -247, 373, -247, 12, -242, 5, -138, 2, 233, 3, 243, -2, 232, -28, 205, -70, 188, -83, 183, -98, 153, -135, 143, -155, 122, -180, 118, -190, 128, -203, 133, -220, 172, -265, 228, -343, 235, -358, 245, -367, 250, -377,
	1, 19,
	145, -330, 142, -318, 105, -273, 70, -218, 55, -207, 52, -198, 55, -183, 95, -132, 125, -82, 133, -75, 142, -60, 138, -52, -225, -47, -245, -53, -247, -313, -245, -325, -238, -333, 43, -335, 140, -333,
	-1
};
// COG: cell 164 x 169 reference pixels.
short const _TraceCog[] = {
	0, 111,
	92, -510, -75, -508, -83, -505, -93, -478, -108, -383, -115, -378, -153, -370, -163, -358, -178, -350, -197, -352, -288, -417, -302, -417, -313, -402, -397, -322, -418, -295, -420, -285, -417, -273, -400, -255, -367, -195, -357, -183, -357, -172, -375, -122, -390, -108, -428, -97, -497, -88, -503, -85, -510, -75, -510, 80, -505, 98, -493, 107, -455, 108, -425, 120, -398, 120, -390, 123, -355, 193, -357, 208, -397, 262, -402, 273, -418, 292, -420, 308, -415, 318, -387, 345, -382, 358, -297, 433, -288, 433, -262, 417, -245, 402, -208, 380, -198, 367, -188, 367, -113, 400, -105, 410, -100, 430, -92, 505, -85, 522, -73, 528, 90, 528, 100, 525, 107, 507, 115, 428, 125, 398, 133, 392, 152, 388, 165, 378, 180, 378, 202, 368, 233, 385, 258, 407, 268, 410, 293, 428, 307, 433, 320, 428, 423, 327, 433, 307, 432, 293, 383, 227, 372, 205, 372, 195, 387, 155, 393, 147, 395, 132, 415, 122, 462, 117, 478, 108, 513, 102, 520, 95, 523, 83, 522, -73, 518, -80, 500, -90, 400, -110, 388, -127, 383, -152, 370, -178, 377, -197, 432, -278, 432, -298, 405, -328, 312, -418, 298, -417, 268, -392, 232, -368, 215, -353, 203, -348, 188, -352, 160, -370, 130, -380, 125, -387, 103, -478, 103, -497, 100, -505,
	1, 116,
	-35, -462, 53, -462, 63, -447, 65, -425, 73, -395, 75, -353, 78, -345, 87, -338, 112, -335, 130, -322, 150, -320, 172, -310, 198, -292, 213, -293, 227, -305, 298, -350, 305, -352, 313, -348, 333, -323, 363, -298, 373, -282, 373, -275, 335, -230, 308, -192, 313, -173, 320, -167, 333, -140, 350, -82, 365, -63, 412, -52, 458, -48, 468, -45, 475, -37, 472, 57, 463, 63, 438, 63, 365, 82, 353, 98, 343, 132, 310, 203, 313, 217, 372, 297, 362, 317, 320, 360, 305, 370, 295, 370, 285, 358, 267, 350, 232, 320, 213, 310, 198, 310, 152, 335, 83, 360, 77, 372, 67, 455, 60, 472, 50, 480, -42, 477, -47, 470, -47, 448, -65, 362, -75, 355, -103, 348, -132, 337, -180, 310, -195, 310, -215, 320, -228, 332, -245, 340, -285, 372, -293, 370, -355, 307, -355, 297, -345, 277, -318, 245, -310, 223, -297, 212, -295, 205, -297, 190, -308, 177, -333, 118, -338, 90, -348, 80, -403, 72, -427, 63, -453, 62, -458, 47, -458, -40, -445, -48, -413, -50, -395, -57, -350, -63, -335, -82, -328, -120, -310, -157, -297, -175, -295, -188, -298, -198, -355, -275, -357, -282, -347, -300, -332, -312, -313, -333, -288, -350, -258, -337, -245, -323, -232, -318, -197, -292, -182, -293, -162, -308, -125, -325, -70, -342, -67, -345, -58, -392, -47, -432, -47, -453,
	2, 31,
	-47, -193, -82, -178, -87, -172, -130, -150, -157, -120, -182, -78, -195, -35, -202, 15, -188, 80, -170, 118, -155, 140, -123, 172, -73, 202, 0, 215, 82, 207, 103, 192, 132, 178, 150, 163, 190, 115, 205, 80, 215, 37, 217, 10, 213, -5, 213, -38, 203, -55, 193, -90, 173, -118, 143, -152, 102, -178, 40, -200, -22, -200,
	3, 28,
	-53, -138, -7, -147, 60, -142, 108, -110, 143, -70, 152, -55, 163, -15, 162, 40, 152, 75, 133, 105, 110, 128, 87, 145, 55, 160, 33, 165, -17, 165, -42, 158, -48, 152, -72, 147, -113, 112, -125, 98, -137, 75, -147, 47, -152, 18, -152, -10, -137, -60, -102, -107, -72, -122, -65, -133,
	-1
};
// FACTORY: cell 212 x 251 reference pixels.
short const _TraceFactory[] = {
	0, 61,
	-538, -583, -545, -575, -552, -495, -558, -460, -573, -263, -580, -227, -585, -142, -590, -130, -592, -78, -598, -38, -603, 52, -610, 105, -610, 660, -600, 665, 593, 665, 625, 662, 628, 655, 628, -145, 625, -195, 535, -137, 502, -110, 490, -105, 472, -87, 455, -78, 420, -50, 360, -12, 337, 8, 330, 8, 323, 2, 322, -190, 317, -200, 240, -142, 223, -133, 210, -120, 198, -115, 152, -78, 135, -70, 92, -35, 28, 7, 18, 2, 15, -12, 15, -190, 13, -197, 8, -200, -65, -152, -133, -100, -140, -92, -215, -42, -230, -27, -253, -15, -270, 0, -283, 3, -290, -3, -292, -42, -298, -80, -312, -222, -313, -273, -323, -340, -325, -387, -345, -578, -357, -585,
	-1
};
// SHIELD: cell 208 x 251 reference pixels.
short const _TraceShield[] = {
	0, 82,
	-7, -632, -75, -608, -105, -593, -140, -583, -178, -565, -235, -547, -268, -530, -285, -527, -330, -503, -373, -492, -402, -475, -455, -460, -505, -440, -523, -427, -527, -417, -533, -285, -527, -137, -512, -20, -497, 60, -462, 180, -453, 193, -438, 235, -427, 253, -423, 267, -397, 312, -393, 325, -373, 352, -355, 388, -335, 417, -320, 430, -317, 438, -235, 528, -177, 578, -167, 582, -155, 597, -107, 628, -102, 635, -48, 662, -32, 675, 0, 688, 20, 682, 72, 655, 127, 615, 140, 610, 167, 583, 177, 580, 185, 568, 203, 558, 235, 528, 247, 512, 318, 437, 342, 407, 352, 385, 363, 375, 377, 348, 398, 317, 453, 207, 465, 177, 473, 132, 488, 98, 502, 25, 513, -12, 517, -53, 527, -105, 532, -253, 530, -410, 523, -430, 503, -440, 467, -450, 432, -468, 395, -480, 375, -493, 310, -513, 280, -528, 260, -533, 210, -557, 170, -570, 152, -582, 112, -593, 93, -603, 48, -617, 32, -625,
	1, 65,
	-7, -578, 37, -568, 125, -530, 213, -498, 225, -490, 235, -488, 297, -460, 338, -448, 377, -430, 413, -420, 445, -403, 458, -403, 475, -397, 482, -388, 483, -223, 468, -42, 450, 30, 442, 80, 415, 152, 403, 198, 392, 213, 380, 247, 368, 262, 353, 297, 330, 333, 268, 418, 230, 458, 225, 468, 133, 550, 98, 572, 57, 605, 45, 608, 23, 625, 2, 633, -17, 627, -38, 610, -77, 590, -147, 532, -170, 517, -198, 490, -283, 397, -298, 370, -343, 308, -402, 187, -405, 172, -413, 157, -418, 130, -433, 102, -438, 70, -443, 60, -443, 47, -462, -23, -473, -125, -480, -247, -478, -370, -475, -388, -470, -395, -408, -415, -308, -460, -288, -465, -168, -515, -142, -522, -85, -548, -62, -553, -53, -560,
	2, 44,
	-7, -505, -58, -483, -112, -467, -208, -423, -255, -410, -268, -402, -402, -348, -413, -330, -413, -202, -397, -25, -385, 35, -370, 83, -363, 118, -338, 180, -310, 232, -305, 248, -277, 297, -233, 358, -193, 405, -105, 488, -53, 527, -27, 540, -15, 550, 0, 555, 23, 547, 92, 502, 222, 378, 293, 270, 343, 173, 373, 87, 405, -63, 413, -143, 415, -327, 412, -342, 392, -357, 367, -363, 333, -380, 287, -395, 262, -408, 145, -452, 130, -460, 58, -483, 52, -490, 32, -498,
	-1
};
// HELMET: cell 208 x 251 reference pixels.
short const _TraceHelmet[] = {
	0, 94,
	-85, -588, -117, -577, -145, -575, -177, -563, -205, -558, -258, -535, -275, -532, -333, -502, -382, -470, -440, -418, -507, -337, -512, -320, -535, -280, -552, -233, -562, -217, -575, -147, -583, -127, -592, -63, -592, 102, -600, 135, -625, 173, -627, 193, -623, 207, -593, 237, -563, 253, -518, 270, -505, 278, -488, 282, -478, 288, -458, 288, -425, 302, -328, 310, -317, 315, -300, 333, -260, 357, -243, 377, -233, 382, -185, 423, -170, 432, -155, 447, -138, 453, -122, 468, -93, 485, -57, 493, -27, 510, 50, 585, 92, 618, 107, 637, 133, 658, 148, 660, 168, 648, 185, 627, 222, 592, 235, 575, 237, 560, 230, 548, 107, 447, 87, 420, 90, 388, 88, 333, 95, 262, 97, 147, 105, 112, 118, 100, 155, 90, 375, 87, 468, 80, 533, 80, 585, 73, 613, 62, 625, 47, 633, 27, 632, 0, 613, -38, 568, -70, 558, -83, 538, -187, 532, -208, 523, -222, 517, -250, 507, -265, 490, -307, 470, -340, 403, -427, 358, -468, 278, -522, 225, -542, 212, -550, 153, -565, 135, -573, 112, -575, 58, -587, 8, -587, -12, -590,
	1, 13,
	15, 478, 40, 460, 53, 462, 168, 560, 175, 568, 175, 575, 150, 605, 142, 605, 128, 588, 85, 550, 77, 547, 52, 520, 17, 490,
	1, 8,
	-88, 298, -80, 292, -58, 288, -53, 295, -53, 318, -63, 322, -75, 317, -87, 307,
	1, 30,
	43, 192, 38, 383, 25, 415, 2, 432, -20, 455, -30, 455, -47, 445, -73, 438, -125, 407, -147, 387, -153, 385, -178, 360, -185, 358, -198, 343, -212, 337, -235, 312, -225, 307, -168, 305, -140, 323, -113, 348, -78, 370, -73, 378, -53, 392, -27, 395, -20, 392, -10, 378, -12, 345, -3, 240, 12, 213, 35, 188,
	1, 39,
	-468, 160, -443, 43, -428, 8, -425, -8, -417, -22, -413, -38, -387, -77, -365, -97, -335, -117, -285, -138, -23, -142, 50, -138, 122, -107, 137, -95, 155, -88, 492, -90, 503, -80, 503, -72, 515, -43, 510, -37, 502, -33, 143, -35, 33, -88, 12, -88, 5, -85, -247, -87, -293, -73, -313, -63, -347, -38, -363, -17, -370, 7, -378, 22, -387, 48, -395, 100, -408, 127, -422, 167, -432, 175, -440, 175, -462, 168,
	-1
};
// TANK: cell 208 x 251 reference pixels.
short const _TraceTank[] = {
	0, 8,
	405, 543, 412, 552, 643, 552, 655, 538, 663, 512, 655, 507, 422, 507, 412, 518,
	0, 10,
	-658, 510, -658, 525, -647, 548, -637, 552, -417, 552, -410, 550, -405, 542, -412, 515, -422, 507, -655, 507,
	0, 9,
	-678, 418, -673, 450, -665, 458, -657, 460, -432, 460, -425, 452, -428, 423, -437, 415, -675, 415,
	0, 9,
	678, 417, 675, 413, 440, 415, 432, 420, 423, 453, 433, 462, 665, 460, 672, 455, 675, 447,
	0, 15,
	-383, 322, -392, 327, -387, 378, -377, 437, -370, 453, -368, 477, -365, 488, -358, 492, -353, 488, -338, 425, -338, 412, -355, 355, -362, 345, -363, 332, -370, 323,
	0, 14,
	393, 318, 380, 318, 370, 323, 360, 358, 345, 390, 338, 418, 352, 470, 363, 493, 368, 487, 368, 465, 377, 438, 388, 362, 397, 335, 397, 322,
	0, 8,
	440, 357, 445, 363, 683, 363, 693, 357, 698, 320, 695, 317, 457, 318, 452, 323,
	0, 9,
	-697, 327, -688, 360, -675, 365, -447, 365, -440, 360, -445, 327, -448, 320, -455, 317, -685, 318,
	0, 17,
	-362, 188, -325, 280, -325, 290, -317, 312, -310, 322, -295, 377, -285, 392, -265, 395, 285, 393, 297, 380, 323, 303, 328, 278, 337, 265, 338, 253, 365, 192, 360, 182, -352, 182,
	0, 9,
	-730, 192, -735, 265, -727, 270, -397, 270, -393, 267, -393, 253, -415, 190, -427, 182, -722, 183,
	0, 10,
	733, 188, 722, 180, 637, 183, 425, 183, 413, 200, 393, 257, 393, 265, 400, 270, 735, 268, 740, 263,
	0, 10,
	325, 17, 343, 47, 367, 72, 397, 118, 410, 132, 685, 132, 685, 127, 667, 107, 567, 15, 335, 13,
	0, 10,
	-338, 127, -335, 133, 345, 130, 262, 17, 45, 13, -255, 15, -265, 23, -278, 47, -305, 78, -310, 90,
	0, 8,
	-322, 18, -327, 13, -567, 15, -677, 120, -678, 130, -408, 132, -393, 117, -362, 67,
	0, 24,
	-478, -130, -475, -115, -405, -48, -385, -35, 385, -35, 393, -37, 412, -52, 477, -118, 475, -135, 448, -177, 433, -210, 418, -228, 417, -238, 405, -260, 390, -280, 363, -328, 347, -343, -347, -343, -355, -337, -370, -308, -378, -300, -390, -275, -443, -190, -450, -172,
	0, 9,
	72, -433, 70, -402, 75, -388, 243, -388, 248, -392, 250, -428, 243, -438, 90, -440, 75, -438,
	1, 18,
	-5, -287, 33, -282, 63, -267, 80, -250, 100, -220, 103, -202, 102, -160, 90, -135, 67, -105, 33, -88, 15, -83, -23, -85, -65, -107, -83, -130, -98, -163, -97, -208, -73, -252, -42, -277,
	2, 16,
	-2, -238, -15, -235, -37, -222, -50, -198, -50, -175, -45, -160, -33, -143, -5, -132, 7, -132, 32, -140, 43, -152, 55, -173, 55, -192, 45, -213, 33, -227, 23, -233,
	-1
};

float const HUD_MODE_CELL = 164.0f;		// A mode button on the sheet, in its pixels: 164 wide by 169.
float const HUD_TAB_CELL = 210.0f;		// A build tab on the sheet: 210 wide by 251.
unsigned const HUD_SHEET_FRAME = 0x24252B;	// Colours sampled from the sheet.
unsigned const HUD_SHEET_TILE = 0x111317;
unsigned const HUD_SHEET_GREY = 0x828486;
short const * const _TraceModes[5] = {_TraceWrench, _TraceSell, _TraceBolt, _TraceFlag, _TraceCog};
short const * const _TraceTabs[4] = {_TraceFactory, _TraceShield, _TraceHelmet, _TraceTank};


void Parse_Glyph(int glyph)
{
	HudGlyphStruct & out = _Glyphs[glyph];
	out.IsParsed = true;

	char const * at = _GlyphData[glyph];
	std::vector<float> path;
	float cx = 0.0f;
	float cy = 0.0f;
	char command = 0;

	auto number = [&at](void) -> float {
		while (*at == ' ' || *at == ',') at++;
		char * end = nullptr;
		float value = strtof(at, &end);
		at = (end != nullptr && end != at) ? end : at + (*at != '\0' ? 1 : 0);
		return(value);
	};
	auto flush = [&](bool closed) {
		if (path.size() >= 4) {
			out.Paths.push_back(path);
			out.Closed.push_back(closed);
		}
		path.clear();
	};
	auto point = [&](float x, float y) {
		path.push_back(x);
		path.push_back(y);
		cx = x;
		cy = y;
	};

	while (*at != '\0') {
		while (*at == ' ' || *at == ',') at++;
		if (*at == '\0') break;
		if ((*at >= 'A' && *at <= 'Z')) {
			command = *at++;
			if (command == 'Z') {
				float sx = path.size() >= 2 ? path[0] : cx;
				float sy = path.size() >= 2 ? path[1] : cy;
				flush(true);
				cx = sx;
				cy = sy;
				continue;
			}
		}
		switch (command) {
			case 'M': {
				flush(false);
				float x = number();
				float y = number();
				point(x, y);
				command = 'L';
				break;
			}
			case 'L': {
				float x = number();
				float y = number();
				if (path.empty()) point(cx, cy);
				point(x, y);
				break;
			}
			case 'H': {
				float x = number();
				if (path.empty()) point(cx, cy);
				point(x, cy);
				break;
			}
			case 'V': {
				float y = number();
				if (path.empty()) point(cx, cy);
				point(cx, y);
				break;
			}
			case 'C': {
				float x1 = number();
				float y1 = number();
				float x2 = number();
				float y2 = number();
				float x3 = number();
				float y3 = number();
				float x0 = cx;
				float y0 = cy;
				if (path.empty()) point(cx, cy);
				for (int step = 1; step <= 12; step++) {
					float t = step / 12.0f;
					float u = 1.0f - t;
					point(u * u * u * x0 + 3.0f * u * u * t * x1 + 3.0f * u * t * t * x2 + t * t * t * x3,
						u * u * u * y0 + 3.0f * u * u * t * y1 + 3.0f * u * t * t * y2 + t * t * t * y3);
				}
				break;
			}
			case 'A': {
				float rx = number();
				float ry = number();
				number();
				bool large = number() != 0.0f;
				bool sweep = number() != 0.0f;
				float x2 = number();
				float y2 = number();
				float x1 = cx;
				float y1 = cy;
				if (path.empty()) point(cx, cy);
				float dx = (x1 - x2) / 2.0f;
				float dy = (y1 - y2) / 2.0f;
				float lambda = (dx * dx) / (rx * rx) + (dy * dy) / (ry * ry);
				if (lambda > 1.0f) {
					float grow = sqrtf(lambda);
					rx *= grow;
					ry *= grow;
				}
				float denominator = rx * rx * dy * dy + ry * ry * dx * dx;
				float numerator = rx * rx * ry * ry - denominator;
				float coefficient = (denominator > 0.0f) ? sqrtf(std::max(0.0f, numerator / denominator)) : 0.0f;
				if (large == sweep) coefficient = -coefficient;
				float ccx = coefficient * rx * dy / ry;
				float ccy = -coefficient * ry * dx / rx;
				float centerx = ccx + (x1 + x2) / 2.0f;
				float centery = ccy + (y1 + y2) / 2.0f;
				float start = atan2f((dy - ccy) / ry, (dx - ccx) / rx);
				float finish = atan2f((-dy - ccy) / ry, (-dx - ccx) / rx);
				float delta = finish - start;
				float const twopi = 6.2831853f;
				if (!sweep && delta > 0.0f) delta -= twopi;
				if (sweep && delta < 0.0f) delta += twopi;
				int steps = std::max(6, (int)(fabsf(delta) * 6.0f));
				for (int step = 1; step <= steps; step++) {
					float angle = start + delta * step / steps;
					point(centerx + rx * cosf(angle), centery + ry * sinf(angle));
				}
				cx = x2;
				cy = y2;
				break;
			}
			default:
				at++;
				break;
		}
	}
	flush(false);
}


void Draw_Trace(ShellCanvasClass & canvas, short const * data, float cx, float cy, float scale, unsigned ink, unsigned ground)
{
	std::vector<float> points;
	while (data != nullptr && *data >= 0) {
		int depth = *data++;
		int count = *data++;
		points.resize((size_t)count * 2);
		for (int index = 0; index < count * 2; index += 2) {
			points[index] = cx + data[index] * 0.1f * scale;
			points[index + 1] = cy + data[index + 1] * 0.1f * scale;
		}
		data += count * 2;
		canvas.Polygon_Any(points.data(), count, (depth & 1) ? ground : ink);
	}
}


void Draw_Glyph(ShellCanvasClass & canvas, int glyph, float x, float y, float size, float thickness, unsigned rgb, int alpha = 255)
{
	if (glyph < 0 || glyph >= GLYPH_COUNT) return;
	if (!_Glyphs[glyph].IsParsed) {
		Parse_Glyph(glyph);
	}
	HudGlyphStruct const & data = _Glyphs[glyph];
	float scale = size / 48.0f;
	std::vector<float> work;
	for (size_t index = 0; index < data.Paths.size(); index++) {
		std::vector<float> const & path = data.Paths[index];
		work.resize(path.size());
		for (size_t at = 0; at + 1 < path.size(); at += 2) {
			work[at] = x + path[at] * scale;
			work[at + 1] = y + path[at + 1] * scale;
		}
		canvas.Polyline(work.data(), (int)(work.size() / 2), thickness, rgb, alpha, data.Closed[index]);

		/*
		**	Round joins and caps: a dot the width of the stroke on every corner, so that the
		**	outline icons have the soft corners of the approved set.
		*/
		float radius = thickness * 0.5f;
		for (size_t at = 0; at + 1 < work.size(); at += 2) {
			canvas.Ellipse(work[at], work[at + 1], radius, radius, rgb, alpha);
		}
	}
}


float Fit_Size(ShellCanvasClass & canvas, char const * text, ShellFontType font, float size, float floor, float width, float tracking = 0.0f)
{
	while (size > floor && canvas.Measure(text, font, size, tracking) > width) {
		size -= 1.0f;
	}
	return(size);
}


float Digit_Cell(ShellCanvasClass & canvas, ShellFontType font, float size)
{
	static std::unordered_map<int, float> _cells;
	int key = (int)font * 100000 + (int)(size * 4.0f + 0.5f);
	auto found = _cells.find(key);
	if (found != _cells.end()) {
		return(found->second);
	}
	float widest = 0.0f;
	char digit[2] = {'0', '\0'};
	for (int value = 0; value < 10; value++) {
		digit[0] = (char)('0' + value);
		widest = std::max(widest, canvas.Measure(digit, font, size));
	}
	_cells[key] = widest;
	return(widest);
}


float Number_Width(ShellCanvasClass & canvas, char const * text, ShellFontType font, float size)
{
	float cell = Digit_Cell(canvas, font, size);
	float width = 0.0f;
	char one[2] = {'\0', '\0'};
	for (char const * at = text; *at != '\0'; at++) {
		if (*at >= '0' && *at <= '9') {
			width += cell;
		} else {
			one[0] = *at;
			width += (*at == ' ') ? cell * 0.5f : canvas.Measure(one, font, size);
		}
	}
	return(width);
}


float Number(ShellCanvasClass & canvas, float x, float y, char const * text, ShellFontType font, float size, unsigned rgb,
	ShellAlignType align = SHELL_ALIGN_LEFT, int alpha = 255)
{
	float total = Number_Width(canvas, text, font, size);
	if (align == SHELL_ALIGN_CENTER) {
		x -= total / 2.0f;
	} else if (align == SHELL_ALIGN_RIGHT) {
		x -= total;
	}
	float cell = Digit_Cell(canvas, font, size);
	char one[2] = {'\0', '\0'};
	for (char const * at = text; *at != '\0'; at++) {
		one[0] = *at;
		if (*at >= '0' && *at <= '9') {
			canvas.Text(x + cell, y, one, font, size, rgb, SHELL_ALIGN_RIGHT, 0.0f, alpha);
			x += cell;
		} else if (*at == ' ') {
			x += cell * 0.5f;
		} else {
			x += canvas.Text(x, y, one, font, size, rgb, SHELL_ALIGN_LEFT, 0.0f, alpha);
		}
	}
	return(total);
}


float Fit_Number(ShellCanvasClass & canvas, char const * text, ShellFontType font, float size, float floor, float width)
{
	while (size > floor && Number_Width(canvas, text, font, size) > width) {
		size -= 1.0f;
	}
	return(size);
}


float Marquee_Shift(float travelled, float overflow, float rest)
{
	if (overflow <= 0.0f) return(0.0f);
	float at = fmodf(travelled, overflow + 2.0f * rest) - rest;
	return(at < 0.0f ? 0.0f : (at > overflow ? overflow : at));
}


std::string Ellipsis(ShellCanvasClass & canvas, char const * text, ShellFontType font, float size, float width)
{
	std::string line = text;
	if (canvas.Measure(line.c_str(), font, size) <= width) {
		return(line);
	}
	while (line.size() > 1) {
		line.pop_back();
		std::string trial = line + "...";
		if (canvas.Measure(trial.c_str(), font, size) <= width) {
			return(trial);
		}
	}
	return(line);
}


void Paint_Brand_Spectator(HudPieceStruct & piece, char const * name, unsigned colour)
{
	Begin_Piece(piece, SHELL_PANEL);
	Draw_Glyph(*_Canvas, GLYPH_EYE, piece.X + 4.0f, piece.Y + 8.0f, 40.0f, 3.0f, HUD_OBSERVER_GREY);
	if (name == nullptr || *name == '\0') {
		_Canvas->Text(piece.X + 62.0f, piece.Y + 12.0f, "OBS", SHELL_FONT_DISPLAY, 28.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.12f);
	} else {
		_Canvas->Text(piece.X + 62.0f, piece.Y + 4.0f, "OBS", SHELL_FONT_MONO, 16.0f, HUD_OBSERVER_GREY_TEXT, SHELL_ALIGN_LEFT, 0.14f);
		_Canvas->Fill(piece.X + 62.0f, piece.Y + 33.0f, 12.0f, 12.0f, colour);
		float const room = piece.W - 82.0f;
		float size = Fit_Size(*_Canvas, name, SHELL_FONT_DISPLAY, 22.0f, 14.0f, room);
		std::string shown = Ellipsis(*_Canvas, name, SHELL_FONT_DISPLAY, size, room);
		_Canvas->Text(piece.X + 80.0f, piece.Y + 28.0f + (22.0f - size) * 0.5f, shown.c_str(), SHELL_FONT_DISPLAY, size, colour);
	}
	End_Piece(piece);
}


void Paint_Off(HudPieceStruct & piece, char const * label)
{
	Begin_Piece(piece, SHELL_PANEL);
	_Canvas->Frame(piece.X, piece.Y, piece.W, piece.H, 2.0f, SHELL_PANEL2);
	_Canvas->Text(piece.X + 16.0f, piece.Y + 12.0f, label, SHELL_FONT_MONO, 22.0f, SHELL_RULE2, SHELL_ALIGN_LEFT, 0.14f);
	_Canvas->Text(piece.X + piece.W - 16.0f, piece.Y + piece.H - 48.0f, "--", SHELL_FONT_DISPLAY, 30.0f, SHELL_RULE2, SHELL_ALIGN_RIGHT);
	End_Piece(piece);
}


void Paint_Brand(HudPieceStruct & piece)
{
	Begin_Piece(piece, SHELL_PANEL);
	bool nod = Player_Is_Nod();
	if (!_Canvas->Draw_Image(nod ? "NOD.PNG" : "GDI.PNG", piece.X, piece.Y + 4.0f, 48.0f, 48.0f)) {
		Draw_Glyph(*_Canvas, nod ? GLYPH_NOD : GLYPH_GDI, piece.X + 4.0f, piece.Y + 8.0f, 40.0f, 3.0f, Accent());
	}
	_Canvas->Text(piece.X + 62.0f, piece.Y + 12.0f, nod ? "NOD" : "GDI", SHELL_FONT_DISPLAY, 28.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.12f);
	End_Piece(piece);
}


void Paint_Clock(HudPieceStruct & piece, char const * game, char const * local)
{
	Begin_Piece(piece, SHELL_PANEL);
	float right = piece.X + piece.W;
	float width = Number(*_Canvas, right, piece.Y + 14.0f, local, SHELL_FONT_MONO, 24.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT);
	_Canvas->Fill(right - width - 14.0f, piece.Y + 14.0f, 2.0f, 30.0f, SHELL_RULE);
	float room = piece.W - width - 28.0f;
	float size = Fit_Number(*_Canvas, game, SHELL_FONT_MONO, 24.0f, 16.0f, room);
	Number(*_Canvas, right - width - 28.0f, piece.Y + 14.0f + (24.0f - size) * 0.6f, game, SHELL_FONT_MONO, size, SHELL_WHITE, SHELL_ALIGN_RIGHT);
	End_Piece(piece);
}


void Draw_Bolt(ShellCanvasClass & canvas, float x, float y, float size, unsigned rgb)
{
	float const s = size / 48.0f;
	float points[12] = {27, 4, 11, 27, 22, 27, 20, 44, 37, 19, 26, 19};
	for (int at = 0; at < 12; at += 2) {
		points[at] = x + points[at] * s;
		points[at + 1] = y + points[at + 1] * s;
	}
	canvas.Polygon_Any(points, 6, rgb);
}


void Draw_Storage(HudPieceStruct & piece, int stored, int capacity)
{
	if (capacity <= 0) {
		return;
	}
	stored = std::clamp(stored, 0, capacity);
	bool full = stored >= capacity;
	bool high = !full && (long long)stored * 100 >= (long long)capacity * 80;
	unsigned fill = full ? SHELL_RED : (high ? 0xE6B422 : 0xE8E8E8);
	char text[32];
	if (full) {
		strcpy(text, "FULL");
	} else {
		sprintf(text, "%d/%d", stored, capacity);
	}
	float const size = 16.0f;
	float const right = piece.X + piece.W - 16.0f;
	float textw = Number_Width(*_Canvas, text, SHELL_FONT_MONO, size);
	float const y = piece.Y + piece.H - 18.0f;
	Number(*_Canvas, right, y - size * 0.6f, text, SHELL_FONT_MONO, size, SHELL_BLACK, SHELL_ALIGN_RIGHT);
	float const barx = piece.X + 16.0f;
	float const barw = std::max(20.0f, right - textw - 12.0f - barx);
	_Canvas->Fill(barx, y - 4.0f, barw, 8.0f, 0x1A1A1A);
	_Canvas->Fill(barx + 1.0f, y - 3.0f, (barw - 2.0f) * (float)stored / (float)capacity, 6.0f, fill);
}


void Paint_Credits(HudPieceStruct & piece, int credits, int income, bool observer, int stored, int capacity)
{
	unsigned accent = Accent();
	Begin_Piece(piece, accent);
	char text[48];
	_Canvas->Text(piece.X + 16.0f, piece.Y + 12.0f, observer ? "OBS" : "CR", SHELL_FONT_MONO, 22.0f, SHELL_BLACK, SHELL_ALIGN_LEFT, 0.14f);
	if (!observer) {
		if (income < 0) {
			strcpy(text, "--/MIN");
		} else {
			sprintf(text, "+%d/MIN", income);
		}
		Number(*_Canvas, piece.X + piece.W - 16.0f, piece.Y + 12.0f, text, SHELL_FONT_MONO, 22.0f, SHELL_BLACK, SHELL_ALIGN_RIGHT);
	}

	/*
	**	The figure with thousands separated.
	*/
	char digits[24];
	sprintf(digits, "%d", std::max(credits, 0));
	int length = (int)strlen(digits);
	int out = 0;
	for (int index = 0; index < length; index++) {
		if (index > 0 && ((length - index) % 3) == 0) {
			text[out++] = ',';
		}
		text[out++] = digits[index];
	}
	text[out] = '\0';
	float const lift = (capacity > 0) ? 22.0f : 0.0f;
	float size = Fit_Number(*_Canvas, text, SHELL_FONT_DISPLAY, capacity > 0 ? 34.0f : 42.0f, 24.0f, piece.W - 32.0f);
	Number(*_Canvas, piece.X + piece.W - 16.0f, piece.Y + piece.H - 14.0f - lift - size * 1.15f, text, SHELL_FONT_DISPLAY, size, SHELL_BLACK, SHELL_ALIGN_RIGHT);
	Draw_Storage(piece, stored, capacity);
	End_Piece(piece);
}


void Paint_Power(HudPieceStruct & piece, int output, int drain, bool beat)
{
	/*
	**	Three states, none of them left to colour alone. Normal is green. Caution, when the
	**	drain has come within HUD_POWER_CAUTION of the output, is gold with a warning triangle.
	**	Low power (drain above output) is red, pulses slowly and says LOW POWER.
	*/
	bool low = drain > output;
	bool caution = !low && output > 0 && (float)drain >= HUD_POWER_CAUTION * (float)output;
	unsigned fill = low ? (beat ? SHELL_RED : 0x8E1F1B) : (caution ? 0xE6B422 : SHELL_GREEN);
	if (output <= 0 && drain <= 0) {
		fill = SHELL_PANEL2;
		low = false;
		caution = false;
	}
	unsigned ink = (fill == SHELL_PANEL2) ? SHELL_MUTED : (low ? SHELL_WHITE : SHELL_BLACK);
	Begin_Piece(piece, fill);
	char const * label = low ? "LOW POWER" : "PWR";
	float labelx = piece.X + 14.0f;
	if (caution) {
		float const tx = piece.X + 14.0f;
		float const ty = piece.Y + 10.0f;
		float triangle[6] = {tx + 14.0f, ty, tx + 28.0f, ty + 24.0f, tx, ty + 24.0f};
		_Canvas->Polygon_Any(triangle, 3, SHELL_BLACK);
		_Canvas->Line(tx + 14.0f, ty + 8.0f, tx + 14.0f, ty + 16.0f, 3.0f, fill);
		_Canvas->Ellipse(tx + 14.0f, ty + 20.0f, 2.0f, 2.0f, fill);
		labelx += 40.0f;
	}
	float labelsize = Fit_Size(*_Canvas, label, SHELL_FONT_MONO, 22.0f, 12.0f, piece.W - 28.0f - (labelx - piece.X - 14.0f), 0.1f);
	_Canvas->Text(labelx, piece.Y + 12.0f, label, SHELL_FONT_MONO, labelsize, ink, SHELL_ALIGN_LEFT, 0.1f);
	char text[32];
	sprintf(text, "%d/%d", output, drain);
	float size = Fit_Number(*_Canvas, text, SHELL_FONT_DISPLAY, 30.0f, 16.0f, piece.W - 28.0f);
	Number(*_Canvas, piece.X + piece.W - 14.0f, piece.Y + piece.H - 14.0f - size * 1.15f, text, SHELL_FONT_DISPLAY, size, ink, SHELL_ALIGN_RIGHT);
	if (low) {
		_Canvas->Frame(piece.X, piece.Y, piece.W, piece.H, 4.0f, beat ? SHELL_WHITE : SHELL_RED);
	}
	End_Piece(piece);
}


void Paint_Radar_Head(HudPieceStruct & piece, bool online)
{
	Begin_Piece(piece, SHELL_PANEL);
	_Canvas->Frame(piece.X, piece.Y, piece.W, piece.H + 2.0f, 2.0f, SHELL_RULE);
	_Canvas->Text(piece.X + 12.0f, piece.Y + 6.0f, "RADAR", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	_Canvas->Text(piece.X + piece.W - 12.0f, piece.Y + 6.0f, online ? "ONLINE" : "OFFLINE", SHELL_FONT_MONO, 22.0f, online ? SHELL_GREEN : SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
	End_Piece(piece);
}


void Paint_Tab(HudPieceStruct & piece, int tab, bool active, bool flash, bool ready, bool hover)
{
	/*
	**	As on the sheet: the traced solid pictogram in grey on a dark tile with a thin
	**	frame, or, for the tab in use, in black on a solid block of the side's colour.
	*/
	unsigned accent = Accent();
	unsigned ground = active ? accent : HUD_SHEET_TILE;
	Begin_Piece(piece, ground);
	unsigned ink = active ? SHELL_BLACK : (flash ? Accent_Text() : (hover ? SHELL_WHITE : HUD_SHEET_GREY));
	if (!active) {
		_Canvas->Frame(piece.X, piece.Y, piece.W, piece.H, 2.0f, (flash || hover) ? SHELL_WHITE : HUD_SHEET_FRAME);
	}
	Draw_Trace(*_Canvas, _TraceTabs[tab], piece.X + piece.W / 2.0f, piece.Y + piece.H / 2.0f, piece.W / HUD_TAB_CELL, ink, ground);
	if (ready) {
		_Canvas->Fill(piece.X + piece.W - 20.0f, piece.Y + 6.0f, 14.0f, 14.0f, active ? SHELL_BLACK : accent);
	}
	if (Options.ShowKeyHints) {
		_Canvas->Fill(piece.X + 6.0f, piece.Y + 6.0f, 26.0f, 26.0f, active ? SHELL_BLACK : SHELL_PANEL);
		_Canvas->Text(piece.X + 19.0f, piece.Y + 8.0f, _TabKeys[tab], SHELL_FONT_MONO, 18.0f, active ? accent : SHELL_WHITE, SHELL_ALIGN_CENTER);
	}
	End_Piece(piece);
}


void Paint_Card(HudPieceStruct & piece, HudCardStruct const & card, bool hover, unsigned marquee, int pulse)
{
	if (card.State == CARD_EMPTY) {
		Begin_Piece(piece, SHELL_PANEL);
		_Canvas->Frame(piece.X, piece.Y, piece.W, piece.H, 2.0f, SHELL_PANEL2);
		End_Piece(piece);
		return;
	}

	unsigned accent = Accent();
	unsigned accenttext = Accent_Text();
	bool off = (card.State == CARD_LOCK || card.State == CARD_BUSY);
	Begin_Piece(piece, off ? SHELL_BLACK : SHELL_PANEL2);

	unsigned border = SHELL_RULE;
	if (card.State == CARD_READY) {
		border = accent;
	} else if (card.State == CARD_BUILDING || card.State == CARD_CHARGING) {
		border = accenttext;
	} else if (hover && !off) {
		border = SHELL_WHITE;
	}

	/*
	**	The original cameo, enlarged by a whole number so that it stays sharp.
	*/
	Rect device = Piece_Rect(piece);
	HudCameoStruct const * cameo = Fetch_Cameo(card.Cameo);
	float const barh = HUD_CARD_BAR;
	bool progress = (card.State == CARD_BUILDING || card.State == CARD_HOLD || card.State == CARD_CHARGING);
	int percent = 0;
	if (card.State == CARD_READY) {
		percent = 100;
	} else if (progress) {
		percent = std::clamp(card.Stage * 100 / FactoryClass::STEP_COUNT, 0, 100);
	}

	// The cameo's design-unit place comes from the whole device pixels it is blitted at, so
	// the overlays, chips and bar line up with it exactly.
	bool shrunk = (_CameoFit < 1.0f);
	float cameow = (64.0f * _CameoScale * _CameoFit) / _Scale;
	float cameoh = (48.0f * _CameoScale * _CameoFit) / _Scale;
	if (cameo != nullptr) {
		cameow = cameo->Width * _CameoFit / _Scale;
		cameoh = cameo->Height * _CameoFit / _Scale;
	}
	int dx = device.X + (int)floorf((device.Width - cameow * _Scale) * 0.5f);
	int dy = device.Y + (int)floorf(HUD_CARD_TOP * _Scale + 0.5f);
	float cameoleft = dx / _Scale;
	float cameotop = dy / _Scale;
	float cameobottom = cameotop + cameoh;
	float texttop = cameobottom + 3.0f;
	if (cameo != nullptr) {
		bool const dimmed = (off && !progress);
		if (shrunk || cameo->SourceWidth > 0) {
			Draw_Cameo(*_Canvas, *cameo, dimmed, cameoleft, cameotop, cameow, cameoh);
		} else {
			Blit_Cameo(dimmed ? cameo->Dim : cameo->Normal, cameo->Width, cameo->Height, dx, dy, device);
		}
		if (progress) {

			/*
			**	The unbuilt part of the cameo lies under a solid sheet of the player's
			**	house colour, which draws back from the bottom up as the item is built.
			*/
			float unbuilt = cameoh * (100 - percent) / 100.0f;
			if (unbuilt > 0.0f) {
				unsigned house = Accent();
				HouseClass const * owner = (_PaintHouse != nullptr) ? _PaintHouse : PlayerPtr;
				if (owner != NULL && !owner->IsObserver) {
					house = ((unsigned)std::clamp(owner->RemapColorRGB.Get_Red(), 0, 255) << 16) |
						((unsigned)std::clamp(owner->RemapColorRGB.Get_Green(), 0, 255) << 8) |
						(unsigned)std::clamp(owner->RemapColorRGB.Get_Blue(), 0, 255);
				}
				_Canvas->Sync();
				_Canvas->Fill(cameoleft, cameotop, cameow, unbuilt, house, card.State == CARD_HOLD ? 150 : 205);
			}
		}
	}
	if (progress) {
		float line = cameobottom - cameoh * percent / 100.0f;
		if (card.State == CARD_HOLD) {

			/*
			**	On hold: the unbuilt part is hatched, so that it cannot be taken for
			**	production that is merely slow.
			*/
			_Canvas->Set_Clip(piece.X + 4.0f, cameotop, piece.W - 8.0f, std::max(0.0f, line - cameotop));
			for (float offset = -cameoh; offset < piece.W; offset += 22.0f) {
				_Canvas->Line(piece.X + offset, cameobottom, piece.X + offset + cameoh, cameotop, 5.0f, SHELL_WHITE, 70);
			}
			_Canvas->Set_Clip(piece.X, piece.Y, piece.W, piece.H);
		}
		_Canvas->Fill(piece.X + 4.0f, line - 2.0f, piece.W - 8.0f, 4.0f, card.State == CARD_HOLD ? SHELL_WHITE : accent);
	}

	/*
	**	The name is shown when the player has sidebar text turned on (the game's own
	**	option). It is never cut short: it is shrunk to fit, and beyond that it scrolls.
	*/
	unsigned ink = off ? SHELL_MUTED : SHELL_WHITE;
	float inner = piece.W - 16.0f;
	float size = Fit_Size(*_Canvas, card.Name, SHELL_FONT_BODY_BOLD, 20.0f, 14.0f, inner);
	float width = _Canvas->Measure(card.Name, SHELL_FONT_BODY_BOLD, size);
	if (!Map.IsCameoText) {
		// No captions: the name is in the tooltip.
	} else if (width <= inner) {
		_Canvas->Text(piece.X + piece.W / 2.0f, texttop + (22.0f - size) * 0.5f, card.Name, SHELL_FONT_BODY_BOLD, size, ink, SHELL_ALIGN_CENTER);
	} else {
		float rate = hover ? 6.0f : 3.0f;
		float shift = Marquee_Shift(marquee * rate, width - inner, 20.0f * rate);
		_Canvas->Set_Clip(piece.X + 8.0f, texttop, inner, 24.0f);
		_Canvas->Text(piece.X + 8.0f - shift, texttop + (22.0f - size) * 0.5f, card.Name, SHELL_FONT_BODY_BOLD, size, ink);
		_Canvas->Set_Clip(piece.X, piece.Y, piece.W, piece.H);
	}

	/*
	**	Cost on the cameo's lower left, the number queued on its lower right, each on
	**	its own dark plate so that it reads over any art. The type size follows the
	**	cameo's width (24 at 128 units), so both plates always fit side by side.
	*/
	char text[32];
	float const chipfont = std::clamp(cameow / 128.0f * 24.0f, 14.0f, 24.0f);
	float const chippad = chipfont / 3.0f;
	float const chiph = chipfont * 1.42f;
	float chiptop = cameobottom - chiph;
	if (card.Type != RTTI_SPECIAL) {
		sprintf(text, "%d", card.Cost);
		float chipw = _Canvas->Measure(text, SHELL_FONT_MONO, chipfont) + chippad * 2.0f;
		_Canvas->Fill(cameoleft, chiptop, chipw, chiph, SHELL_BLACK);
		_Canvas->Text(cameoleft + chippad, chiptop + chipfont / 12.0f, text, SHELL_FONT_MONO, chipfont, off ? SHELL_MUTED : accenttext);
	}
	if (card.Count > 0) {
		sprintf(text, "x%d", card.Count);
		float chipw = _Canvas->Measure(text, SHELL_FONT_MONO, chipfont) + chippad * 2.0f;
		_Canvas->Fill(cameoleft + cameow - chipw, chiptop, chipw, chiph, SHELL_BLACK);
		_Canvas->Text(cameoleft + cameow - chippad, chiptop + chipfont / 12.0f, text, SHELL_FONT_MONO, chipfont, SHELL_WHITE, SHELL_ALIGN_RIGHT);
	}

	/*
	**	The state, spelled out and large in the middle of the cameo: the percentage while
	**	building or charging, HOLD beside a pause mark, READY pulsing. Lesser states (LOCK,
	**	BUSY, a special's own wording) keep the small badge in the corner.
	*/
	float midx = piece.X + piece.W / 2.0f;
	float midy = cameotop + cameoh / 2.0f;
	bool wordy = (card.State == CARD_CHARGING && strchr(card.Badge, '%') == NULL);
	if (card.State == CARD_READY) {
		unsigned plate = (pulse >= 3) ? SHELL_WHITE : accent;
		float size = Fit_Size(*_Canvas, "READY", SHELL_FONT_DISPLAY, std::min(34.0f, cameoh * 0.36f), 12.0f, piece.W - 36.0f, 0.08f);
		float platew = _Canvas->Measure("READY", SHELL_FONT_DISPLAY, size, 0.08f) + 24.0f;
		float plateh = size * 1.3f + 14.0f;
		_Canvas->Fill(midx - platew / 2.0f, midy - plateh / 2.0f, platew, plateh, plate);
		_Canvas->Text(midx, midy - size * 0.66f, "READY", SHELL_FONT_DISPLAY, size, SHELL_BLACK, SHELL_ALIGN_CENTER, 0.08f);
	} else if (progress && !wordy) {
		char big[16];
		if (card.State == CARD_HOLD) {
			strcpy(big, "HOLD");
		} else {
			sprintf(big, "%d%%", percent);
		}
		bool hold = (card.State == CARD_HOLD);
		float bigmax = std::min(40.0f, cameoh * 0.42f);
		float size = hold ? Fit_Size(*_Canvas, big, SHELL_FONT_DISPLAY, bigmax, 12.0f, piece.W - 70.0f) : Fit_Number(*_Canvas, "100%", SHELL_FONT_DISPLAY, bigmax, 12.0f, piece.W - 40.0f);
		float textw = hold ? _Canvas->Measure(big, SHELL_FONT_DISPLAY, size) : Number_Width(*_Canvas, "100%", SHELL_FONT_DISPLAY, size);
		float mark = (card.State == CARD_HOLD) ? 30.0f : 0.0f;
		float platew = textw + mark + 24.0f;
		float plateh = size * 1.3f + 12.0f;
		float left = midx - platew / 2.0f;
		_Canvas->Fill(left, midy - plateh / 2.0f, platew, plateh, SHELL_BLACK, 215);
		if (card.State == CARD_HOLD) {
			_Canvas->Fill(left + 12.0f, midy - size * 0.45f, 7.0f, size * 0.9f, SHELL_WHITE);
			_Canvas->Fill(left + 25.0f, midy - size * 0.45f, 7.0f, size * 0.9f, SHELL_WHITE);
		}
		if (hold) {
			_Canvas->Text(left + 12.0f + mark, midy - size * 0.66f, big, SHELL_FONT_DISPLAY, size, SHELL_WHITE);
		} else {
			// Right-aligned inside a plate that never changes size, so the % sign stays put.
			Number(*_Canvas, left + 12.0f + textw, midy - size * 0.66f, big, SHELL_FONT_DISPLAY, size, accenttext, SHELL_ALIGN_RIGHT);
		}
	} else if (card.Badge[0] != '\0') {
		unsigned badgeink = (card.State == CARD_CHARGING) ? accenttext : SHELL_MUTED;
		float badgesize = Fit_Size(*_Canvas, card.Badge, SHELL_FONT_MONO, chipfont, 12.0f, piece.W - 24.0f, 0.06f);
		float badgewidth = _Canvas->Measure(card.Badge, SHELL_FONT_MONO, badgesize, 0.06f) + 18.0f;
		_Canvas->Fill(piece.X + piece.W - badgewidth - 2.0f, piece.Y + 2.0f, badgewidth, badgesize * 1.3f + 6.0f, SHELL_BLACK);
		_Canvas->Text(piece.X + piece.W - 11.0f, piece.Y + 4.0f, card.Badge, SHELL_FONT_MONO, badgesize, badgeink, SHELL_ALIGN_RIGHT, 0.06f);
	}

	/*
	**	A thick bar along the bottom edge carries the same progress.
	*/
	if (percent > 0 || progress) {
		_Canvas->Fill(piece.X, piece.Y + piece.H - barh, piece.W, barh, SHELL_BLACK);
		_Canvas->Fill(piece.X, piece.Y + piece.H - barh, piece.W * percent / 100.0f, barh, card.State == CARD_HOLD ? SHELL_MUTED : ((card.State == CARD_READY && pulse >= 3) ? SHELL_WHITE : accent));
	}
	if (card.State == CARD_READY) {
		_Canvas->Frame(piece.X, piece.Y, piece.W, piece.H, 6.0f, (pulse >= 3) ? SHELL_WHITE : accent);
	}
	_Canvas->Frame(piece.X, piece.Y, piece.W, piece.H, 2.0f, border);
	{
		int slot = (int)(&piece - &_Pieces[PIECE_CARD]);
		if (Options.ShowKeyHints && slot >= 0 && slot < HUD_CARDS && _GridChip[slot][0] != '\0' && !off) {
			float const hint = chipfont;
			_Canvas->Fill(cameoleft + 3.0f, cameotop + 3.0f, hint, hint, SHELL_PANEL);
			_Canvas->Frame(cameoleft + 3.0f, cameotop + 3.0f, hint, hint, 1.5f, SHELL_RULE2);
			_Canvas->Text(cameoleft + 3.0f + hint / 2.0f, cameotop + 3.0f + hint * 0.08f, _GridChip[slot], SHELL_FONT_MONO, hint * 0.78f, SHELL_WHITE, SHELL_ALIGN_CENTER);
		}
	}
	End_Piece(piece);
}


void Paint_Queue(HudPieceStruct & piece, HudCardStruct const & item, bool hover)
{
	Begin_Piece(piece, SHELL_BLACK);
	if (item.State == CARD_EMPTY) {
		_Canvas->Frame(piece.X, piece.Y, piece.W, piece.H, 2.0f, SHELL_RULE);
		_Canvas->Line(piece.X + piece.W / 2.0f - 10.0f, piece.Y + piece.H / 2.0f, piece.X + piece.W / 2.0f + 10.0f, piece.Y + piece.H / 2.0f, 2.4f, SHELL_RULE);
		End_Piece(piece);
		return;
	}

	HudCameoStruct const * cameo = Fetch_Cameo(item.Cameo);
	if (cameo != nullptr) {
		float height = piece.H - 12.0f;
		float width = std::min(piece.W - 4.0f, height * cameo->Width / cameo->Height);
		height = width * cameo->Height / cameo->Width;
		Draw_Cameo(*_Canvas, *cameo, false, piece.X + (piece.W - width) / 2.0f, piece.Y + 2.0f, width, height);
	}
	char text[16];
	if (item.Count > 1) {
		sprintf(text, "%d", item.Count);
		float width = _Canvas->Measure(text, SHELL_FONT_MONO, 22.0f) + 10.0f;
		_Canvas->Fill(piece.X + piece.W - width - 2.0f, piece.Y + 2.0f, width, 28.0f, SHELL_BLACK);
		Number(*_Canvas, piece.X + piece.W - 7.0f, piece.Y + 2.0f, text, SHELL_FONT_MONO, 22.0f, Accent_Text(), SHELL_ALIGN_RIGHT);
	}
	if (item.State == CARD_HOLD) {
		_Canvas->Fill(piece.X + 2.0f, piece.Y + 2.0f, 16.0f, 22.0f, SHELL_BLACK);
		_Canvas->Fill(piece.X + 5.0f, piece.Y + 5.0f, 4.0f, 16.0f, SHELL_WHITE);
		_Canvas->Fill(piece.X + 12.0f, piece.Y + 5.0f, 4.0f, 16.0f, SHELL_WHITE);
	}
	int percent = (item.State == CARD_READY) ? 100 : ((item.State == CARD_BUILDING || item.State == CARD_HOLD) ? item.Stage * 100 / FactoryClass::STEP_COUNT : 0);
	_Canvas->Fill(piece.X, piece.Y + piece.H - 8.0f, piece.W, 8.0f, SHELL_BLACK);
	if (percent > 0) {
		_Canvas->Fill(piece.X, piece.Y + piece.H - 8.0f, piece.W * percent / 100.0f, 8.0f, item.State == CARD_HOLD ? SHELL_MUTED : Accent());
	}
	_Canvas->Frame(piece.X, piece.Y, piece.W, piece.H, 2.0f, item.State == CARD_READY ? Accent() : (hover ? SHELL_WHITE : SHELL_RULE));
	End_Piece(piece);
}


void Paint_Pager(HudPieceStruct & piece, int page, int pages, int hoverpart)
{
	Begin_Piece(piece, SHELL_PANEL);
	bool canprev = page > 1;
	bool cannext = page < pages;
	_Canvas->Frame(piece.X, piece.Y, 96.0f, piece.H, 2.0f, (hoverpart < 0 && canprev) ? SHELL_WHITE : SHELL_RULE);
	_Canvas->Frame(piece.X + piece.W - 96.0f, piece.Y, 96.0f, piece.H, 2.0f, (hoverpart > 0 && cannext) ? SHELL_WHITE : SHELL_RULE);
	Draw_Glyph(*_Canvas, GLYPH_UP, piece.X + 32.0f, piece.Y + (piece.H - 32.0f) / 2.0f, 32.0f, 4.0f, canprev ? SHELL_WHITE : SHELL_RULE2);
	Draw_Glyph(*_Canvas, GLYPH_DOWN, piece.X + piece.W - 64.0f, piece.Y + (piece.H - 32.0f) / 2.0f, 32.0f, 4.0f, cannext ? SHELL_WHITE : SHELL_RULE2);
	char text[32];
	sprintf(text, "PG %d/%d", page, pages);
	_Canvas->Text(piece.X + piece.W / 2.0f, piece.Y + 9.0f, text, SHELL_FONT_MONO, 24.0f, SHELL_MUTED, SHELL_ALIGN_CENTER);
	End_Piece(piece);
}


struct HudWatchRowStruct
{
	char Name[48];
	unsigned Colour;
	bool IsNod;
	bool IsDefeated;
	bool IsCurrent;
};

float const HUD_WATCH_TOP = 56.0f;			// The first row of the house list, below its heading.
float const HUD_WATCH_ROW = 64.0f;
float const HUD_WATCH_PITCH = 72.0f;
float const HUD_WATCH_GAP = 6.0f;			// Between the switcher's cells.


float House_Bar_Cell(HudPieceStruct const & piece, int count)
{
	int cells = count + 1;
	return(std::min(84.0f, (piece.W - HUD_WATCH_GAP * (cells - 1)) / cells));
}


void Paint_House_List(HudPieceStruct & piece, HudWatchRowStruct const * rows, int count, int hover)
{
	Begin_Piece(piece, SHELL_PANEL);
	_Canvas->Text(piece.X + 4.0f, piece.Y + 8.0f, "WATCH A HOUSE", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	_Canvas->Fill(piece.X, piece.Y + 40.0f, piece.W, 2.0f, SHELL_RULE);
	for (int index = 0; index < count; index++) {
		HudWatchRowStruct const & row = rows[index];
		float const x = piece.X;
		float const y = piece.Y + HUD_WATCH_TOP + index * HUD_WATCH_PITCH;
		_Canvas->Fill(x, y, piece.W, HUD_WATCH_ROW, SHELL_PANEL2);
		_Canvas->Fill(x, y, 10.0f, HUD_WATCH_ROW, row.Colour, row.IsDefeated ? 110 : 255);
		char const * side = row.IsDefeated ? "OUT" : (row.IsNod ? "NOD" : "GDI");
		float const sidew = _Canvas->Measure(side, SHELL_FONT_MONO, 18.0f, 0.14f);
		float const room = piece.W - 28.0f - sidew - 24.0f;
		float size = Fit_Size(*_Canvas, row.Name, SHELL_FONT_DISPLAY, 28.0f, 16.0f, room);
		std::string shown = Ellipsis(*_Canvas, row.Name, SHELL_FONT_DISPLAY, size, room);
		_Canvas->Text(x + 28.0f, y + (HUD_WATCH_ROW - size * 1.2f) * 0.5f, shown.c_str(), SHELL_FONT_DISPLAY, size, row.IsDefeated ? SHELL_MUTED : SHELL_WHITE);
		_Canvas->Text(x + piece.W - 16.0f, y + (HUD_WATCH_ROW - 22.0f) * 0.5f, side, SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
		_Canvas->Frame(x, y, piece.W, HUD_WATCH_ROW, 2.0f, (hover == index) ? SHELL_WHITE : SHELL_RULE);
	}
	float const below = piece.Y + HUD_WATCH_TOP + std::max(count, 1) * HUD_WATCH_PITCH + 8.0f;
	if (count == 0) {
		_Canvas->Text(piece.X + 4.0f, piece.Y + HUD_WATCH_TOP + 8.0f, "NO HOUSES", SHELL_FONT_MONO, 20.0f, SHELL_RULE2, SHELL_ALIGN_LEFT, 0.14f);
	} else {
		_Canvas->Text(piece.X + 4.0f, below, "OR CLICK ONE OF ITS UNITS", SHELL_FONT_MONO, 18.0f, SHELL_RULE2, SHELL_ALIGN_LEFT, 0.14f);
	}
	End_Piece(piece);
}


void Paint_House_Bar(HudPieceStruct & piece, HudWatchRowStruct const * rows, int count, int hover)
{
	Begin_Piece(piece, SHELL_PANEL);
	float const cellw = House_Bar_Cell(piece, count);
	float const eye = std::min(cellw, piece.H) * 0.6f;
	_Canvas->Frame(piece.X, piece.Y, cellw, piece.H, 2.0f, (hover == 0) ? SHELL_WHITE : HUD_SHEET_FRAME);
	Draw_Glyph(*_Canvas, GLYPH_EYE, piece.X + (cellw - eye) / 2.0f, piece.Y + (piece.H - eye) / 2.0f, eye, std::max(1.5f, eye * 0.065f), HUD_OBSERVER_GREY);
	for (int index = 0; index < count; index++) {
		HudWatchRowStruct const & row = rows[index];
		float const x = piece.X + (index + 1) * (cellw + HUD_WATCH_GAP);
		char abbrev[4] = {};
		strncpy(abbrev, row.Name, 3);
		if (row.IsCurrent) {
			_Canvas->Fill(x, piece.Y, cellw, piece.H, row.Colour);
		} else {
			_Canvas->Fill(x, piece.Y, cellw, piece.H, SHELL_PANEL2);
			_Canvas->Fill(x, piece.Y + piece.H - 8.0f, cellw, 8.0f, row.Colour, row.IsDefeated ? 110 : 255);
		}
		float size = Fit_Size(*_Canvas, abbrev, SHELL_FONT_MONO, 20.0f, 11.0f, cellw - 8.0f);
		unsigned ink = row.IsCurrent ? SHELL_BLACK : (row.IsDefeated ? SHELL_MUTED : SHELL_WHITE);
		_Canvas->Text(x + cellw / 2.0f, piece.Y + (piece.H - 8.0f - size * 1.2f) * 0.5f, abbrev, SHELL_FONT_MONO, size, ink, SHELL_ALIGN_CENTER);
		_Canvas->Frame(x, piece.Y, cellw, piece.H, 2.0f, (row.IsCurrent || hover == index + 1) ? SHELL_WHITE : HUD_SHEET_FRAME);
	}
	End_Piece(piece);
}


