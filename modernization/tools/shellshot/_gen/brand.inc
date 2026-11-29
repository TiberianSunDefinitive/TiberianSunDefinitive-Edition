void Draw_Brand(ShellCanvasClass & canvas, char const *)
{
	int width = 0;
	int height = 0;
	if (Shell_Image_Size("TSDEF.PNG", width, height) && height > 0) {
		float h = 180.0f;
		canvas.Draw_Image("TSDEF.PNG", MARGIN_X, 48.0f, h * width / height, h);
	} else {
		canvas.Text(MARGIN_X, 96.0f, "TIBERIAN SUN", SHELL_FONT_DISPLAY, 60.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.14f);
	}
}


void Shell_Draw_Brand(ShellCanvasClass & canvas)
{
	Draw_Brand(canvas, nullptr);
}


bool Shell_Logo_Speaking(void)
{
	return((int)(_LogoSpeakUntil - GetTickCount()) > 0);
}


void Shell_Draw_EVA_Tile(ShellCanvasClass & canvas, float right, bool nod)
{
	char const * logo = nod ? "CABAL.PNG" : "EVA.PNG";
	float width = 300.0f;
	float x = right - width;
	bool speaking = Shell_Logo_Speaking();
	unsigned glow = nod ? SHELL_RED : SHELL_GREEN;
	canvas.Fill(x, 96.0f, width, 104.0f, speaking ? SHELL_PANEL2 : SHELL_PANEL);
	canvas.Frame(x, 96.0f, width, 104.0f, speaking ? 4.0f : 2.0f, speaking ? glow : SHELL_RULE);

	int imagewidth = 0;
	int imageheight = 0;
	if (Shell_Image_Size(logo, imagewidth, imageheight) && imageheight > 0) {
		float h = nod ? 80.0f : 60.0f;
		float w = h * imagewidth / imageheight;
		canvas.Draw_Image(logo, x + (width - w) / 2.0f, 96.0f + (104.0f - h) / 2.0f, w, h);
	} else {
		canvas.Text(x + width / 2.0f, 128.0f, nod ? "CABAL" : "EVA", SHELL_FONT_DISPLAY, 34.0f, SHELL_WHITE, SHELL_ALIGN_CENTER, 0.16f);
	}

	// Bars along the foot of the tile move while a line is being spoken.
	if (speaking) {
		float phase = GetTickCount() / 90.0f;
		for (int bar = 0; bar < 15; bar++) {
			float height = 4.0f + 14.0f * (0.5f + 0.5f * sinf(phase + bar * 1.1f) * sinf(phase * 0.37f + bar * 0.5f));
			canvas.Fill(x + 24.0f + bar * 18.0f, 96.0f + 104.0f - 10.0f - height, 10.0f, height, glow);
		}
	}
}


void Shell_Draw_Version(ShellCanvasClass & canvas)
{
	canvas.Text(SHELL_DESIGN_WIDTH - MARGIN_X, 222.0f, "BUILD " OPENTS_VERSION_DISPLAY, SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.12f);
}


