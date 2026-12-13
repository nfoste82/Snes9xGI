/*****************************************************************************\
     Snes9x - Portable Super Nintendo Entertainment System (TM) emulator.
                This file is licensed under the Snes9x License.
   For further information, consult the LICENSE file in the root directory.
\*****************************************************************************/

#include "snes9x.h"
#include "ppu.h"
#include "tile.h"
#include "controls.h"
#include "crosshairs.h"
#include "cheats.h"
#include "movie.h"
#include "screenshot.h"
#include "display.h"
#include "memmap.h"
#include "remaster/runtime/remaster.h"
#include "remaster/runtime/dungeon_transition_attributes.h"

#include <cstring>

extern struct SCheatData		Cheat;
extern struct SLineData			LineData[240];

// Inspector requests only: prove maps/VRAM and tile registers remained stable
// across this rendered frame. Never retained or scanned during normal gameplay.
static std::unique_ptr<RemasterContextRoomCapture> remasterRoomStart;
static std::array<uint32_t,9> remasterRoomRegisters;
static std::array<uint8_t,6> remasterRoomState;
static std::array<uint8_t,4> remasterRoomCompositionRegisters;
// Frame-local format attestation for stock wall observations. An unsupported
// partial render must not be certified by the state of the final span.
static std::array<uint32_t,9> remasterWallOrderRegisters;
static bool remasterWallOrderFormat;
static std::array<uint8_t,4> remasterWallOrderScreens;
static int8_t remasterWallSplitMain;
static std::array<uint8_t,4> RemasterRoomCompositionRegisters() {
	return {Memory.FillRAM[0x212c],Memory.FillRAM[0x212d],Memory.FillRAM[0x2130],Memory.FillRAM[0x2131]};
}
// Same stock subscreen dispatch condition (outside hires). This is a pass
// membership attestation, not a prediction of which pixel wins either pass.
static bool RemasterStockUsesSubscreen(const std::array<uint8_t,4> &screens) {
	return (screens[2]&0x30)!=0x30 && (screens[2]&2) && (screens[3]&0x3f) && (screens[1]&0x1f);
}
static std::array<uint32_t,9> RemasterRoomRegisters() {
	return {PPU.BGMode,PPU.BG[0].NameBase,PPU.BG[1].NameBase,
		PPU.BG[0].SCBase,PPU.BG[1].SCBase,PPU.BG[0].SCSize,PPU.BG[1].SCSize,
		PPU.BG[0].BGSize,PPU.BG[1].BGSize};
}
extern struct SLineMatrixData	LineMatrixData[240];

void S9xComputeClipWindows (void);

void (*S9xCustomDisplayString) (const char *, int, int, bool, int) = NULL;

static void SetupOBJ (void);
static void DrawOBJS (int);
static void DisplayTime (void);
static void DisplayFrameRate (void);
static void DisplayPressedKeys (void);
static void DisplayWatchedAddresses (void);
static void DisplayStringFromBottom (const char *, int, int, bool);
static void DrawBackground (int, uint8, uint8);
static void DrawBackgroundMosaic (int, uint8, uint8);
static void DrawBackgroundOffset (int, uint8, uint8, int);
static void DrawBackgroundOffsetMosaic (int, uint8, uint8, int);
static inline void DrawBackgroundMode7 (int, void (*DrawMath) (uint32, uint32, int), void (*DrawNomath) (uint32, uint32, int), int);
static inline void DrawBackdrop (void);
static inline void RenderScreen (bool8);
static uint16 get_crosshair_color (uint8);
static void S9xDisplayStringType (const char *, int, int, bool, int);

#define TILE_PLUS(t, x)	(((t) & 0xfc00) | ((t + x) & 0x3ff))


bool8 S9xGraphicsInit (void)
{
	S9xInitTileRenderer();
	memset(BlackColourMap, 0, 256 * sizeof(uint16));

	IPPU.OBJChanged = TRUE;
	Settings.BG_Forced = 0;
	Settings.ForcedBackdrop = 0;
	S9xFixColourBrightness();
	S9xBuildDirectColourMaps();

	GFX.ScreenBuffer.resize(MAX_SNES_WIDTH * (MAX_SNES_HEIGHT + 64));
	GFX.Screen = &GFX.ScreenBuffer[GFX.RealPPL * 32];
	GFX.ZERO = (uint16 *) malloc(sizeof(uint16) * 0x10000);
	GFX.SubScreen  = (uint16 *) malloc(GFX.ScreenSize * sizeof(uint16));
	GFX.ZBuffer    = (uint8 *)  malloc(GFX.ScreenSize);
	GFX.SubZBuffer = (uint8 *)  malloc(GFX.ScreenSize);

	if (!GFX.ZERO || !GFX.SubScreen || !GFX.ZBuffer || !GFX.SubZBuffer)
	{
		S9xGraphicsDeinit();
		return (FALSE);
	}

	// Lookup table for 1/2 color subtraction
	memset(GFX.ZERO, 0, 0x10000 * sizeof(uint16));
	for (uint32 r = 0; r <= MAX_RED; r++)
	{
		uint32	r2 = r;
		if (r2 & 0x10)
			r2 &= ~0x10;
		else
			r2 = 0;

		for (uint32 g = 0; g <= MAX_GREEN; g++)
		{
			uint32	g2 = g;
			if (g2 & GREEN_HI_BIT)
				g2 &= ~GREEN_HI_BIT;
			else
				g2 = 0;

			for (uint32 b = 0; b <= MAX_BLUE; b++)
			{
				uint32	b2 = b;
				if (b2 & 0x10)
					b2 &= ~0x10;
				else
					b2 = 0;

				GFX.ZERO[BUILD_PIXEL2(r, g, b)] = BUILD_PIXEL2(r2, g2, b2);
				GFX.ZERO[BUILD_PIXEL2(r, g, b) & ~ALPHA_BITS_MASK] = BUILD_PIXEL2(r2, g2, b2);
			}
		}
	}

	return (TRUE);
}

void S9xGraphicsDeinit (void)
{
	if (GFX.ZERO)       { free(GFX.ZERO);       GFX.ZERO       = NULL; }
	if (GFX.SubScreen)  { free(GFX.SubScreen);  GFX.SubScreen  = NULL; }
	if (GFX.ZBuffer)    { free(GFX.ZBuffer);    GFX.ZBuffer    = NULL; }
	if (GFX.SubZBuffer) { free(GFX.SubZBuffer); GFX.SubZBuffer = NULL; }
}

void S9xGraphicsScreenResize (void)
{
	IPPU.MaxBrightness = PPU.Brightness;

	IPPU.Interlace    = Memory.FillRAM[0x2133] & 1;
	IPPU.InterlaceOBJ = Memory.FillRAM[0x2133] & 2;
	IPPU.PseudoHires = Memory.FillRAM[0x2133] & 8;

	// Interlaced frames render double-width too: the field-aware tile
	// renderers live on the 512-wide path (see S9xSelectTileRenderers).
	if (PPU.BGMode == 5 || PPU.BGMode == 6 || IPPU.PseudoHires || IPPU.Interlace)
	{
		IPPU.DoubleWidthPixels = TRUE;
		IPPU.RenderedScreenWidth = SNES_WIDTH << 1;
	}
	else
	{
		IPPU.DoubleWidthPixels = FALSE;
		IPPU.RenderedScreenWidth = SNES_WIDTH;
	}

	if (IPPU.Interlace)
	{
		GFX.PPL = GFX.RealPPL << 1;
		IPPU.DoubleHeightPixels = TRUE;
		IPPU.RenderedScreenHeight = PPU.ScreenHeight << 1;
		GFX.DoInterlace++;
	}
	else
	{
		GFX.PPL = GFX.RealPPL;
		IPPU.DoubleHeightPixels = FALSE;
		IPPU.RenderedScreenHeight = PPU.ScreenHeight;
	}
}

void S9xBuildDirectColourMaps (void)
{
	IPPU.XB = mul_brightness[PPU.Brightness];

	for (uint32 p = 0; p < 8; p++)
		for (uint32 c = 0; c < 256; c++)
			DirectColourMaps[p][c] = BUILD_PIXEL(IPPU.XB[((c & 7) << 2) | ((p & 1) << 1)], IPPU.XB[((c & 0x38) >> 1) | (p & 2)], IPPU.XB[((c & 0xc0) >> 3) | (p & 4)]);
}

// Mid-scanline INIDISP brightness windows. A.S.P. Air Strike Patrol draws the
// aircraft shadow by dimming $2100 for ~10 dots in the middle of a scanline
// and restoring it before HBlank; a line renderer can't split a line, so the
// events are recorded here and the mismatching pixel spans are re-scaled
// after the frame is done. RenderLine snapshots the brightness each line was
// actually drawn with, so the pass is exact for any Timings.RenderPos.
#define MAX_BRIGHT_EVENTS 64
static struct
{
	uint8	line, x, oldB, newB;
}	bright_events[MAX_BRIGHT_EVENTS];
static int		bright_event_count = 0;
static uint8	line_brightness[240];

void S9xRecordMidLineBrightness (int line, int x, uint8 oldBright, uint8 newBright)
{
	if (bright_event_count >= MAX_BRIGHT_EVENTS || line > 239)
		return;
	bright_events[bright_event_count].line = (uint8) line;
	bright_events[bright_event_count].x    = (uint8) x;
	bright_events[bright_event_count].oldB = oldBright;
	bright_events[bright_event_count].newB = newBright;
	bright_event_count++;
}

static void S9xApplyMidLineBrightness (void);

// Mid-scanline raster spans. A.S.P. also rewrites window-select bytes
// ($2123/$2125, the pause-map transparency stripes) and BG scroll registers
// ($2112, the GOOD LUCK wave) inside the visible line and restores them
// before HBlank, bounding the effect horizontally by write timing. The
// per-line latch applies the rastered value to the whole line, so the events
// are recorded here and the outer spans are re-rendered with the pre-raster
// state after the frame, clipped through the normal window-segment lists.
#define MAX_RASTER_EVENTS 1536
static struct
{
	uint8	line, x, cls, reg;   // cls 0 = $2123+reg window byte, 1 = $210d+reg scroll
	uint16	oldV, newV;
}	raster_events[MAX_RASTER_EVENTS];
static int	raster_event_count = 0;

static int		raster_span_count = 0;   // re-render clip restriction, consumed by S9xUpdateScreen
static uint16	raster_span_l[2], raster_span_r[2];

// Window positions and the backdrop color are HDMA-driven per line (gauge
// shapes, the radar sweep, the ambient-light gradient on CGRAM entry 0), so
// the end-of-frame values are wrong for a re-render; RenderLine snapshots
// what each line actually latched.
static uint8	line_windows[240][4];
static uint16	line_backdrop[240];

static bool mid_line_event_pos (int &line, int &x)
{
	if (!IPPU.RenderThisFrame || raster_event_count >= MAX_RASTER_EVENTS)
		return (false);
	if (CPU.V_Counter < FIRST_VISIBLE_LINE || CPU.V_Counter >= PPU.ScreenHeight + FIRST_VISIBLE_LINE)
		return (false);
	// Writes from HBlank onward (HBlank-IRQ splits, HDMA) belong to the next
	// line and stay on the ordinary per-line latch path.
	if (CPU.Cycles >= Timings.HBlankStart)
		return (false);
	line = CPU.V_Counter - FIRST_VISIBLE_LINE;
	x = CPU.Cycles / ONE_DOT_CYCLE - 22;
	return (x >= 1 && x <= 255 && line <= 239);
}

void S9xRecordMidLineWindowSel (int reg, uint8 oldVal, uint8 newVal)
{
	int	line, x;
	if (oldVal == newVal || !mid_line_event_pos(line, x))
		return;
	raster_events[raster_event_count].line = (uint8) line;
	raster_events[raster_event_count].x    = (uint8) x;
	raster_events[raster_event_count].cls  = 0;
	raster_events[raster_event_count].reg  = (uint8) reg;
	raster_events[raster_event_count].oldV = oldVal;
	raster_events[raster_event_count].newV = newVal;
	raster_event_count++;
}

void S9xRecordMidLineScroll (int reg, uint16 oldVal, uint16 newVal)
{
	int	line, x;
	if (oldVal == newVal || PPU.BGMode == 7 || !mid_line_event_pos(line, x))
		return;
	raster_events[raster_event_count].line = (uint8) line;
	raster_events[raster_event_count].x    = (uint8) x;
	raster_events[raster_event_count].cls  = 1;
	raster_events[raster_event_count].reg  = (uint8) reg;
	raster_events[raster_event_count].oldV = oldVal;
	raster_events[raster_event_count].newV = newVal;
	raster_event_count++;
}

// Same field decode as the $2123-$2125/$2106 handlers, without flush/record.
// reg 0-2 = W12SEL/W34SEL/WOBJSEL, reg 3 = MOSAIC (the map grow-in effect).
static void apply_byte_reg (int reg, uint8 byte)
{
	if (reg == 3)
	{
		PPU.Mosaic     = (byte >> 4) + 1;
		PPU.BGMosaic[0] = (byte & 1);
		PPU.BGMosaic[1] = (byte & 2);
		PPU.BGMosaic[2] = (byte & 4);
		PPU.BGMosaic[3] = (byte & 8);
		return;
	}

	const int	n = reg * 2;
	PPU.ClipWindow1Enable[n]     = !!(byte & 0x02);
	PPU.ClipWindow1Enable[n + 1] = !!(byte & 0x20);
	PPU.ClipWindow2Enable[n]     = !!(byte & 0x08);
	PPU.ClipWindow2Enable[n + 1] = !!(byte & 0x80);
	PPU.ClipWindow1Inside[n]     = !(byte & 0x01);
	PPU.ClipWindow1Inside[n + 1] = !(byte & 0x10);
	PPU.ClipWindow2Inside[n]     = !(byte & 0x04);
	PPU.ClipWindow2Inside[n + 1] = !(byte & 0x40);
}

static inline uint16 byte_reg_addr (int reg)
{
	return (reg == 3) ? 0x2106 : (0x2123 + reg);
}

// Re-render one line's [x0,x1) span through the normal compositor, using the
// line's own HDMA-written window positions and backdrop color rather than the
// frame's last values. The caller swaps in whatever other state the span
// should render with. Clobbers IPPU.PreviousLine/CurrentLine.
static void rerender_line_span (int line, int x0, int x1)
{
	raster_span_l[0] = (uint16) x0;
	raster_span_r[0] = (uint16) x1;
	raster_span_count = 1;

	const uint8	savedWin[4] =
	{
		Memory.FillRAM[0x2126], Memory.FillRAM[0x2127],
		Memory.FillRAM[0x2128], Memory.FillRAM[0x2129],
	};
	PPU.Window1Left  = line_windows[line][0];
	PPU.Window1Right = line_windows[line][1];
	PPU.Window2Left  = line_windows[line][2];
	PPU.Window2Right = line_windows[line][3];

	const uint16	savedBackdrop = PPU.CGDATA[0];
	const uint16	savedScreen0  = IPPU.ScreenColors[0];
	const uint8	savedR0 = IPPU.Red[0], savedG0 = IPPU.Green[0], savedB0 = IPPU.Blue[0];
	{
		const uint16	c = line_backdrop[line];
		PPU.CGDATA[0] = c;
		IPPU.Red[0]   = IPPU.XB[c & 0x1f];
		IPPU.Green[0] = IPPU.XB[(c >> 5) & 0x1f];
		IPPU.Blue[0]  = IPPU.XB[(c >> 10) & 0x1f];
		IPPU.ScreenColors[0] = (uint16) BUILD_PIXEL(IPPU.Red[0], IPPU.Green[0], IPPU.Blue[0]);
	}

	// depth values from the first pass would reject the re-render
	uint32	zrow = line * GFX.PPL + ((GFX.DoInterlace && S9xInterlaceField()) ? GFX.RealPPL : 0);
	memset(GFX.ZBuffer + zrow, 0, IPPU.RenderedScreenWidth);
	memset(GFX.SubZBuffer + zrow, 0, IPPU.RenderedScreenWidth);
	const int xscale = IPPU.DoubleWidthPixels ? 2 : 1;
	S9xRemasterClearSpan(zrow + x0 * xscale, (x1 - x0) * xscale);

	IPPU.PreviousLine = line;
	IPPU.CurrentLine  = line + 1;
	PPU.RecomputeClipWindows = TRUE;
	S9xUpdateScreen();
	raster_span_count = 0;

	PPU.Window1Left  = savedWin[0];
	PPU.Window1Right = savedWin[1];
	PPU.Window2Left  = savedWin[2];
	PPU.Window2Right = savedWin[3];
	PPU.CGDATA[0]        = savedBackdrop;
	IPPU.ScreenColors[0] = savedScreen0;
	IPPU.Red[0]   = savedR0;
	IPPU.Green[0] = savedG0;
	IPPU.Blue[0]  = savedB0;
}

static void S9xApplyMidLineBrightness (void)
{
	if (!bright_event_count)
		return;

	const uint32	savedPrev = IPPU.PreviousLine;
	const uint32	savedCur  = IPPU.CurrentLine;
	const int	xscale = IPPU.DoubleWidthPixels ? 2 : 1;

	for (int i = 0; i < bright_event_count; )
	{
		const int	line = bright_events[i].line;
		int	end = i;
		while (end < bright_event_count && bright_events[end].line == line)
			end++;

		if (line >= (int) PPU.ScreenHeight)
			{ i = end; continue; }

		// the brightness at line start rules outside the raced window
		const uint8	base = bright_events[i].oldB;

		// If the line latch caught a mid-window value, the whole line was
		// rendered with it. Re-render at the base brightness rather than
		// scaling pixels back up - the round trip through the brightness
		// LUT leaves a visible band across the line otherwise.
		if (line_brightness[line] != base)
		{
			const uint8	savedBright = PPU.Brightness;
			PPU.Brightness = base;
			S9xFixColourBrightness();
			S9xBuildDirectColourMaps();
			rerender_line_span(line, 0, 256);
			PPU.Brightness = savedBright;
			S9xFixColourBrightness();
			S9xBuildDirectColourMaps();
		}

		// darken each span whose true brightness differs from the base
		for (int j = i; j < end; j++)
		{
			const int	trueB = bright_events[j].newB;
			const int	x0 = bright_events[j].x;
			const int	x1 = (j + 1 < end) ? bright_events[j + 1].x : 256;
			if (trueB == base || x1 <= x0)
				continue;

			const int	num = trueB + 1;
			const int	den = base + 1;

			uint16	*p = GFX.Screen + line * GFX.PPL;
			if (GFX.DoInterlace && S9xInterlaceField())
				p += GFX.RealPPL;

			for (int x = x0 * xscale; x < x1 * xscale; x++)
			{
				uint32	r, g, b;
				DECOMPOSE_PIXEL(p[x], r, g, b);
				r = r * num / den; if (r > 31) r = 31;
				g = g * num / den; if (g > 31) g = 31;
				b = b * num / den; if (b > 31) b = 31;
				p[x] = BUILD_PIXEL(r, g, b);
			}
		}

		i = end;
	}

	IPPU.PreviousLine = savedPrev;
	IPPU.CurrentLine  = savedCur;
}

// Intersect every layer's clip segments with the allowed re-render spans.
static void RestrictClipWindows (void)
{
	for (int s = 0; s <= 1; s++)
	{
		for (int l = 0; l < 6; l++)
		{
			struct ClipData	*c = &IPPU.Clip[s][l];
			if (!c->Count)
				continue;

			uint16	L[6], R[6];
			uint8	M[6];
			int		n = 0;

			for (int sp = 0; sp < raster_span_count; sp++)
			{
				for (int k = 0; k < c->Count && n < 6; k++)
				{
					uint16	a = c->Left[k]  > raster_span_l[sp] ? c->Left[k]  : raster_span_l[sp];
					uint16	b = c->Right[k] < raster_span_r[sp] ? c->Right[k] : raster_span_r[sp];
					if (a < b)
					{
						L[n] = a;
						R[n] = b;
						M[n] = c->DrawMode[k];
						n++;
					}
				}
			}

			c->Count = (uint8) n;
			for (int k = 0; k < n; k++)
			{
				c->Left[k] = L[k];
				c->Right[k] = R[k];
				c->DrawMode[k] = M[k];
			}
		}
	}
}

static void S9xApplyMidLineRaster (void)
{
	if (!raster_event_count)
		return;

	const uint32	savedPrev = IPPU.PreviousLine;
	const uint32	savedCur  = IPPU.CurrentLine;

	for (int i = 0; i < raster_event_count; )
	{
		const int	line = raster_events[i].line;
		int	end = i;
		while (end < raster_event_count && raster_events[end].line == line)
			end++;

		for (int cls = 0; line < (int) PPU.ScreenHeight && cls < 2; cls++)
		{
			uint16	firstOld[8], firstNew[8], lastNew[8], savedOfs[8];
			uint8	firstXPerReg[8], lastXPerReg[8];
			bool	touched[8] = { false };
			int		maxFirstX = 0, minFirstX = 256;
			bool	any = false;

			for (int j = i; j < end; j++)
			{
				if (raster_events[j].cls != cls)
					continue;
				const int	r = raster_events[j].reg;
				if (!touched[r])
				{
					touched[r] = true;
					firstOld[r] = raster_events[j].oldV;
					firstNew[r] = raster_events[j].newV;
					firstXPerReg[r] = raster_events[j].x;
					if (raster_events[j].x > maxFirstX)
						maxFirstX = raster_events[j].x;
					if (raster_events[j].x < minFirstX)
						minFirstX = raster_events[j].x;
				}
				lastNew[r] = raster_events[j].newV;
				lastXPerReg[r] = raster_events[j].x;
				any = true;
			}
			if (!any)
				continue;

			// True timeline: the raster state is fully in effect once its
			// last register is set and stops when the first one reverts,
			// each taking effect ~2 dots after the write. Scroll restores
			// act through the BG fetch pipeline: HOFS gets a one-tile
			// margin, and a VOFS-only raster keeps the line latch on the
			// right - the game restores within a tile of its last glyph and
			// IRQ jitter would otherwise expose the raw tilemap there.
			int	minLastX = 256;
			for (int r = 0; r < 8; r++)
				if (touched[r] && (cls == 0 || !(r & 1)) && lastXPerReg[r] < minLastX)
					minLastX = lastXPerReg[r];
			// Windows switch as a set (both regs written before the effect
			// shows); scroll offsets each take effect at their own write;
			// mosaic starts at its next block-grid boundary, which keeps the
			// grow-in's box border clear of the 14x14 blocks like hardware.
			int	leftEnd = minFirstX + 2;
			if (cls == 0)
			{
				for (int r = 0; r < 3; r++)
					if (touched[r] && firstXPerReg[r] + 2 > leftEnd)
						leftEnd = firstXPerReg[r] + 2;
				if (touched[3])
				{
					// a mid-line mosaic enable takes roughly a max-size block
					// to engage; A.S.P. times the grow-in's write so that
					// latency spares the box border (block size animates, so
					// grid rounding alone lands mid-border on small blocks)
					const int	onset = firstXPerReg[3] + 14;
					if (onset > leftEnd)
						leftEnd = onset;
				}
			}
			int	rightStart = (minLastX >= 256) ? 256 : minLastX + (cls ? 8 : 2);
			if (rightStart < leftEnd)
				rightStart = leftEnd;

			for (int side = 0; side < 2; side++)
			{
				raster_span_count = 0;
				if (side == 0 && maxFirstX > 1 && leftEnd < 256)
					{ raster_span_l[0] = 0; raster_span_r[0] = leftEnd; raster_span_count = 1; }
				if (side == 1 && rightStart < 255)
					{ raster_span_l[0] = rightStart; raster_span_r[0] = 256; raster_span_count = 1; }
				if (!raster_span_count)
					continue;

				const uint16	*vals = side ? lastNew : firstOld;
				for (int r = 0; r < 8; r++)
				{
					if (!touched[r])
						continue;
					if (cls == 0)
						apply_byte_reg(r, (uint8) vals[r]);
					else if (r & 1)
					{
						savedOfs[r] = LineData[line].BG[r >> 1].VOffset;
						LineData[line].BG[r >> 1].VOffset = vals[r] + 1;
					}
					else
					{
						savedOfs[r] = LineData[line].BG[r >> 1].HOffset;
						LineData[line].BG[r >> 1].HOffset = vals[r];
					}
				}

				rerender_line_span(line, raster_span_l[0], raster_span_r[0]);

				for (int r = 0; r < 8; r++)
				{
					if (!touched[r])
						continue;
					if (cls == 0)
						apply_byte_reg(r, Memory.FillRAM[byte_reg_addr(r)]);
					else if (r & 1)
						LineData[line].BG[r >> 1].VOffset = savedOfs[r];
					else
						LineData[line].BG[r >> 1].HOffset = savedOfs[r];
				}
			}
			PPU.RecomputeClipWindows = TRUE;
		}

		i = end;
	}

	IPPU.PreviousLine = savedPrev;
	IPPU.CurrentLine  = savedCur;
}

// Producer RAM can advance to the NEXT game's camera/OAM during visible lines.
// Pin actor observations at the same boundary as the PPU frame they describe.
static RemasterDungeonFloorContext remasterFrameActors;
static std::array<int,2> remasterWorldHintX, remasterWorldHintY;
static uint16 remasterWorldIdentity = 0xffff;
static void S9xRemasterSnapshotFrameActors()
{
	auto &c=remasterFrameActors;
	c.actorScrollX=Memory.RAM[0xe2] | Memory.RAM[0xe3]<<8;
	c.actorScrollY=Memory.RAM[0xe8] | Memory.RAM[0xe9]<<8;
	for(int k=0;k<16;k++) {
		auto &a=c.obstacleActors[k];
		a.x=Memory.RAM[0xd10+k] | Memory.RAM[0xd30+k]<<8;
		a.y=Memory.RAM[0xd00+k] | Memory.RAM[0xd20+k]<<8;
		a.type=Memory.RAM[0xe20+k];a.state=Memory.RAM[0xdd0+k];
		a.z=Memory.RAM[0xf70+k];a.plane=Memory.RAM[0xf20+k];
		a.xSubpixel=Memory.RAM[0xd70+k];a.xVelocity=Memory.RAM[0xd50+k];
		a.yVelocity=Memory.RAM[0xd40+k];a.hasMotion=true;
		auto &t=c.terrainActors[k];t={};
		if(a.type==0xec)t={a.x,a.y,a.state,Memory.RAM[0xdb0+k],a.z,static_cast<uint8_t>(a.plane&1)};
	}
	for(int k=0;k<128;k++) {
		// DMA has latched these entries; the game may already have cleared its
		// staging buffer to y=240. Only the PPU entries describe this frame.
		const auto &o=PPU.OBJ[k];
		const uint8_t flags=((o.Name>>8)&1)|(o.Palette<<1)|(o.Priority<<4)|(o.HFlip?64:0)|(o.VFlip?128:0);
		c.terrainOam[k]={static_cast<uint16_t>(o.HPos&511),static_cast<uint8_t>(o.VPos),static_cast<uint8_t>(o.Name),flags,static_cast<uint8_t>(o.Size?2:0)};
	}
}

void S9xStartScreenRefresh (void)
{
#if S9X_REMASTER_PROFILING
	if (const char *notice = RemasterLiveTrace::takeNotice()) S9xSetInfoString(notice);
#endif
	RemasterLiveTrace::beginRefresh(IPPU.TotalEmulatedFrames, IPPU.RenderThisFrame);
	if (S9xRemasterPerformanceMetricsEnabled())
	{
		RemasterState &state = S9xRemasterState();
		std::lock_guard<std::mutex> lock(state.performanceMetricsMutex);
		const auto now = std::chrono::steady_clock::now();
		if (state.performanceLastFrameStarted.time_since_epoch().count())
			state.performanceMetrics.emulationFramePeriodMs =
				std::chrono::duration<double, std::milli>(now - state.performanceLastFrameStarted).count();
		state.performanceLastFrameStarted = now;
		state.performanceFrameStarted = now;
	}
	if (GFX.DoInterlace)
		GFX.DoInterlace--;

	if (IPPU.RenderThisFrame)
	{
		if (!GFX.DoInterlace || !S9xInterlaceField())
		{
			if (!S9xInitUpdate())
			{
				IPPU.RenderThisFrame = FALSE;
				return;
			}

			S9xGraphicsScreenResize();

			IPPU.RenderedFramesCount++;
		}

		PPU.MosaicStart = 0;
		PPU.RecomputeClipWindows = TRUE;
		IPPU.PreviousLine = IPPU.CurrentLine = 0;
		bright_event_count = 0;
		raster_event_count = 0;

		memset(GFX.ZBuffer, 0, GFX.ScreenSize);
		memset(GFX.SubZBuffer, 0, GFX.ScreenSize);
		S9xRemasterSnapshotFrameActors();
		remasterWorldIdentity=Memory.RAM[0x1b] ? 0xffff : ((Memory.RAM[0x8a]&0x40)?321:320);
		for(unsigned bg=0;bg<2;++bg) {
			remasterWorldHintX[bg]=Memory.RAM[0xe0+bg*2]|Memory.RAM[0xe1+bg*2]<<8;
			remasterWorldHintY[bg]=(Memory.RAM[0xe6+bg*2]|Memory.RAM[0xe7+bg*2]<<8)+1;
		}
		S9xRemasterBeginFrame(GFX.ScreenSize, GFX.RealPPL,
			IPPU.RenderedScreenWidth, IPPU.RenderedScreenHeight,
			Memory.RAM[0x458] && Memory.RAM[0x1b] && S9xRemasterHeldLampDungeonContext(
				Memory.RAM[0x10], Memory.RAM[0x11], Memory.RAM[0x10c]));
		remasterWallOrderFormat=S9xRemasterFramePacketActive() && Memory.RAM[0x1b] &&
			S9xRemasterDungeonRoomRasterPhase(Memory.RAM[0x10],Memory.RAM[0x11],Memory.RAM[0xb0],Memory.RAM[0x10c],Memory.RAM[0xef]);
		if(remasterWallOrderFormat)remasterWallOrderRegisters=RemasterRoomRegisters();
		remasterWallSplitMain=-1;
		if(remasterWallOrderFormat) {
			remasterWallOrderScreens=RemasterRoomCompositionRegisters();
			const auto main=remasterWallOrderScreens[0]&~Settings.BG_Forced&3;
			const auto sub=remasterWallOrderScreens[1]&~Settings.BG_Forced&3;
			if((main==1 || main==2) && sub==(3^main) && RemasterStockUsesSubscreen(remasterWallOrderScreens))
				remasterWallSplitMain=main==1?0:1;
		}
		remasterRoomStart.reset();
		if(S9xRemasterState().requestedContextRoom.load() || S9xRemasterState().activeRoomHeightReport.complete) {
			remasterRoomStart=std::make_unique<RemasterContextRoomCapture>();
			std::copy_n(Memory.RAM+0x2000,16384,remasterRoomStart->maps.begin());
			std::copy_n(Memory.VRAM,65536,remasterRoomStart->graphics.begin());
			remasterRoomRegisters=RemasterRoomRegisters();
			remasterRoomCompositionRegisters=RemasterRoomCompositionRegisters();
			remasterRoomState={Memory.RAM[0x10],Memory.RAM[0x11],Memory.RAM[0xb0],Memory.RAM[0xef],Memory.RAM[0xa0],Memory.RAM[0xa1]};
		}
	}

	if (++IPPU.FrameCount == (uint32)Memory.ROMFramesPerSecond)
	{
		IPPU.DisplayedRenderedFrameCount = IPPU.RenderedFramesCount;
		IPPU.RenderedFramesCount = 0;
		IPPU.FrameCount = 0;
	}

	if (GFX.InfoStringTimeout > 0 && --GFX.InfoStringTimeout == 0)
		GFX.InfoString.clear();

	IPPU.TotalEmulatedFrames++;
}

void S9xEndScreenRefresh (void)
{
	if (IPPU.RenderThisFrame)
	{
		FLUSH_REDRAW();

		S9xApplyMidLineRaster();
		S9xApplyMidLineBrightness();

		if (GFX.DoInterlace && S9xInterlaceField() == 0)
		{
			S9xControlEOF();
			S9xContinueUpdate(IPPU.RenderedScreenWidth, IPPU.RenderedScreenHeight);
		}
		else
		{
			static const unsigned char alttpUsSha256[32] = {
				0x66, 0x87, 0x1d, 0x66, 0xbe, 0x19, 0xad, 0x2c,
				0x34, 0xc9, 0x27, 0xd6, 0xb1, 0x4c, 0xd8, 0xeb,
				0x6f, 0xc3, 0x18, 0x19, 0x65, 0xb6, 0xe5, 0x17,
				0xcb, 0x36, 0x1f, 0x73, 0x16, 0x00, 0x9c, 0xfb
			};
			RemasterDungeonFloorContext dungeonFloor;
			RemasterDungeonDepartureInventory departureInventory;
			const RemasterDungeonDepartureInventory *departureSource=nullptr;
			static std::unique_ptr<std::array<uint8_t,8192>> completedTransitionAttributes;
			static uint16_t completedTransitionRoom=0xffff;
			static uint64_t completedTransitionSession=0;
			dungeonFloor.verifiedAlttpRom =
				std::memcmp(Memory.ROMSHA256, alttpUsSha256, sizeof(alttpUsSha256)) == 0;
#ifdef S9X_REMASTER_DUNGEON_RESEARCH
			// Research builds alone expose the CPU-store observer. Environment is
			// sampled once, never on a store; ordinary builds have no store hook.
			static const bool researchRequested=[] {const char *v=std::getenv("S9X_REMASTER_DUNGEON_RESEARCH");return v && std::strcmp(v,"1")==0;}();
			S9xRemasterSetDungeonResearchEnabled(researchRequested);
			if(S9xRemasterDungeonResearchEnabled())S9xRemasterDungeonWrites().enable(dungeonFloor.verifiedAlttpRom);
#endif
			if (dungeonFloor.verifiedAlttpRom)
			{
				dungeonFloor.indoors = Memory.RAM[0x1b] != 0;
				dungeonFloor.layoutEvidence = S9xRemasterExtractDungeonLayoutEvidence(
					Memory.RAM, 0x20000, dungeonFloor.verifiedAlttpRom, dungeonFloor.indoors);
				dungeonFloor.collisionMode = Memory.RAM[0x46c];
				dungeonFloor.linkFacing = Memory.RAM[0x2f];
				dungeonFloor.linkPlane = Memory.RAM[0xee] & 1;
				dungeonFloor.straightStairPlane = Memory.RAM[0x48a];
				dungeonFloor.romIdentity = UINT64_C(0x66871d66be19ad2c);
				// USA WRAM: z=-1 is ordinary grounded, auxiliary/player states0.
				dungeonFloor.groundedEvidence = Memory.RAM[0x24] == 0xff && Memory.RAM[0x25] == 0xff &&
					Memory.RAM[0x4d] == 0 && Memory.RAM[0x5d] == 0;
				dungeonFloor.linkY = Memory.RAM[0x20] | (Memory.RAM[0x21] << 8);
				dungeonFloor.linkX = Memory.RAM[0x22] | (Memory.RAM[0x23] << 8);
				dungeonFloor.roomIndex = Memory.RAM[0xa0] | (Memory.RAM[0xa1] << 8);
				const bool shutterHandler=S9xRemasterDungeonShutterHandler(Memory.RAM[0x10],Memory.RAM[0x11],
					Memory.RAM[0xb0],Memory.RAM[0x10c],Memory.RAM[0xef]);
				dungeonFloor.replacementEvidence=S9xRemasterExtractDungeonReplacementEvidence(
					Memory.RAM,0x20000,Memory.ROM,Memory.CalculatedSize,
					dungeonFloor.verifiedAlttpRom && dungeonFloor.indoors && Memory.RAM[0x10]==7 &&
					(Memory.RAM[0x11]==0 || shutterHandler || S9xRemasterDungeonInRoomStair(Memory.RAM[0x10],Memory.RAM[0x11],Memory.RAM[0xb0])) &&
					std::any_of(S9xRemasterState().activeProfile.obstacleGroups.begin(),S9xRemasterState().activeProfile.obstacleGroups.end(),
						[](const auto &g){return g.movable && !g.spriteAssembly;}),dungeonFloor.roomIndex);
				dungeonFloor.previousRoomIndex = Memory.RAM[0xa2] | (Memory.RAM[0xa3] << 8);
				dungeonFloor.submodule = Memory.RAM[0x11];
				dungeonFloor.module = Memory.RAM[0x10];
				dungeonFloor.savedModule = Memory.RAM[0x10c];
				dungeonFloor.constructionPhase = Memory.RAM[0xb0];
				dungeonFloor.attributeConstructionState = Memory.RAM[0x200];
				dungeonFloor.scrollDirection = Memory.RAM[0x418];
				dungeonFloor.destinationOriginX = Memory.RAM[0x62c] | Memory.RAM[0x62d]<<8;
				dungeonFloor.destinationOriginY = Memory.RAM[0x62e] | Memory.RAM[0x62f]<<8;
				dungeonFloor.hasDestinationOrigin = dungeonFloor.module==7 && S9xRemasterDungeonRoomScroll(dungeonFloor.submodule) &&
					dungeonFloor.constructionPhase>=S9xRemasterDungeonRoomLoadedPhase(dungeonFloor.submodule);
				dungeonFloor.roomTransitionFlags = Memory.RAM[0xef];
				dungeonFloor.backgroundScrollX = PPU.BG[1].HOffset;
				// DrawBackground samples LineData.VOffset, which includes the SNES
				// one-scanline bias. Placement lookup must use that same origin.
				dungeonFloor.backgroundScrollY = PPU.BG[1].VOffset + 1;
				dungeonFloor.collisionAttributes = Memory.RAM + 0x12000;
				dungeonFloor.constructedMaps = Memory.RAM + 0x2000;
				dungeonFloor.graphics = Memory.VRAM;
				dungeonFloor.emitterPalette = PPU.CGDATA;
				dungeonFloor.dungeonTemplateData = Memory.ROM + 0x1b52;
				if(S9xRemasterDungeonResearchEnabled())dungeonFloor.producerWrites = &S9xRemasterDungeonWrites();
				dungeonFloor.hasTerrainActors = true;
				dungeonFloor.linkZ = static_cast<int16_t>(Memory.RAM[0x24] | Memory.RAM[0x25]<<8);
				dungeonFloor.hasObstacleActors = true;
				dungeonFloor.actorScrollX=remasterFrameActors.actorScrollX;
				dungeonFloor.actorScrollY=remasterFrameActors.actorScrollY;
				dungeonFloor.obstacleActors=remasterFrameActors.obstacleActors;
				dungeonFloor.terrainActors=remasterFrameActors.terrainActors;
				for(int k=0;k<128;k++) {
					dungeonFloor.terrainOam[k]=remasterFrameActors.terrainOam[k];
					// Reject a slot changed since the frame-start observation, rather
					// than accepting same artwork from a different PPU producer.
					const auto &draw=dungeonFloor.terrainOam[k];
					if((PPU.OBJ[k].HPos&511)!=draw.x ||
						uint8_t(PPU.OBJ[k].VPos)!=draw.y || PPU.OBJ[k].Name!=(draw.name|(draw.flags&1)<<8) ||
						PPU.OBJ[k].HFlip!=bool(draw.flags&0x40) || PPU.OBJ[k].VFlip!=bool(draw.flags&0x80) ||
						PPU.OBJ[k].Palette!=((draw.flags>>1)&7) || !PPU.OBJ[k].Size ||
						(!dungeonFloor.indoors && PPU.OBJ[k].Priority!=((draw.flags>>4)&3)))
						dungeonFloor.terrainOam[k].size=0;
				}
				dungeonFloor.graphicsBase = PPU.BG[1].NameBase << 1;
				dungeonFloor.bg1GraphicsBase = PPU.BG[0].NameBase << 1;
				for (int layer = 0; layer < 2; layer++)
				{
					dungeonFloor.ppuMapBase[layer] = PPU.BG[layer].SCBase;
					dungeonFloor.ppuMapSize[layer] = PPU.BG[layer].SCSize;
				}
				// Decode the completed handler overrides, not cumulative endpoints:
				// e.g. $49c=2, $49e=0 is one south plane-changing stair,
				// not an empty table. Wet ladders without this signature stay unknown.
				const bool preparingRoom=dungeonFloor.indoors && dungeonFloor.module==7 && S9xRemasterDungeonRoomScroll(dungeonFloor.submodule);
				const int loadedPhase=S9xRemasterDungeonRoomLoadedPhase(dungeonFloor.submodule);
				if(!preparingRoom || dungeonFloor.constructionPhase<loadedPhase ||
					completedTransitionRoom!=dungeonFloor.roomIndex || completedTransitionSession!=S9xRemasterState().dungeonSession) {
					completedTransitionAttributes.reset();completedTransitionRoom=0xffff;
				}
				if(preparingRoom &&
					dungeonFloor.constructionPhase>=loadedPhase && dungeonFloor.constructionPhase<=(dungeonFloor.submodule==2?15:18) &&
					dungeonFloor.attributeConstructionState!=5) {
					// The real builder consumes torch/chest counters. Complete once,
					// before those destructive scratch updates; never rerun on them.
					if(!completedTransitionAttributes) {
						auto candidate=std::make_unique<std::array<uint8_t,8192>>();
						if(S9xRemasterCompleteDungeonAttributes(Memory.RAM,*candidate)) {
							completedTransitionAttributes=std::move(candidate);
							completedTransitionRoom=dungeonFloor.roomIndex;
							completedTransitionSession=S9xRemasterState().dungeonSession;
						}
					}
					if(completedTransitionAttributes) {
						dungeonFloor.collisionAttributes=completedTransitionAttributes->data();
						dungeonFloor.hasCompletedTransitionAttributes=true;
					}
				}
					const bool completedDestination=preparingRoom && dungeonFloor.constructionPhase>=loadedPhase &&
					(dungeonFloor.hasCompletedTransitionAttributes || dungeonFloor.attributeConstructionState==5);
				// Both the physical solve and cardinal report need the completed
				// door inventory (including closed slots), not the last traversal.
				dungeonFloor.ingress=S9xRemasterExtractDungeonIngress(Memory.RAM,0x20000,dungeonFloor.roomIndex,completedDestination || shutterHandler);
				S9xRemasterDungeonStairsFromAttributes(dungeonFloor);
				const auto &transition=S9xRemasterState().transitionSupport;
				if(dungeonFloor.indoors && dungeonFloor.module==7 && dungeonFloor.submodule==2 &&
					dungeonFloor.constructionPhase<loadedPhase && transition.valid && !transition.pending) {
					// A0 may already name the next room, but phase 01 has not
					// run LoadNextRoom. Read the actual current source inventory;
					// do not hand these source values to the destination solver.
					departureInventory.ingress=S9xRemasterExtractDungeonIngress(Memory.RAM,0x20000,dungeonFloor.roomIndex,true);
					departureInventory.replacements=S9xRemasterExtractDungeonReplacementEvidence(
						Memory.RAM,0x20000,Memory.ROM,Memory.CalculatedSize,
						std::any_of(S9xRemasterState().activeProfile.obstacleGroups.begin(),S9xRemasterState().activeProfile.obstacleGroups.end(),
							[](const auto &g){return g.movable && !g.spriteAssembly;}),transition.room);
					departureSource=&departureInventory;
				}
			}
			RemasterHeldLampState heldLamp;
			heldLamp.verifiedRom = dungeonFloor.verifiedAlttpRom && dungeonFloor.indoors &&
				S9xRemasterHeldLampDungeonContext(dungeonFloor.module, dungeonFloor.submodule, dungeonFloor.savedModule);
			if (heldLamp.verifiedRom)
			{
				heldLamp.darkWithLantern = Memory.RAM[0x458] != 0;
				heldLamp.submodule = dungeonFloor.submodule;
				heldLamp.facing = dungeonFloor.linkFacing;
				heldLamp.linkScreenX = static_cast<int16_t>(dungeonFloor.linkX - dungeonFloor.backgroundScrollX);
				heldLamp.linkScreenY = static_cast<int16_t>(dungeonFloor.linkY - dungeonFloor.backgroundScrollY);
			}
			RemasterAreaContext area;
			if (dungeonFloor.verifiedAlttpRom)
			{
				if (dungeonFloor.indoors && dungeonFloor.roomIndex < 320)
				{
					area.id = dungeonFloor.roomIndex;
					// US ROM room header pointers at $04:F502 (LoROM).
					const size_t pointer = 0x27502 + size_t(area.id) * 2;
					const uint16_t address = Memory.ROM[pointer] | Memory.ROM[pointer + 1] << 8;
					const size_t header = address == 0xffef ? 0x16dc5 : 0x20000 + (address & 0x7fff);
					area.romDark = (Memory.ROM[header] & 1) != 0;
				}
				else if (!dungeonFloor.indoors)
					area.id = (Memory.RAM[0x8a] & 0x40) ? 321 : 320;
			}
			// Request-only runtime input evidence, pinned with the first animation
			// frame. No ROM base-map substitution and no live height activation.
			std::unique_ptr<RemasterOverworldCapture> overworldCapture;
			const auto &captureState=S9xRemasterState();
			if(dungeonFloor.verifiedAlttpRom && !dungeonFloor.indoors &&
				((captureState.frameCaptureActive && !captureState.animationCapture.frameCount) || RemasterRecording::Global().Accepting()))
			{
				overworldCapture=std::make_unique<RemasterOverworldCapture>();
				auto &e=*overworldCapture;
				e.Add("wram",Memory.RAM,0x20000);
				e.Add("vram",Memory.VRAM,0x10000);
				e.Add("fillram_register_mirror",Memory.FillRAM,0x8000);
				e.Add("rom_map16_definitions",Memory.ROM+0x78000,3752*8);
				e.Add("rom_map8_attributes",Memory.ROM+0x71459,512);
				e.Add("ppu_oam",PPU.OAMData,544);
				std::vector<uint8_t> palette,lines;
				auto u16=[](std::vector<uint8_t> &v,unsigned n){v.push_back(n&255);v.push_back((n>>8)&255);};
				for(unsigned i=0;i<256;i++)u16(palette,PPU.CGDATA[i]);
				e.Add("ppu_cgram_u16",palette.data(),palette.size());
				const unsigned lineCount=std::min<unsigned>(IPPU.RenderedScreenHeight,240);
				for(unsigned y=0;y<lineCount;y++)for(unsigned bg=0;bg<4;bg++) {
					u16(lines,LineData[y].BG[bg].HOffset);u16(lines,LineData[y].BG[bg].VOffset);
				}
				e.Add("renderer_line_scroll_hv_u16",lines.data(),lines.size());
				std::string profileText;std::vector<RemasterProfileDiagnostic> diagnostics;
				// Recorder owns/deduplicates its profile separately; do not serialize
				// the complete authored atlas on the producer every recorded frame.
				const bool profilePinned=(!RemasterRecording::Global().Accepting() ||
					(captureState.frameCaptureActive && !captureState.animationCapture.frameCount)) &&
					S9xRemasterSerializeProfile(captureState.activeProfile,profileText,diagnostics);
				if(profilePinned)e.Add("profile_toml",reinterpret_cast<const uint8_t *>(profileText.data()),profileText.size());
				std::ostringstream m;
				m << "\"rom_sha256\":\"66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb\","
				  << "\"emulated_frame\":"<<IPPU.TotalEmulatedFrames<<",\"width\":"<<IPPU.RenderedScreenWidth
				  << ",\"height\":"<<IPPU.RenderedScreenHeight<<",\"profile_pinned\":"<<(profilePinned?"true":"false")<<','
				  << S9xRemasterOverworldWramMetadata(Memory.RAM)
				  << ",\"ppu\":{\"mode\":"<<unsigned(PPU.BGMode)<<",\"bg3_priority\":"<<unsigned(PPU.BG3Priority)
				  << ",\"forced_blank\":"<<unsigned(PPU.ForcedBlanking)<<",\"brightness\":"<<unsigned(PPU.Brightness)
				  << ",\"mosaic\":"<<unsigned(PPU.Mosaic)<<",\"screen_height\":"<<PPU.ScreenHeight
				  << ",\"obj_name_base_bytes\":"<<PPU.OBJNameBase<<",\"obj_name_select_bytes\":"<<PPU.OBJNameSelect
				  << ",\"obj_size_select\":"<<unsigned(PPU.OBJSizeSelect)<<",\"bg\":[";
				for(unsigned bg=0;bg<4;bg++) {
					if(bg)m<<',';const auto &b=PPU.BG[bg];
					m << "{\"index\":"<<bg<<",\"map_base_words\":"<<b.SCBase<<",\"map_size\":"<<b.SCSize
					  << ",\"name_base_words\":"<<b.NameBase<<",\"tile_size\":"<<unsigned(b.BGSize)
					  << ",\"h_offset\":"<<b.HOffset<<",\"v_offset\":"<<b.VOffset<<",\"mosaic\":"<<unsigned(PPU.BGMosaic[bg])<<'}';
				}
				m << "]},\"line_scroll\":{\"lines\":"<<lineCount<<",\"stride\":16,\"bg_order\":[0,1,2,3],"
				  << "\"v_includes_renderer_plus_one\":true},"
				  << "\"limitations\":[\"end-of-frame VRAM/registers; not a raster-write history\","
				  << "\"FillRAM is a register mirror, not authoritative write-only PPU latch state\","
				  << "\"Map16 buffers may be partially updated during transitions; no settled-state claim\","
				  << "\"historical writer ownership and legal movement are not captured by this snapshot\"]";
				e.metadata=m.str();
			}
			std::array<int,4> contextScrollX = {}, contextScrollY = {};
			std::array<std::array<int,4>,240> worldLineX = {}, worldLineY = {};
			for (unsigned bg=0;bg<4;bg++) {
				contextScrollX[bg]=PPU.BG[bg].HOffset;
				contextScrollY[bg]=PPU.BG[bg].VOffset+1;
			}
			// WRAM retains world coordinates, but can be ahead of the displayed
			// camera. Unwrap the actual rendered scroll rather than using the
			// next gameplay position to select location-specific tile geometry.
			if (dungeonFloor.verifiedAlttpRom && !dungeonFloor.indoors) {
				for (unsigned bg=0;bg<2;bg++) {
					const int worldX=remasterWorldHintX[bg], worldY=remasterWorldHintY[bg];
					contextScrollX[bg]=S9xRemasterUnwrapRenderedScroll(worldX,LineData[0].BG[bg].HOffset);
					contextScrollY[bg]=S9xRemasterUnwrapRenderedScroll(worldY,LineData[0].BG[bg].VOffset);
					for (unsigned y=0;y<IPPU.RenderedScreenHeight && y<240;++y) {
						worldLineX[y][bg]=S9xRemasterUnwrapRenderedScroll(worldX,LineData[y].BG[bg].HOffset);
						worldLineY[y][bg]=S9xRemasterUnwrapRenderedScroll(worldY,LineData[y].BG[bg].VOffset);
					}
				}
			}
			S9xRemasterState().contextRoomFormatSupported = remasterRoomStart &&
				remasterRoomRegisters==RemasterRoomRegisters() && PPU.BGMode==1 && !IPPU.PseudoHires && !IPPU.Interlace &&
				remasterRoomState==std::array<uint8_t,6>{Memory.RAM[0x10],Memory.RAM[0x11],Memory.RAM[0xb0],Memory.RAM[0xef],Memory.RAM[0xa0],Memory.RAM[0xa1]} &&
				raster_event_count==0 &&
				!PPU.BG[0].BGSize && !PPU.BG[1].BGSize && PPU.BG[0].SCSize==3 && PPU.BG[1].SCSize==3 &&
				std::memcmp(remasterRoomStart->maps.data(),Memory.RAM+0x2000,16384)==0 &&
				std::memcmp(remasterRoomStart->graphics.data(),Memory.VRAM,65536)==0;
			if(S9xRemasterState().contextRoomFormatSupported) {
				for(unsigned y=1;y<IPPU.RenderedScreenHeight && y<240;++y)for(unsigned bg=0;bg<2;++bg)
					if(LineData[y].BG[bg].HOffset!=LineData[0].BG[bg].HOffset || LineData[y].BG[bg].VOffset!=LineData[0].BG[bg].VOffset)
						S9xRemasterState().contextRoomFormatSupported=false;
				for(unsigned bg=0;bg<2;++bg)for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x) {
					const unsigned source=(bg?0:8192)+(y*64+x)*2;
					const uint16_t dest=uint16_t((PPU.BG[bg].SCBase<<1)+((y/32)*2+x/32)*2048+((y%32)*32+x%32)*2);
					if(Memory.RAM[0x2000+source]!=Memory.VRAM[dest] || Memory.RAM[0x2001+source]!=Memory.VRAM[uint16_t(dest+1)])
						S9xRemasterState().contextRoomFormatSupported=false;
				}
			}
			// Only ordinary Mode1 BG2 has the proven USA world transform. A
			// changed world during rasterization must not reuse the start hint.
			const bool worldCoordinatesSupported=dungeonFloor.verifiedAlttpRom && !dungeonFloor.indoors &&
				remasterWorldIdentity==area.id && PPU.BGMode==1 && !IPPU.PseudoHires && !IPPU.Interlace &&
				!PPU.BG[1].BGSize && PPU.BG[1].SCSize==3 && raster_event_count==0;
			if (worldCoordinatesSupported) {
				dungeonFloor.overworldWram = Memory.RAM;
				dungeonFloor.overworldRom = Memory.ROM;
			}
			// Exact BG-only ordering for the pinned screen setup. Windows and
			// mosaic are screen-dependent, so do not project those off camera.
			std::array<int,4> roomComposition{};
			const auto screens=RemasterRoomCompositionRegisters();
			const bool canProjectRoom=S9xRemasterState().activeRoomHeightReport.complete &&
				S9xRemasterState().contextRoomFormatSupported && !S9xRemasterState().activeLayerView &&
				!PPU.ForcedBlanking && PPU.Mosaic<=1 && remasterRoomCompositionRegisters==screens &&
				!((Memory.FillRAM[0x212e]|Memory.FillRAM[0x212f])&3);
			if(canProjectRoom) {
				const bool rendersSub=RemasterStockUsesSubscreen(screens);
				roomComposition={screens[0]&~Settings.BG_Forced&3,rendersSub?screens[1]&~Settings.BG_Forced&3:0,
					(LineData[0].BG[0].HOffset-LineData[0].BG[1].HOffset)&511,
					(LineData[0].BG[0].VOffset-LineData[0].BG[1].VOffset)&511};
			}
			// Residency only; visibility/depth still come from the stock raster.
			// A same-hash repeat under a different scroll is not the same wall
			// occurrence. The static graph uses one common room coordinate system.
			const bool shutterHandler=S9xRemasterDungeonShutterHandler(dungeonFloor);
			bool wallOrderAligned=remasterWallOrderFormat && remasterWallOrderRegisters==RemasterRoomRegisters() && dungeonFloor.verifiedAlttpRom &&
				dungeonFloor.indoors && S9xRemasterDungeonRoomRasterPhase(dungeonFloor.module,dungeonFloor.submodule,
					dungeonFloor.constructionPhase,dungeonFloor.savedModule,dungeonFloor.roomTransitionFlags) && PPU.BGMode==1 &&
				!PPU.ForcedBlanking && !IPPU.DoubleWidthPixels && !IPPU.Interlace && !IPPU.PseudoHires &&
				!raster_event_count && IPPU.RenderedScreenHeight<=240 &&
				(PPU.Mosaic<=1 || (!PPU.BGMosaic[0] && !PPU.BGMosaic[1])) &&
				!PPU.BG[0].BGSize && !PPU.BG[1].BGSize && PPU.BG[0].SCSize==3 && PPU.BG[1].SCSize==3;
			// No VRAM or full-room composition scan is needed.
			for(unsigned y=0;wallOrderAligned && y<IPPU.RenderedScreenHeight;++y)for(unsigned bg=0;bg<2;++bg)
				if(((LineData[y].BG[bg].HOffset-dungeonFloor.backgroundScrollX)&511) ||
					((LineData[y].BG[bg].VOffset-dungeonFloor.backgroundScrollY)&511))wallOrderAligned=false;
			dungeonFloor.shutterRasterAligned=shutterHandler && wallOrderAligned;
			dungeonFloor.roomRasterAligned=wallOrderAligned;
			dungeonFloor.roomRasterAttested=true;
			const bool contextCoordinatesSupported=dungeonFloor.verifiedAlttpRom && (dungeonFloor.indoors ?
				(!dungeonFloor.submodule || (wallOrderAligned && S9xRemasterDungeonInRoomStair(dungeonFloor.module,
					dungeonFloor.submodule,dungeonFloor.constructionPhase))) : worldCoordinatesSupported);
			const uint8_t remasterCapture = S9xRemasterEndFrame(
				reinterpret_cast<const uint16_t *>(GFX.Screen), GFX.RealPPL,
				IPPU.RenderedScreenWidth, IPPU.RenderedScreenHeight, nullptr, &dungeonFloor, &heldLamp, &area,
				IPPU.TotalEmulatedFrames,overworldCapture.get(),
				contextCoordinatesSupported ? &contextScrollX : nullptr, contextCoordinatesSupported ? &contextScrollY : nullptr,
				&contextScrollX,&contextScrollY,
				dungeonFloor.verifiedAlttpRom && !dungeonFloor.indoors ? worldLineX.data() : nullptr,
				dungeonFloor.verifiedAlttpRom && !dungeonFloor.indoors ? worldLineY.data() : nullptr,
				std::min<unsigned>(240,IPPU.RenderedScreenHeight),canProjectRoom?&roomComposition:nullptr,wallOrderAligned,
				wallOrderAligned && remasterWallOrderScreens==screens?remasterWallSplitMain:int8_t(-1),departureSource);
			{
				auto &f=S9xRemasterState().completedFrame;
				f.shiftFieldsValid=dungeonFloor.verifiedAlttpRom && dungeonFloor.indoors && dungeonFloor.module==7 &&
					!dungeonFloor.submodule && PPU.BGMode==1 && !IPPU.PseudoHires && !IPPU.Interlace;
				f.shiftMode=PPU.BGMode;
				for(unsigned bg=0;bg<2;++bg) {
					f.shiftScrollX[bg]=LineData[0].BG[bg].HOffset;
					f.shiftScrollY[bg]=LineData[0].BG[bg].VOffset;
					for(unsigned y=1;y<IPPU.RenderedScreenHeight && y<240;++y)
						if(LineData[y].BG[bg].HOffset!=f.shiftScrollX[bg] || LineData[y].BG[bg].VOffset!=f.shiftScrollY[bg]) f.shiftFieldsValid=false;
				}
			}
			if (IPPU.ColorsChanged)
			{
				uint32 saved = PPU.CGDATA[0];
				IPPU.ColorsChanged = FALSE;
				PPU.CGDATA[0] = saved;
			}

			S9xControlEOF();

			if (Settings.TakeScreenshot)
				S9xDoScreenshot(IPPU.RenderedScreenWidth, IPPU.RenderedScreenHeight);

			if (Settings.AutoDisplayMessages)
				S9xDisplayMessages(GFX.Screen, GFX.RealPPL, IPPU.RenderedScreenWidth, IPPU.RenderedScreenHeight, 1);

			S9xDeinitUpdate(IPPU.RenderedScreenWidth, IPPU.RenderedScreenHeight);
			if (remasterCapture & RemasterCaptureFrame)
			{
				const std::string &path = S9xRemasterState().lastWrittenCapturePath;
				const size_t slash = path.find_last_of("/\\");
				GFX.InfoString = "Capture written: " + path.substr(slash == std::string::npos ? 0 : slash + 1);
				GFX.InfoStringTimeout = 180;
			}
			else if (remasterCapture & RemasterCaptureInventory)
			{
				GFX.InfoString = "Remaster tile inventory written";
				GFX.InfoStringTimeout = 180;
			}
		}
	}
	else
		S9xControlEOF();

	S9xUpdateCheatsInMemory ();

#ifdef DEBUGGER
	if (CPU.Flags & FRAME_ADVANCE_FLAG)
	{
		if (ICPU.FrameAdvanceCount)
		{
			ICPU.FrameAdvanceCount--;
			IPPU.RenderThisFrame = TRUE;
			IPPU.FrameSkip = 0;
		}
		else
		{
			CPU.Flags &= ~FRAME_ADVANCE_FLAG;
			CPU.Flags |= DEBUG_MODE_FLAG;
		}
	}
#endif

	if (CPU.SRAMModified)
	{
		if (!CPU.AutoSaveTimer)
		{
			if (!(CPU.AutoSaveTimer = Settings.AutoSaveDelay * Memory.ROMFramesPerSecond))
				CPU.SRAMModified = FALSE;
		}
		else
		{
			if (!--CPU.AutoSaveTimer)
			{
				S9xAutoSaveSRAM();
				CPU.SRAMModified = FALSE;
			}
		}
	}
	RemasterLiveTrace::endRefresh();
	// Include final redraw, remaster packet/room assembly and presentation CPU
	// work. Sampling at entry hid these costs and made slow frames look idle.
	if (S9xRemasterPerformanceMetricsEnabled())
	{
		RemasterState &state = S9xRemasterState();
		const auto now = std::chrono::steady_clock::now();
		if (state.performanceFrameStarted.time_since_epoch().count())
		{
			std::lock_guard<std::mutex> lock(state.performanceMetricsMutex);
			state.performanceMetrics.emulationFrameMs =
				std::chrono::duration<double, std::milli>(now - state.performanceFrameStarted).count();
		}
	}
}

void RenderLine (uint8 C)
{
	if (IPPU.RenderThisFrame)
	{
		if (C < 240)
		{
			line_brightness[C] = PPU.Brightness;
			line_windows[C][0] = Memory.FillRAM[0x2126];
			line_windows[C][1] = Memory.FillRAM[0x2127];
			line_windows[C][2] = Memory.FillRAM[0x2128];
			line_windows[C][3] = Memory.FillRAM[0x2129];
			line_backdrop[C]   = PPU.CGDATA[0];
		}

		LineData[C].BG[0].VOffset = PPU.BG[0].VOffset + 1;
		LineData[C].BG[0].HOffset = PPU.BG[0].HOffset;
		LineData[C].BG[1].VOffset = PPU.BG[1].VOffset + 1;
		LineData[C].BG[1].HOffset = PPU.BG[1].HOffset;

		if (PPU.BGMode == 7)
		{
			S9xPPULatchM7(PPU.M7HOFSLatch, PPU.M7HOFS, PPU.M7HOFSLatched);
			S9xPPULatchM7(PPU.M7VOFSLatch, PPU.M7VOFS, PPU.M7VOFSLatched);
			S9xPPULatchM7(PPU.CentreXLatch, PPU.CentreX, PPU.CentreXLatched);
			S9xPPULatchM7(PPU.CentreYLatch, PPU.CentreY, PPU.CentreYLatched);

			struct SLineMatrixData *p = &LineMatrixData[C];
			p->MatrixA = PPU.MatrixA;
			p->MatrixB = PPU.MatrixB;
			p->MatrixC = PPU.MatrixC;
			p->MatrixD = PPU.MatrixD;
			p->CentreX = PPU.CentreXLatch;
			p->CentreY = PPU.CentreYLatch;
			p->M7HOFS  = PPU.M7HOFSLatch;
			p->M7VOFS  = PPU.M7VOFSLatch;
		}
		else
		{
			LineData[C].BG[2].VOffset = PPU.BG[2].VOffset + 1;
			LineData[C].BG[2].HOffset = PPU.BG[2].HOffset;
			LineData[C].BG[3].VOffset = PPU.BG[3].VOffset + 1;
			LineData[C].BG[3].HOffset = PPU.BG[3].HOffset;
		}

		IPPU.CurrentLine = C + 1;
	}
	else
	{
		// if we're not rendering this frame, we still need to update this
		// XXX: Check ForceBlank? Or anything else?
		if (IPPU.OBJChanged)
			SetupOBJ();
		PPU.RangeTimeOver |= GFX.OBJLines[C].RTOFlags;
	}
}

static inline void RenderScreen (bool8 sub)
{
	uint8	BGActive;
	int		D;
	S9xRemasterSetSubscreen(sub);
	S9xRemasterSetUnsupportedDraw();

	if (!sub)
	{
		GFX.S = GFX.Screen;
		if (GFX.DoInterlace && S9xInterlaceField())
			GFX.S += GFX.RealPPL;
		GFX.DB = GFX.ZBuffer;
		GFX.Clip = IPPU.Clip[0];
		BGActive = Memory.FillRAM[0x212c] & ~Settings.BG_Forced;
		D = 32;
	}
	else
	{
		GFX.S = GFX.SubScreen;
		GFX.DB = GFX.SubZBuffer;
		GFX.Clip = IPPU.Clip[1];
		BGActive = Memory.FillRAM[0x212d] & ~Settings.BG_Forced;
		D = (Memory.FillRAM[0x2130] & 2) << 4; // 'do math' depth flag
	}
	// Inspection uses fresh stock rasterization, so exposed pixels retain exact
	// tile ownership. Never fake an underlying layer by filtering winning pixels.
	const auto layerView = S9xRemasterState().activeLayerView;
	if (layerView == 1 || layerView == 2)
		BGActive = S9xRemasterInspectionLayers(Memory.FillRAM[0x212c], Memory.FillRAM[0x212d],
			Settings.BG_Forced, layerView, sub);
	// Independent remaster scene target. Never alter PPU state or stock buffers.
	ClipData sceneClip[6];
	if (S9xRemasterState().scenePass)
	{
		auto &state = S9xRemasterState();
		GFX.S = state.sceneRgb.data();
		GFX.DB = state.sceneDepth.data();
		if (state.sceneGeometryOnly)
			// Keep main-screen composition/windows; remove only the BG3 overlay.
			BGActive &= ~0x04;
		else
		{
			// Cone-free BG2/OBJ world; stock BG3 HUD is presented separately.
			BGActive = (Memory.FillRAM[0x212c] | Memory.FillRAM[0x212d]) & 0x12 & ~Settings.BG_Forced;
			for (auto &clip : sceneClip)
			{
				clip = {};
				clip.Count = raster_span_count ? raster_span_count : 1;
				for (int i = 0; i < clip.Count; i++)
				{
					clip.Left[i] = raster_span_count ? raster_span_l[i] : 0;
					clip.Right[i] = raster_span_count ? raster_span_r[i] : 256;
					clip.DrawMode[i] = 1;
				}
			}
			GFX.Clip = sceneClip;
			D = 32;
		}
	}

	if (BGActive & 0x10)
	{
		BG.TileAddress = PPU.OBJNameBase;
		BG.NameSelect = PPU.OBJNameSelect;
		BG.EnableMath = !sub && (Memory.FillRAM[0x2131] & 0x10);
		BG.StartPalette = 128;
		S9xSelectTileConverter(4, FALSE, sub, FALSE);
		S9xSelectTileRenderers(PPU.BGMode, sub, TRUE);
		DrawOBJS(D + 4);
	}

	BG.NameSelect = 0;
	S9xSelectTileRenderers(PPU.BGMode, sub, FALSE);

	#define DO_BG(n, pal, depth, hires, offset, Zh, Zl, voffoff) \
		if (BGActive & (1 << n)) \
		{ \
			S9xRemasterSetUnsupportedDraw(); \
			S9xRemasterSetInventorySource(RemasterSourceType::Background, n); \
			BG.StartPalette = pal; \
			BG.EnableMath = !layerView && !sub && (Memory.FillRAM[0x2131] & (1 << n)); \
			BG.TileSizeH = (!hires && PPU.BG[n].BGSize) ? 16 : 8; \
			BG.TileSizeV = (PPU.BG[n].BGSize) ? 16 : 8; \
			S9xSelectTileConverter(depth, hires, sub, PPU.BGMosaic[n]); \
			\
			if (offset) \
			{ \
				BG.OffsetSizeH = (!hires && PPU.BG[2].BGSize) ? 16 : 8; \
				BG.OffsetSizeV = (PPU.BG[2].BGSize) ? 16 : 8; \
				\
				if (PPU.BGMosaic[n] && (hires || PPU.Mosaic > 1)) \
					DrawBackgroundOffsetMosaic(n, D + Zh, D + Zl, voffoff); \
				else \
					DrawBackgroundOffset(n, D + Zh, D + Zl, voffoff); \
			} \
			else \
			{ \
				if (PPU.BGMosaic[n] && (hires || PPU.Mosaic > 1)) \
					DrawBackgroundMosaic(n, D + Zh, D + Zl); \
				else \
					DrawBackground(n, D + Zh, D + Zl); \
			} \
		}

	switch (PPU.BGMode)
	{
		case 0:
			DO_BG(0,  0, 2, FALSE, FALSE, 15, 11, 0);
			DO_BG(1, 32, 2, FALSE, FALSE, 14, 10, 0);
			DO_BG(2, 64, 2, FALSE, FALSE,  7,  3, 0);
			DO_BG(3, 96, 2, FALSE, FALSE,  6,  2, 0);
			break;

		case 1:
			DO_BG(0,  0, 4, FALSE, FALSE, 15, 11, 0);
			DO_BG(1,  0, 4, FALSE, FALSE, 14, 10, 0);
			DO_BG(2,  0, 2, FALSE, FALSE, (PPU.BG3Priority ? 17 : 7), 3, 0);
			break;

		case 2:
			DO_BG(0,  0, 4, FALSE, TRUE,  15,  7, 8);
			DO_BG(1,  0, 4, FALSE, TRUE,  11,  3, 8);
			break;

		case 3:
			DO_BG(0,  0, 8, FALSE, FALSE, 15,  7, 0);
			DO_BG(1,  0, 4, FALSE, FALSE, 11,  3, 0);
			break;

		case 4:
			DO_BG(0,  0, 8, FALSE, TRUE,  15,  7, 0);
			DO_BG(1,  0, 2, FALSE, TRUE,  11,  3, 0);
			break;

		case 5:
			DO_BG(0,  0, 4, TRUE,  FALSE, 15,  7, 0);
			DO_BG(1,  0, 2, TRUE,  FALSE, 11,  3, 0);
			break;

		case 6:
			DO_BG(0,  0, 4, TRUE,  TRUE,  15,  7, 8);
			break;

		case 7:
			S9xRemasterSetUnsupportedDraw();
			if (BGActive & 0x01)
			{
				BG.EnableMath = !layerView && !sub && (Memory.FillRAM[0x2131] & 1);
				DrawBackgroundMode7(0, GFX.DrawMode7BG1Math, GFX.DrawMode7BG1Nomath, D);
			}

			if ((Memory.FillRAM[0x2133] & 0x40) && (BGActive & 0x02))
			{
				BG.EnableMath = !layerView && !sub && (Memory.FillRAM[0x2131] & 2);
				DrawBackgroundMode7(1, GFX.DrawMode7BG2Math, GFX.DrawMode7BG2Nomath, D);
			}

			break;
	}

	#undef DO_BG

	BG.EnableMath = !layerView && !sub && (Memory.FillRAM[0x2131] & 0x20);

	DrawBackdrop();
}

void S9xUpdateScreen (void)
{
	if (IPPU.OBJChanged || IPPU.InterlaceOBJ)
		SetupOBJ();

	// XXX: Check ForceBlank? Or anything else?
	PPU.RangeTimeOver |= GFX.OBJLines[GFX.EndY].RTOFlags;

	GFX.StartY = IPPU.PreviousLine;
	if ((GFX.EndY = IPPU.CurrentLine - 1) >= PPU.ScreenHeight)
		GFX.EndY = PPU.ScreenHeight - 1;
	if(remasterWallOrderFormat && (remasterWallOrderRegisters!=RemasterRoomRegisters() ||
		PPU.ForcedBlanking || PPU.BGMode!=1 || IPPU.PseudoHires || IPPU.Interlace ||
		(PPU.Mosaic>1 && (PPU.BGMosaic[0] || PPU.BGMosaic[1]))))remasterWallOrderFormat=false;
	const auto screens=RemasterRoomCompositionRegisters();
	if(remasterWallSplitMain>=0 && (remasterWallOrderScreens!=screens ||
		((screens[0]&~Settings.BG_Forced&3)!=(1<<remasterWallSplitMain)) ||
		((screens[1]&~Settings.BG_Forced&3)!=(2>>remasterWallSplitMain))))remasterWallSplitMain=-1;

	if (!PPU.ForcedBlanking)
	{
		// If force blank, may as well completely skip all this. We only did
		// the OBJ because (AFAWK) the RTO flags are updated even during force-blank.

		if (PPU.RecomputeClipWindows)
		{
			S9xComputeClipWindows();
			PPU.RecomputeClipWindows = FALSE;
		}

		if (raster_span_count)
			RestrictClipWindows();

		if (!IPPU.DoubleWidthPixels && (PPU.BGMode == 5 || PPU.BGMode == 6 || IPPU.PseudoHires || IPPU.Interlace))
		{
			// Have to back out of the regular speed hack
			for (uint32 y = 0; y < GFX.StartY; y++)
			{
				uint16	*p = GFX.Screen + y * GFX.PPL + 255;
				uint16	*q = GFX.Screen + y * GFX.PPL + 510;

				for (int x = 255; x >= 0; x--, p--, q -= 2)
					*q = *(q + 1) = *p;
			}

			IPPU.DoubleWidthPixels = TRUE;
			IPPU.RenderedScreenWidth = 512;
		}

		if (!IPPU.DoubleHeightPixels && IPPU.Interlace)
		{
			IPPU.DoubleHeightPixels = TRUE;
			IPPU.RenderedScreenHeight = PPU.ScreenHeight << 1;
			GFX.PPL = GFX.RealPPL << 1;
			GFX.DoInterlace = 2;

			for (int32 y = (int32) GFX.StartY - 2; y >= 0; y--)
				memmove(GFX.Screen + (y + 1) * GFX.PPL, GFX.Screen + y * GFX.RealPPL, GFX.PPL * sizeof(uint16));
		}

		if ((Memory.FillRAM[0x2130] & 0x30) != 0x30 && (Memory.FillRAM[0x2131] & 0x3f))
			GFX.FixedColour = BUILD_PIXEL(IPPU.XB[PPU.FixedColourRed], IPPU.XB[PPU.FixedColourGreen], IPPU.XB[PPU.FixedColourBlue]);

		if (PPU.BGMode == 5 || PPU.BGMode == 6 || IPPU.PseudoHires ||
			RemasterStockUsesSubscreen(screens))
			// If hires (Mode 5/6 or pseudo-hires) or math is to be done
			// involving the subscreen, then we need to render the subscreen...
			RenderScreen(TRUE);

		RenderScreen(FALSE);

		// Verified ALTTP independent scene: cone-free lamp colors, or HUD-free
		// world ownership indoors/outdoors with exact stock presentation colors.
		static const uint8 alttpUsSha256[32] = {
			0x66,0x87,0x1d,0x66,0xbe,0x19,0xad,0x2c,0x34,0xc9,0x27,0xd6,0xb1,0x4c,0xd8,0xeb,
			0x6f,0xc3,0x18,0x19,0x65,0xb6,0xe5,0x17,0xcb,0x36,0x1f,0x73,0x16,0x00,0x9c,0xfb};
		const bool lampScene = Memory.RAM[0x458] && Memory.RAM[0x1b] && S9xRemasterHeldLampSceneContext(
			Memory.RAM[0x10], Memory.RAM[0x11], Memory.RAM[0xb0], Memory.RAM[0x10c]);
		const bool hudGeometry = S9xRemasterHudGeometryContext(Memory.RAM[0x1b] != 0,
			Memory.RAM[0x10], Memory.RAM[0x11], Memory.RAM[0xb0], Memory.RAM[0x10c]);
		const bool geometryOnly = hudGeometry && !lampScene;
		if (!S9xRemasterState().activeLayerView && S9xRemasterFramePacketActive() && PPU.BGMode == 1 &&
			!IPPU.DoubleWidthPixels && !IPPU.Interlace && !IPPU.PseudoHires &&
			(PPU.Mosaic <= 1 || (!PPU.BGMosaic[1] && !PPU.BGMosaic[2] &&
				(!geometryOnly || !PPU.BGMosaic[0]))) &&
			(hudGeometry || lampScene) &&
			!std::memcmp(Memory.ROMSHA256, alttpUsSha256, 32))
		{
			auto &state = S9xRemasterState();
			state.sceneGeometryOnly = geometryOnly;
			if (state.sceneRgb.empty())
			{
				state.sceneRgb.assign(GFX.ScreenSize, 0);
				state.sceneDepth.assign(GFX.ScreenSize, 0);
				state.scenePixels.assign(GFX.ScreenSize, RemasterFramePixel{});
			}
			for (uint32 y = GFX.StartY; y <= GFX.EndY; y++)
				for (int span = 0; span < (raster_span_count ? raster_span_count : 1); span++)
				{
					const size_t offset = y * GFX.PPL + (raster_span_count ? raster_span_l[span] : 0);
					const size_t width = raster_span_count ? raster_span_r[span] - raster_span_l[span] : 256;
					std::fill_n(state.sceneDepth.begin() + offset, width, 0);
					std::fill_n(state.scenePixels.begin() + offset, width, RemasterFramePixel{});
				}
			// Save only renderer working state; no large screen-buffer copy.
			const auto savedBG = BG;
			auto *savedS = GFX.S; auto *savedDB = GFX.DB; auto *savedClip = GFX.Clip;
			auto *savedColors = GFX.ScreenColors; auto *savedRealColors = GFX.RealScreenColors;
			const auto savedClipColors = GFX.ClipColors;
			const auto savedZ1 = GFX.Z1, savedZ2 = GFX.Z2;
			state.scenePass = true;
			RenderScreen(FALSE);
			state.scenePass = false;
			BG = savedBG;
			GFX.S = savedS; GFX.DB = savedDB; GFX.Clip = savedClip;
			GFX.ScreenColors = savedColors; GFX.RealScreenColors = savedRealColors;
			GFX.ClipColors = savedClipColors; GFX.Z1 = savedZ1; GFX.Z2 = savedZ2;
		}
		else if (!S9xRemasterState().scenePixels.empty())
		{
			// A mode/lamp/transition change invalidates this display packet.
			S9xRemasterState().scenePixels.clear();
			S9xRemasterState().sceneRgb.clear();
			S9xRemasterState().sceneDepth.clear();
		}
	}
	else
	{
		const uint16	black = BUILD_PIXEL(0, 0, 0);
		S9xRemasterState().scenePixels.clear();
		S9xRemasterState().sceneRgb.clear();
		S9xRemasterState().sceneDepth.clear();

		GFX.S = GFX.Screen + GFX.StartY * GFX.PPL;
		uint32 ownerOffset = GFX.StartY * GFX.PPL;
		if (GFX.DoInterlace && S9xInterlaceField())
		{
			GFX.S += GFX.RealPPL;
			ownerOffset += GFX.RealPPL;
		}

		for (uint32 l = GFX.StartY; l <= GFX.EndY; l++, GFX.S += GFX.PPL, ownerOffset += GFX.PPL)
		{
			S9xRemasterClearSpan(ownerOffset, IPPU.RenderedScreenWidth, REMASTER_OWNER_FORCED_BLANK);
			for (int x = 0; x < IPPU.RenderedScreenWidth; x++)
				GFX.S[x] = black;
		}
	}

	IPPU.PreviousLine = IPPU.CurrentLine;
}

static void SetupOBJ (void)
{
	int	SmallWidth, SmallHeight, LargeWidth, LargeHeight;

	switch (PPU.OBJSizeSelect)
	{
		case 0:
			SmallWidth = SmallHeight = 8;
			LargeWidth = LargeHeight = 16;
			break;

		case 1:
			SmallWidth = SmallHeight = 8;
			LargeWidth = LargeHeight = 32;
			break;

		case 2:
			SmallWidth = SmallHeight = 8;
			LargeWidth = LargeHeight = 64;
			break;

		case 3:
			SmallWidth = SmallHeight = 16;
			LargeWidth = LargeHeight = 32;
			break;

		case 4:
			SmallWidth = SmallHeight = 16;
			LargeWidth = LargeHeight = 64;
			break;

		case 5:
		default:
			SmallWidth = SmallHeight = 32;
			LargeWidth = LargeHeight = 64;
			break;

		case 6:
			SmallWidth = 16; SmallHeight = 32;
			LargeWidth = 32; LargeHeight = 64;
			break;

		case 7:
			SmallWidth = 16; SmallHeight = 32;
			LargeWidth = LargeHeight = 32;
			break;
	}

	int	inc = IPPU.InterlaceOBJ ? 2 : 1;

	int startline = (IPPU.InterlaceOBJ && S9xInterlaceField()) ? 1 : 0;

	// OK, we have three cases here. Either there's no priority, priority is
	// normal FirstSprite, or priority is FirstSprite+Y. The first two are
	// easy, the last is somewhat more ... interesting. So we split them up.

	int		Height;
	uint8	S;
	int sprite_limit = (Settings.MaxSpriteTilesPerLine == 128) ? 128 : 32;

	if (!PPU.OAMPriorityRotation || !(PPU.OAMFlip & PPU.OAMAddr & 1)) // normal case
	{
		uint8	LineOBJ[SNES_HEIGHT_EXTENDED];
		memset(LineOBJ, 0, sizeof(LineOBJ));

		for (int i = 0; i < SNES_HEIGHT_EXTENDED; i++)
		{
			GFX.OBJLines[i].RTOFlags = 0;
			GFX.OBJLines[i].Tiles = Settings.MaxSpriteTilesPerLine;
			for (int j = 0; j < sprite_limit; j++)
				GFX.OBJLines[i].OBJ[j].Sprite = -1;
		}

		uint8	FirstSprite = PPU.FirstSprite;
		S = FirstSprite;

		do
		{
			if (PPU.OBJ[S].Size)
			{
				GFX.OBJWidths[S] = LargeWidth;
				Height = LargeHeight;
			}
			else
			{
				GFX.OBJWidths[S] = SmallWidth;
				Height = SmallHeight;
			}

			int	HPos = PPU.OBJ[S].HPos;
			if (HPos == -256)
				HPos = 0;

			if (HPos > -GFX.OBJWidths[S] && HPos <= 256)
			{
				if (HPos < 0)
					GFX.OBJVisibleTiles[S] = (GFX.OBJWidths[S] + HPos + 7) >> 3;
				else if (HPos + GFX.OBJWidths[S] > 255)
					GFX.OBJVisibleTiles[S] = (256 - HPos + 7) >> 3;
				else
					GFX.OBJVisibleTiles[S] = GFX.OBJWidths[S] >> 3;

				for (uint8 line = startline, Y = (uint8) (PPU.OBJ[S].VPos & 0xff); line < Height; Y++, line += inc)
				{
					if (Y >= SNES_HEIGHT_EXTENDED)
						continue;

					if (LineOBJ[Y] >= sprite_limit)
					{
						GFX.OBJLines[Y].RTOFlags |= 0x40;
						continue;
					}

					GFX.OBJLines[Y].Tiles -= GFX.OBJVisibleTiles[S];
					if (GFX.OBJLines[Y].Tiles < 0)
						GFX.OBJLines[Y].RTOFlags |= 0x80;

					GFX.OBJLines[Y].OBJ[LineOBJ[Y]].Sprite = S;
					if (PPU.OBJ[S].VFlip)
						// Yes, Width not Height. It so happens that the
						// sprites with H=2*W flip as two WxW sprites.
						GFX.OBJLines[Y].OBJ[LineOBJ[Y]].Line = line ^ (GFX.OBJWidths[S] - 1);
					else
						GFX.OBJLines[Y].OBJ[LineOBJ[Y]].Line = line;

					LineOBJ[Y]++;
				}
			}

			S = (S + 1) & 0x7f;
		} while (S != FirstSprite);

		for (int Y = 1; Y < SNES_HEIGHT_EXTENDED; Y++)
			GFX.OBJLines[Y].RTOFlags |= GFX.OBJLines[Y - 1].RTOFlags;
	}
	else // evil FirstSprite+Y case
	{
		// First, find out which sprites are on which lines
		uint8 OBJOnLine[SNES_HEIGHT_EXTENDED][128];
		// memset(OBJOnLine, 0, sizeof(OBJOnLine));
		/* Hold on here, that's a lot of bytes to initialise at once!
		 * So we only initialise them per line, as needed. [Neb]
		 * Bonus: We can quickly avoid looping if a line has no OBJs.
		 */
        bool8 AnyOBJOnLine[SNES_HEIGHT_EXTENDED];
        memset(AnyOBJOnLine, FALSE, sizeof(AnyOBJOnLine)); // better

		for (S = 0; S < 128; S++)
		{
			if (PPU.OBJ[S].Size)
			{
				GFX.OBJWidths[S] = LargeWidth;
				Height = LargeHeight;
			}
			else
			{
				GFX.OBJWidths[S] = SmallWidth;
				Height = SmallHeight;
			}

			int	HPos = PPU.OBJ[S].HPos;
			if (HPos == -256)
				HPos = 256;

			if (HPos > -GFX.OBJWidths[S] && HPos <= 256)
			{
				if (HPos < 0)
					GFX.OBJVisibleTiles[S] = (GFX.OBJWidths[S] + HPos + 7) >> 3;
				else if (HPos + GFX.OBJWidths[S] >= 257)
					GFX.OBJVisibleTiles[S] = (257 - HPos + 7) >> 3;
				else
					GFX.OBJVisibleTiles[S] = GFX.OBJWidths[S] >> 3;

				for (uint8 line = startline, Y = (uint8) (PPU.OBJ[S].VPos & 0xff); line < Height; Y++, line += inc)
				{
					if (Y >= SNES_HEIGHT_EXTENDED)
						continue;

					if (!AnyOBJOnLine[Y]) {
						memset(OBJOnLine[Y], 0, sizeof(OBJOnLine[Y]));
						AnyOBJOnLine[Y] = TRUE;
					}

					if (PPU.OBJ[S].VFlip)
						// Yes, Width not Height. It so happens that the
						// sprites with H=2*W flip as two WxW sprites.
						OBJOnLine[Y][S] = (line ^ (GFX.OBJWidths[S] - 1)) | 0x80;
					else
						OBJOnLine[Y][S] = line | 0x80;
				}
			}
		}

		// Now go through and pull out those OBJ that are actually visible.
		int	j;
		for (int Y = 0; Y < SNES_HEIGHT_EXTENDED; Y++)
		{
			GFX.OBJLines[Y].RTOFlags = Y ? GFX.OBJLines[Y - 1].RTOFlags : 0;
			GFX.OBJLines[Y].Tiles = Settings.MaxSpriteTilesPerLine;

			uint8	FirstSprite = (PPU.FirstSprite + Y) & 0x7f;
			S = FirstSprite;
			j = 0;

			if (AnyOBJOnLine[Y])
			{
				do
				{
					if (OBJOnLine[Y][S])
					{
						if (j >= sprite_limit)
						{
							GFX.OBJLines[Y].RTOFlags |= 0x40;
							break;
						}

						GFX.OBJLines[Y].Tiles -= GFX.OBJVisibleTiles[S];
						if (GFX.OBJLines[Y].Tiles < 0)
							GFX.OBJLines[Y].RTOFlags |= 0x80;
						GFX.OBJLines[Y].OBJ[j].Sprite = S;
						GFX.OBJLines[Y].OBJ[j++].Line = OBJOnLine[Y][S] & ~0x80;
					}

					S = (S + 1) & 0x7f;
				} while (S != FirstSprite);
			}

			if (j < sprite_limit)
				GFX.OBJLines[Y].OBJ[j].Sprite = -1;
		}
	}

	IPPU.OBJChanged = FALSE;
}

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("no-tree-vrp")
#endif
static void DrawOBJS (int D)
{
	void (*DrawTile) (uint32, uint32, uint32, uint32) = NULL;
	void (*DrawClippedTile) (uint32, uint32, uint32, uint32, uint32, uint32) = NULL;

	int	PixWidth = IPPU.DoubleWidthPixels ? 2 : 1;
	BG.InterlaceLine = S9xInterlaceField() ? 8 : 0;
	GFX.Z1 = 2;
	int sprite_limit = (Settings.MaxSpriteTilesPerLine == 128) ? 128 : 32;

	for (uint32 Y = GFX.StartY, Offset = Y * GFX.PPL; Y <= GFX.EndY; Y++, Offset += GFX.PPL)
	{
		int	I = 0;
		int	tiles = GFX.OBJLines[Y].Tiles;

		for (int S = GFX.OBJLines[Y].OBJ[I].Sprite; S >= 0 && I < sprite_limit; S = GFX.OBJLines[Y].OBJ[++I].Sprite)
		{
			tiles += GFX.OBJVisibleTiles[S];
			if (tiles <= 0)
				continue;

			int	BaseTile = (((GFX.OBJLines[Y].OBJ[I].Line << 1) + (PPU.OBJ[S].Name & 0xf0)) & 0xf0) | (PPU.OBJ[S].Name & 0x100) | (PPU.OBJ[S].Palette << 10);
			int	TileX = PPU.OBJ[S].Name & 0x0f;
			int	TileLine = (GFX.OBJLines[Y].OBJ[I].Line & 7) * 8;
			int	TileInc = 1;

			if (PPU.OBJ[S].HFlip)
			{
				TileX = (TileX + (GFX.OBJWidths[S] >> 3) - 1) & 0x0f;
				BaseTile |= H_FLIP;
				TileInc = -1;
			}

			GFX.Z2 = D + PPU.OBJ[S].Priority * 4;

			int	DrawMode = 3;
			int	clip = 0, next_clip = -1000;
			int	X = PPU.OBJ[S].HPos;
			if (X == -256)
				X = 256;

			for (int t = tiles, O = Offset + X * PixWidth; X <= 256 && X < PPU.OBJ[S].HPos + GFX.OBJWidths[S]; TileX = (TileX + TileInc) & 0x0f, X += 8, O += 8 * PixWidth)
			{
				if (X < -7 || --t < 0 || X == 256)
					continue;

				for (int x = X; x < X + 8;)
				{
					if (x >= next_clip)
					{
						for (; clip < GFX.Clip[4].Count && GFX.Clip[4].Left[clip] <= x; clip++) ;
						if (clip == 0 || x >= GFX.Clip[4].Right[clip - 1])
						{
							DrawMode = 0;
							next_clip = ((clip < GFX.Clip[4].Count) ? GFX.Clip[4].Left[clip] : 1000);
						}
						else
						{
							DrawMode = GFX.Clip[4].DrawMode[clip - 1];
							next_clip = GFX.Clip[4].Right[clip - 1];
							GFX.ClipColors = !(DrawMode & 1);

							if (BG.EnableMath && (PPU.OBJ[S].Palette & 4) && (DrawMode & 2))
							{
								DrawTile = GFX.DrawTileMath;
								DrawClippedTile = GFX.DrawClippedTileMath;
							}
							else
							{
								DrawTile = GFX.DrawTileNomath;
								DrawClippedTile = GFX.DrawClippedTileNomath;
							}
						}
					}

					if (x == X && x + 8 < next_clip)
					{
						if (DrawMode)
						{
							S9xRemasterSetDraw(RemasterSourceType::Object, S, BaseTile | TileX,
								PPU.OBJ[S].Priority);
							DrawTile(BaseTile | TileX, O, TileLine, 1);
						}
						x += 8;
					}
					else
					{
						int	w = (next_clip <= X + 8) ? next_clip - x : X + 8 - x;
						if (DrawMode)
						{
							S9xRemasterSetDraw(RemasterSourceType::Object, S, BaseTile | TileX,
								PPU.OBJ[S].Priority);
							DrawClippedTile(BaseTile | TileX, O, x - X, w, TileLine, 1);
						}
						x += w;
					}
				}
			}
		}
	}
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif

static void DrawBackground (int bg, uint8 Zh, uint8 Zl)
{
	BG.TileAddress = PPU.BG[bg].NameBase << 1;

	uint32	Tile;
	uint16	*SC0, *SC1, *SC2, *SC3;

	SC0 = (uint16 *) &Memory.VRAM[PPU.BG[bg].SCBase << 1];
	SC1 = (PPU.BG[bg].SCSize & 1) ? SC0 + 1024 : SC0;
	if (SC1 >= (uint16 *) (Memory.VRAM + 0x10000))
		SC1 -= 0x8000;
	SC2 = (PPU.BG[bg].SCSize & 2) ? SC1 + 1024 : SC0;
	if (SC2 >= (uint16 *) (Memory.VRAM + 0x10000))
		SC2 -= 0x8000;
	SC3 = (PPU.BG[bg].SCSize & 1) ? SC2 + 1024 : SC2;
	if (SC3 >= (uint16 *) (Memory.VRAM + 0x10000))
		SC3 -= 0x8000;

	uint32	Lines;
	int		OffsetMask  = (BG.TileSizeH == 16) ? 0x3ff : 0x1ff;
	int		OffsetShift = (BG.TileSizeV == 16) ? 4 : 3;
	int		PixWidth = IPPU.DoubleWidthPixels ? 2 : 1;
	bool8	HiresInterlace = IPPU.Interlace && IPPU.DoubleWidthPixels;

	void (*DrawTile) (uint32, uint32, uint32, uint32);
	void (*DrawClippedTile) (uint32, uint32, uint32, uint32, uint32, uint32);

	for (int clip = 0; clip < GFX.Clip[bg].Count; clip++)
	{
		GFX.ClipColors = !(GFX.Clip[bg].DrawMode[clip] & 1);

		if (BG.EnableMath && (GFX.Clip[bg].DrawMode[clip] & 2))
		{
			DrawTile = GFX.DrawTileMath;
			DrawClippedTile = GFX.DrawClippedTileMath;
		}
		else
		{
			DrawTile = GFX.DrawTileNomath;
			DrawClippedTile = GFX.DrawClippedTileNomath;
		}

		for (uint32 Y = GFX.StartY; Y <= GFX.EndY; Y += Lines)
		{
			uint32	Y2 = HiresInterlace ? Y * 2 + S9xInterlaceField() : Y;
			uint32	VOffset = LineData[Y].BG[bg].VOffset + (HiresInterlace ? 1 : 0);
			uint32	HOffset = LineData[Y].BG[bg].HOffset;
			int		VirtAlign = ((Y2 + VOffset) & 7) >> (HiresInterlace ? 1 : 0);

			for (Lines = 1; Lines < GFX.LinesPerTile - VirtAlign; Lines++)
			{
				if ((VOffset != LineData[Y + Lines].BG[bg].VOffset) || (HOffset != LineData[Y + Lines].BG[bg].HOffset))
					break;
			}

			if (Y + Lines > GFX.EndY)
				Lines = GFX.EndY - Y + 1;

			VirtAlign <<= 3;

			uint32	t1, t2;
			uint32	TilemapRow = (VOffset + Y2) >> OffsetShift;
			BG.InterlaceLine = ((VOffset + Y2) & 1) << 3;

			if ((VOffset + Y2) & 8)
			{
				t1 = 16;
				t2 = 0;
			}
			else
			{
				t1 = 0;
				t2 = 16;
			}

			uint16	*b1, *b2;

			if (TilemapRow & 0x20)
			{
				b1 = SC2;
				b2 = SC3;
			}
			else
			{
				b1 = SC0;
				b2 = SC1;
			}

			b1 += (TilemapRow & 0x1f) << 5;
			b2 += (TilemapRow & 0x1f) << 5;

			uint32	Left   = GFX.Clip[bg].Left[clip];
			uint32	Right  = GFX.Clip[bg].Right[clip];
			uint32	Offset = Left * PixWidth + Y * GFX.PPL;
			uint32	HPos   = (HOffset + Left) & OffsetMask;
			uint32	HTile  = HPos >> 3;
			uint16	*t;

			if (BG.TileSizeH == 8)
			{
				if (HTile > 31)
					t = b2 + (HTile & 0x1f);
				else
					t = b1 + HTile;
			}
			else
			{
				if (HTile > 63)
					t = b2 + ((HTile >> 1) & 0x1f);
				else
					t = b1 + (HTile >> 1);
			}

			uint32	Width = Right - Left;

			if (HPos & 7)
			{
				uint32	l = HPos & 7;
				uint32	w = 8 - l;
				if (w > Width)
					w = Width;

				Offset -= l * PixWidth;
				Tile = READ_WORD(t);
				GFX.Z1 = GFX.Z2 = (Tile & 0x2000) ? Zh : Zl;

				if (BG.TileSizeV == 16)
					Tile = TILE_PLUS(Tile, ((Tile & V_FLIP) ? t2 : t1));

				if (BG.TileSizeH == 8)
				{
					S9xRemasterSetDraw(RemasterSourceType::Background, bg, Tile);
					DrawClippedTile(Tile, Offset, l, w, VirtAlign, Lines);
					t++;
					if (HTile == 31)
						t = b2;
					else
					if (HTile == 63)
						t = b1;
				}
				else
				{
					if (!(Tile & H_FLIP))
					{
						S9xRemasterSetDraw(RemasterSourceType::Background, bg, TILE_PLUS(Tile, (HTile & 1)));
						DrawClippedTile(TILE_PLUS(Tile, (HTile & 1)), Offset, l, w, VirtAlign, Lines);
					}
					else
					{
						S9xRemasterSetDraw(RemasterSourceType::Background, bg, TILE_PLUS(Tile, 1 - (HTile & 1)));
						DrawClippedTile(TILE_PLUS(Tile, 1 - (HTile & 1)), Offset, l, w, VirtAlign, Lines);
					}
					t += HTile & 1;
					if (HTile == 63)
						t = b2;
					else
					if (HTile == 127)
						t = b1;
				}

				HTile++;
				Offset += 8 * PixWidth;
				Width -= w;
			}

			while (Width >= 8)
			{
				Tile = READ_WORD(t);
				GFX.Z1 = GFX.Z2 = (Tile & 0x2000) ? Zh : Zl;

				if (BG.TileSizeV == 16)
					Tile = TILE_PLUS(Tile, ((Tile & V_FLIP) ? t2 : t1));

				if (BG.TileSizeH == 8)
				{
					S9xRemasterSetDraw(RemasterSourceType::Background, bg, Tile);
					DrawTile(Tile, Offset, VirtAlign, Lines);
					t++;
					if (HTile == 31)
						t = b2;
					else
					if (HTile == 63)
						t = b1;
				}
				else
				{
					if (!(Tile & H_FLIP))
					{
						S9xRemasterSetDraw(RemasterSourceType::Background, bg, TILE_PLUS(Tile, (HTile & 1)));
						DrawTile(TILE_PLUS(Tile, (HTile & 1)), Offset, VirtAlign, Lines);
					}
					else
					{
						S9xRemasterSetDraw(RemasterSourceType::Background, bg, TILE_PLUS(Tile, 1 - (HTile & 1)));
						DrawTile(TILE_PLUS(Tile, 1 - (HTile & 1)), Offset, VirtAlign, Lines);
					}
					t += HTile & 1;
					if (HTile == 63)
						t = b2;
					else
					if (HTile == 127)
						t = b1;
				}

				HTile++;
				Offset += 8 * PixWidth;
				Width -= 8;
			}

			if (Width)
			{
				Tile = READ_WORD(t);
				GFX.Z1 = GFX.Z2 = (Tile & 0x2000) ? Zh : Zl;

				if (BG.TileSizeV == 16)
					Tile = TILE_PLUS(Tile, ((Tile & V_FLIP) ? t2 : t1));

				if (BG.TileSizeH == 8)
				{
					S9xRemasterSetDraw(RemasterSourceType::Background, bg, Tile);
					DrawClippedTile(Tile, Offset, 0, Width, VirtAlign, Lines);
				}
				else
				{
					if (!(Tile & H_FLIP))
					{
						S9xRemasterSetDraw(RemasterSourceType::Background, bg, TILE_PLUS(Tile, (HTile & 1)));
						DrawClippedTile(TILE_PLUS(Tile, (HTile & 1)), Offset, 0, Width, VirtAlign, Lines);
					}
					else
					{
						S9xRemasterSetDraw(RemasterSourceType::Background, bg, TILE_PLUS(Tile, 1 - (HTile & 1)));
						DrawClippedTile(TILE_PLUS(Tile, 1 - (HTile & 1)), Offset, 0, Width, VirtAlign, Lines);
					}
				}
			}
		}
	}
}

static void DrawBackgroundMosaic (int bg, uint8 Zh, uint8 Zl)
{
	BG.TileAddress = PPU.BG[bg].NameBase << 1;

	uint32	Tile;
	uint16	*SC0, *SC1, *SC2, *SC3;

	SC0 = (uint16 *) &Memory.VRAM[PPU.BG[bg].SCBase << 1];
	SC1 = (PPU.BG[bg].SCSize & 1) ? SC0 + 1024 : SC0;
	if (SC1 >= (uint16 *) (Memory.VRAM + 0x10000))
		SC1 -= 0x8000;
	SC2 = (PPU.BG[bg].SCSize & 2) ? SC1 + 1024 : SC0;
	if (SC2 >= (uint16 *) (Memory.VRAM + 0x10000))
		SC2 -= 0x8000;
	SC3 = (PPU.BG[bg].SCSize & 1) ? SC2 + 1024 : SC2;
	if (SC3 >= (uint16 *) (Memory.VRAM + 0x10000))
		SC3 -= 0x8000;

	int	Lines;
	int	OffsetMask  = (BG.TileSizeH == 16) ? 0x3ff : 0x1ff;
	int	OffsetShift = (BG.TileSizeV == 16) ? 4 : 3;
	int	PixWidth = IPPU.DoubleWidthPixels ? 2 : 1;
	bool8	HiresInterlace = IPPU.Interlace && IPPU.DoubleWidthPixels;

	void (*DrawPix) (uint32, uint32, uint32, uint32, uint32, uint32);

	int	MosaicStart = ((uint32) GFX.StartY - PPU.MosaicStart) % PPU.Mosaic;

	for (int clip = 0; clip < GFX.Clip[bg].Count; clip++)
	{
		GFX.ClipColors = !(GFX.Clip[bg].DrawMode[clip] & 1);

		if (BG.EnableMath && (GFX.Clip[bg].DrawMode[clip] & 2))
			DrawPix = GFX.DrawMosaicPixelMath;
		else
			DrawPix = GFX.DrawMosaicPixelNomath;

		for (uint32 Y = GFX.StartY - MosaicStart; Y <= GFX.EndY; Y += PPU.Mosaic)
		{
			uint32	Y2 = HiresInterlace ? Y * 2 : Y;
			uint32	VOffset = LineData[Y + MosaicStart].BG[bg].VOffset + (HiresInterlace ? 1 : 0);
			uint32	HOffset = LineData[Y + MosaicStart].BG[bg].HOffset;

			Lines = PPU.Mosaic - MosaicStart;
			if (Y + MosaicStart + Lines > GFX.EndY)
				Lines = GFX.EndY - Y - MosaicStart + 1;

			int	VirtAlign = (((Y2 + VOffset) & 7) >> (HiresInterlace ? 1 : 0)) << 3;

			uint32	t1, t2;
			uint32	TilemapRow = (VOffset + Y2) >> OffsetShift;
			BG.InterlaceLine = ((VOffset + Y2) & 1) << 3;

			if ((VOffset + Y2) & 8)
			{
				t1 = 16;
				t2 = 0;
			}
			else
			{
				t1 = 0;
				t2 = 16;
			}

			uint16	*b1, *b2;

			if (TilemapRow & 0x20)
			{
				b1 = SC2;
				b2 = SC3;
			}
			else
			{
				b1 = SC0;
				b2 = SC1;
			}

			b1 += (TilemapRow & 0x1f) << 5;
			b2 += (TilemapRow & 0x1f) << 5;

			uint32	Left   = GFX.Clip[bg].Left[clip];
			uint32	Right  = GFX.Clip[bg].Right[clip];
			uint32	Offset = Left * PixWidth + (Y + MosaicStart) * GFX.PPL;
			uint32	HPos   = (HOffset + Left - (Left % PPU.Mosaic)) & OffsetMask;
			uint32	HTile  = HPos >> 3;
			uint16	*t;

			if (BG.TileSizeH == 8)
			{
				if (HTile > 31)
					t = b2 + (HTile & 0x1f);
				else
					t = b1 + HTile;
			}
			else
			{
				if (HTile > 63)
					t = b2 + ((HTile >> 1) & 0x1f);
				else
					t = b1 + (HTile >> 1);
			}

			uint32	Width = Right - Left;

			HPos &= 7;

			while (Left < Right)
			{
				uint32	w = PPU.Mosaic - (Left % PPU.Mosaic);
				if (w > Width)
					w = Width;

				Tile = READ_WORD(t);
				GFX.Z1 = GFX.Z2 = (Tile & 0x2000) ? Zh : Zl;

				if (BG.TileSizeV == 16)
					Tile = TILE_PLUS(Tile, ((Tile & V_FLIP) ? t2 : t1));

				if (BG.TileSizeH == 8)
					DrawPix(Tile, Offset, VirtAlign, HPos & 7, w, Lines);
				else
				{
					if (!(Tile & H_FLIP))
						DrawPix(TILE_PLUS(Tile, (HTile & 1)), Offset, VirtAlign, HPos & 7, w, Lines);
					else
						DrawPix(TILE_PLUS(Tile, 1 - (HTile & 1)), Offset, VirtAlign, HPos & 7, w, Lines);
				}

				HPos += PPU.Mosaic;

				while (HPos >= 8)
				{
					HPos -= 8;

					if (BG.TileSizeH == 8)
					{
						t++;
						if (HTile == 31)
							t = b2;
						else
						if (HTile == 63)
							t = b1;
					}
					else
					{
						t += HTile & 1;
						if (HTile == 63)
							t = b2;
						else
						if (HTile == 127)
							t = b1;
					}

					HTile++;
				}

				Offset += w * PixWidth;
				Width -= w;
				Left += w;
			}

			MosaicStart = 0;
		}
	}
}

static void DrawBackgroundOffset (int bg, uint8 Zh, uint8 Zl, int VOffOff)
{
	BG.TileAddress = PPU.BG[bg].NameBase << 1;

	uint32	Tile;
	uint16	*SC0, *SC1, *SC2, *SC3;
	uint16	*BPS0, *BPS1, *BPS2, *BPS3;

	BPS0 = (uint16 *) &Memory.VRAM[PPU.BG[2].SCBase << 1];
	BPS1 = (PPU.BG[2].SCSize & 1) ? BPS0 + 1024 : BPS0;
	if (BPS1 >= (uint16 *) (Memory.VRAM + 0x10000))
		BPS1 -= 0x8000;
	BPS2 = (PPU.BG[2].SCSize & 2) ? BPS1 + 1024 : BPS0;
	if (BPS2 >= (uint16 *) (Memory.VRAM + 0x10000))
		BPS2 -= 0x8000;
	BPS3 = (PPU.BG[2].SCSize & 1) ? BPS2 + 1024 : BPS2;
	if (BPS3 >= (uint16 *) (Memory.VRAM + 0x10000))
		BPS3 -= 0x8000;

	SC0 = (uint16 *) &Memory.VRAM[PPU.BG[bg].SCBase << 1];
	SC1 = (PPU.BG[bg].SCSize & 1) ? SC0 + 1024 : SC0;
	if (SC1 >= (uint16 *) (Memory.VRAM + 0x10000))
		SC1 -= 0x8000;
	SC2 = (PPU.BG[bg].SCSize & 2) ? SC1 + 1024 : SC0;
	if (SC2 >= (uint16 *) (Memory.VRAM + 0x10000))
		SC2 -= 0x8000;
	SC3 = (PPU.BG[bg].SCSize & 1) ? SC2 + 1024 : SC2;
	if (SC3 >= (uint16 *) (Memory.VRAM + 0x10000))
		SC3 -= 0x8000;

	int	OffsetMask   = (BG.TileSizeH   == 16) ? 0x3ff : 0x1ff;
	int	OffsetShift  = (BG.TileSizeV   == 16) ? 4 : 3;
	int	Offset2Mask  = (BG.OffsetSizeH == 16) ? 0x3ff : 0x1ff;
	int	Offset2Shift = (BG.OffsetSizeV == 16) ? 4 : 3;
	int	OffsetEnableMask = 0x2000 << bg;
	int	PixWidth = IPPU.DoubleWidthPixels ? 2 : 1;
	bool8	HiresInterlace = IPPU.Interlace && IPPU.DoubleWidthPixels;

	void (*DrawClippedTile) (uint32, uint32, uint32, uint32, uint32, uint32);

	for (int clip = 0; clip < GFX.Clip[bg].Count; clip++)
	{
		GFX.ClipColors = !(GFX.Clip[bg].DrawMode[clip] & 1);

		if (BG.EnableMath && (GFX.Clip[bg].DrawMode[clip] & 2))
		{
			DrawClippedTile = GFX.DrawClippedTileMath;
		}
		else
		{
			DrawClippedTile = GFX.DrawClippedTileNomath;
		}

		for (uint32 Y = GFX.StartY; Y <= GFX.EndY; Y++)
		{
			uint32	Y2 = HiresInterlace ? Y * 2 + S9xInterlaceField() : Y;
			uint32	VOff = LineData[Y].BG[2].VOffset - 1;
			uint32	HOff = LineData[Y].BG[2].HOffset;
			uint32	HOffsetRow = VOff >> Offset2Shift;
			uint32	VOffsetRow = (VOff + VOffOff) >> Offset2Shift;
			uint16	*s, *s1, *s2;

			if (HOffsetRow & 0x20)
			{
				s1 = BPS2;
				s2 = BPS3;
			}
			else
			{
				s1 = BPS0;
				s2 = BPS1;
			}

			s1 += (HOffsetRow & 0x1f) << 5;
			s2 += (HOffsetRow & 0x1f) << 5;
			s = ((VOffsetRow & 0x20) ? BPS2 : BPS0) + ((VOffsetRow & 0x1f) << 5);
			int32	VOffsetOffset = s - s1;

			uint32	Left  = GFX.Clip[bg].Left[clip];
			uint32	Right = GFX.Clip[bg].Right[clip];
			uint32	Offset = Left * PixWidth + Y * GFX.PPL;
			uint32	HScroll = LineData[Y].BG[bg].HOffset;
			bool8	left_edge = (Left < (8 - (HScroll & 7)));
			uint32	Width = Right - Left;

			while (Left < Right)
			{
				uint32	VOffset, HOffset;

				if (left_edge)
				{
					// SNES cannot do OPT for leftmost tile column
					VOffset = LineData[Y].BG[bg].VOffset;
					HOffset = HScroll;
					left_edge = FALSE;
				}
				else
				{
					int HOffTile = ((HOff + Left - 1) & Offset2Mask) >> 3;

					if (BG.OffsetSizeH == 8)
					{
						if (HOffTile > 31)
							s = s2 + (HOffTile & 0x1f);
						else
							s = s1 + HOffTile;
					}
					else
					{
						if (HOffTile > 63)
							s = s2 + ((HOffTile >> 1) & 0x1f);
						else
							s = s1 + (HOffTile >> 1);
					}

					uint16	HCellOffset = READ_WORD(s);
					uint16	VCellOffset;

					if (VOffOff)
						VCellOffset = READ_WORD(s + VOffsetOffset);
					else
					{
						if (HCellOffset & 0x8000)
						{
							VCellOffset = HCellOffset;
							HCellOffset = 0;
						}
						else
							VCellOffset = 0;
					}

					if (VCellOffset & OffsetEnableMask)
						VOffset = VCellOffset + 1;
					else
						VOffset = LineData[Y].BG[bg].VOffset;

					if (HCellOffset & OffsetEnableMask)
						HOffset = (HCellOffset & ~7) | (HScroll & 7);
					else
						HOffset = HScroll;
				}

				if (HiresInterlace)
					VOffset++;

				uint32	t1, t2;
				int		VirtAlign = (((Y2 + VOffset) & 7) >> (HiresInterlace ? 1 : 0)) << 3;
				int		TilemapRow = (VOffset + Y2) >> OffsetShift;
				BG.InterlaceLine = ((VOffset + Y2) & 1) << 3;

				if ((VOffset + Y2) & 8)
				{
					t1 = 16;
					t2 = 0;
				}
				else
				{
					t1 = 0;
					t2 = 16;
				}

				uint16	*b1, *b2;

				if (TilemapRow & 0x20)
				{
					b1 = SC2;
					b2 = SC3;
				}
				else
				{
					b1 = SC0;
					b2 = SC1;
				}

				b1 += (TilemapRow & 0x1f) << 5;
				b2 += (TilemapRow & 0x1f) << 5;

				uint32	HPos = (HOffset + Left) & OffsetMask;
				uint32	HTile = HPos >> 3;
				uint16	*t;

				if (BG.TileSizeH == 8)
				{
					if (HTile > 31)
						t = b2 + (HTile & 0x1f);
					else
						t = b1 + HTile;
				}
				else
				{
					if (HTile > 63)
						t = b2 + ((HTile >> 1) & 0x1f);
					else
						t = b1 + (HTile >> 1);
				}

				uint32	l = HPos & 7;
				uint32	w = 8 - l;
				if (w > Width)
					w = Width;

				Offset -= l * PixWidth;
				Tile = READ_WORD(t);
				GFX.Z1 = GFX.Z2 = (Tile & 0x2000) ? Zh : Zl;

				if (BG.TileSizeV == 16)
					Tile = TILE_PLUS(Tile, ((Tile & V_FLIP) ? t2 : t1));

				if (BG.TileSizeH == 8)
				{
					DrawClippedTile(Tile, Offset, l, w, VirtAlign, 1);
				}
				else
				{
					if (!(Tile & H_FLIP))
						DrawClippedTile(TILE_PLUS(Tile, (HTile & 1)), Offset, l, w, VirtAlign, 1);
					else
						DrawClippedTile(TILE_PLUS(Tile, 1 - (HTile & 1)), Offset, l, w, VirtAlign, 1);
				}

				Left += w;
				Offset += 8 * PixWidth;
				Width -= w;
			}
		}
	}
}

static void DrawBackgroundOffsetMosaic (int bg, uint8 Zh, uint8 Zl, int VOffOff)
{
	BG.TileAddress = PPU.BG[bg].NameBase << 1;

	uint32	Tile;
	uint16	*SC0, *SC1, *SC2, *SC3;
	uint16	*BPS0, *BPS1, *BPS2, *BPS3;

	BPS0 = (uint16 *) &Memory.VRAM[PPU.BG[2].SCBase << 1];
	BPS1 = (PPU.BG[2].SCSize & 1) ? BPS0 + 1024 : BPS0;
	if (BPS1 >= (uint16 *) (Memory.VRAM + 0x10000))
		BPS1 -= 0x8000;
	BPS2 = (PPU.BG[2].SCSize & 2) ? BPS1 + 1024 : BPS0;
	if (BPS2 >= (uint16 *) (Memory.VRAM + 0x10000))
		BPS2 -= 0x8000;
	BPS3 = (PPU.BG[2].SCSize & 1) ? BPS2 + 1024 : BPS2;
	if (BPS3 >= (uint16 *) (Memory.VRAM + 0x10000))
		BPS3 -= 0x8000;

	SC0 = (uint16 *) &Memory.VRAM[PPU.BG[bg].SCBase << 1];
	SC1 = (PPU.BG[bg].SCSize & 1) ? SC0 + 1024 : SC0;
	if (SC1 >= (uint16 *) (Memory.VRAM + 0x10000))
		SC1 -= 0x8000;
	SC2 = (PPU.BG[bg].SCSize & 2) ? SC1 + 1024 : SC0;
	if (SC2 >= (uint16 *) (Memory.VRAM + 0x10000))
		SC2 -= 0x8000;
	SC3 = (PPU.BG[bg].SCSize & 1) ? SC2 + 1024 : SC2;
	if (SC3 >= (uint16 *) (Memory.VRAM + 0x10000))
		SC3 -= 0x8000;

	int	Lines;
	int	OffsetMask   = (BG.TileSizeH   == 16) ? 0x3ff : 0x1ff;
	int	OffsetShift  = (BG.TileSizeV   == 16) ? 4 : 3;
	int	Offset2Shift = (BG.OffsetSizeV == 16) ? 4 : 3;
	int	OffsetEnableMask = 0x2000 << bg;
	int	PixWidth = IPPU.DoubleWidthPixels ? 2 : 1;
	bool8	HiresInterlace = IPPU.Interlace && IPPU.DoubleWidthPixels;

	void (*DrawPix) (uint32, uint32, uint32, uint32, uint32, uint32);

	int	MosaicStart = ((uint32) GFX.StartY - PPU.MosaicStart) % PPU.Mosaic;

	for (int clip = 0; clip < GFX.Clip[bg].Count; clip++)
	{
		GFX.ClipColors = !(GFX.Clip[bg].DrawMode[clip] & 1);

		if (BG.EnableMath && (GFX.Clip[bg].DrawMode[clip] & 2))
			DrawPix = GFX.DrawMosaicPixelMath;
		else
			DrawPix = GFX.DrawMosaicPixelNomath;

		for (uint32 Y = GFX.StartY - MosaicStart; Y <= GFX.EndY; Y += PPU.Mosaic)
		{
			uint32	Y2 = HiresInterlace ? Y * 2 : Y;
			uint32	VOff = LineData[Y + MosaicStart].BG[2].VOffset - 1;
			uint32	HOff = LineData[Y + MosaicStart].BG[2].HOffset;

			Lines = PPU.Mosaic - MosaicStart;
			if (Y + MosaicStart + Lines > GFX.EndY)
				Lines = GFX.EndY - Y - MosaicStart + 1;

			uint32	HOffsetRow = VOff >> Offset2Shift;
			uint32	VOffsetRow = (VOff + VOffOff) >> Offset2Shift;
			uint16	*s, *s1, *s2;

			if (HOffsetRow & 0x20)
			{
				s1 = BPS2;
				s2 = BPS3;
			}
			else
			{
				s1 = BPS0;
				s2 = BPS1;
			}

			s1 += (HOffsetRow & 0x1f) << 5;
			s2 += (HOffsetRow & 0x1f) << 5;
			s = ((VOffsetRow & 0x20) ? BPS2 : BPS0) + ((VOffsetRow & 0x1f) << 5);
			int32	VOffsetOffset = s - s1;

			uint32	Left =  GFX.Clip[bg].Left[clip];
			uint32	Right = GFX.Clip[bg].Right[clip];
			uint32	Offset = Left * PixWidth + (Y + MosaicStart) * GFX.PPL;
			uint32	HScroll = LineData[Y + MosaicStart].BG[bg].HOffset;
			uint32	Width = Right - Left;

			while (Left < Right)
			{
				uint32	VOffset, HOffset;

				if (Left < (8 - (HScroll & 7)))
				{
					// SNES cannot do OPT for leftmost tile column
					VOffset = LineData[Y + MosaicStart].BG[bg].VOffset;
					HOffset = HScroll;
				}
				else
				{
					int HOffTile = (((Left + (HScroll & 7)) - 8) + (HOff & ~7)) >> 3;

					if (BG.OffsetSizeH == 8)
					{
						if (HOffTile > 31)
							s = s2 + (HOffTile & 0x1f);
						else
							s = s1 + HOffTile;
					}
					else
					{
						if (HOffTile > 63)
							s = s2 + ((HOffTile >> 1) & 0x1f);
						else
							s = s1 + (HOffTile >> 1);
					}

					uint16	HCellOffset = READ_WORD(s);
					uint16	VCellOffset;

					if (VOffOff)
						VCellOffset = READ_WORD(s + VOffsetOffset);
					else
					{
						if (HCellOffset & 0x8000)
						{
							VCellOffset = HCellOffset;
							HCellOffset = 0;
						}
						else
							VCellOffset = 0;
					}

					if (VCellOffset & OffsetEnableMask)
						VOffset = VCellOffset + 1;
					else
						VOffset = LineData[Y + MosaicStart].BG[bg].VOffset;

					if (HCellOffset & OffsetEnableMask)
						HOffset = (HCellOffset & ~7) | (HScroll & 7);
					else
						HOffset = HScroll;
				}

				if (HiresInterlace)
					VOffset++;

				uint32	t1, t2;
				int		VirtAlign = (((Y2 + VOffset) & 7) >> (HiresInterlace ? 1 : 0)) << 3;
				int		TilemapRow = (VOffset + Y2) >> OffsetShift;
				BG.InterlaceLine = ((VOffset + Y2) & 1) << 3;

				if ((VOffset + Y2) & 8)
				{
					t1 = 16;
					t2 = 0;
				}
				else
				{
					t1 = 0;
					t2 = 16;
				}

				uint16	*b1, *b2;

				if (TilemapRow & 0x20)
				{
					b1 = SC2;
					b2 = SC3;
				}
				else
				{
					b1 = SC0;
					b2 = SC1;
				}

				b1 += (TilemapRow & 0x1f) << 5;
				b2 += (TilemapRow & 0x1f) << 5;

				uint32	HPos = (HOffset + Left - (Left % PPU.Mosaic)) & OffsetMask;
				uint32	HTile = HPos >> 3;
				uint16	*t;

				if (BG.TileSizeH == 8)
				{
					if (HTile > 31)
						t = b2 + (HTile & 0x1f);
					else
						t = b1 + HTile;
				}
				else
				{
					if (HTile > 63)
						t = b2 + ((HTile >> 1) & 0x1f);
					else
						t = b1 + (HTile >> 1);
				}

				uint32	w = PPU.Mosaic - (Left % PPU.Mosaic);
				if (w > Width)
					w = Width;

				Tile = READ_WORD(t);
				GFX.Z1 = GFX.Z2 = (Tile & 0x2000) ? Zh : Zl;

				if (BG.TileSizeV == 16)
					Tile = TILE_PLUS(Tile, ((Tile & V_FLIP) ? t2 : t1));

				if (BG.TileSizeH == 8)
					DrawPix(Tile, Offset, VirtAlign, HPos & 7, w, Lines);
				else
				{
					if (!(Tile & H_FLIP))
						DrawPix(TILE_PLUS(Tile, (HTile & 1)), Offset, VirtAlign, HPos & 7, w, Lines);
					else
					if (!(Tile & V_FLIP))
						DrawPix(TILE_PLUS(Tile, 1 - (HTile & 1)), Offset, VirtAlign, HPos & 7, w, Lines);
				}

				Left += w;
				Offset += w * PixWidth;
				Width -= w;
			}

			MosaicStart = 0;
		}
	}
}

static inline void DrawBackgroundMode7 (int bg, void (*DrawMath) (uint32, uint32, int), void (*DrawNomath) (uint32, uint32, int), int D)
{
	for (int clip = 0; clip < GFX.Clip[bg].Count; clip++)
	{
		GFX.ClipColors = !(GFX.Clip[bg].DrawMode[clip] & 1);

		if (BG.EnableMath && (GFX.Clip[bg].DrawMode[clip] & 2))
			DrawMath(GFX.Clip[bg].Left[clip], GFX.Clip[bg].Right[clip], D);
		else
			DrawNomath(GFX.Clip[bg].Left[clip], GFX.Clip[bg].Right[clip], D);
	}
}

static inline void DrawBackdrop (void)
{
	uint32	Offset = GFX.StartY * GFX.PPL;
	S9xRemasterSetDraw(RemasterSourceType::Backdrop, 0, 0);

	for (int clip = 0; clip < GFX.Clip[5].Count; clip++)
	{
		GFX.ClipColors = !(GFX.Clip[5].DrawMode[clip] & 1);

		if (BG.EnableMath && (GFX.Clip[5].DrawMode[clip] & 2))
			GFX.DrawBackdropMath(Offset, GFX.Clip[5].Left[clip], GFX.Clip[5].Right[clip]);
		else
			GFX.DrawBackdropNomath(Offset, GFX.Clip[5].Left[clip], GFX.Clip[5].Right[clip]);
	}
}

void S9xReRefresh (void)
{
	// Be careful when calling this function from the thread other than the emulation one...
	// Here it's assumed no drawing occurs from the emulation thread when Settings.Paused is TRUE.
	if (Settings.Paused)
		S9xDeinitUpdate(IPPU.RenderedScreenWidth, IPPU.RenderedScreenHeight);
}

void S9xSetInfoString (const char *string)
{
	if (Settings.InitialInfoStringTimeout > 0)
	{
		GFX.InfoString = string;
		GFX.InfoStringTimeout = Settings.InitialInfoStringTimeout;
		S9xReRefresh();
	}
}

#include "var8x10font.h"
static const int font_width = 8;
static const int font_height = 10;

static inline int CharWidth(uint8 c)
{
	return font_width - var8x10font_kern[c - 32][0] - var8x10font_kern[c - 32][1];
}

static int StringWidth(const char* str)
{
	int length = strlen(str);
	int pixcount = 0;

	if (length > 0)
		pixcount++;

	for (int i = 0; i < length; i++)
	{
		pixcount += (CharWidth(str[i]) - 1);
	}

	return pixcount;
}

static void VariableDisplayChar(int x, int y, uint8 c, bool monospace = false, int overlap = 0)
{
	int cindex = c - 32;
	int crow = cindex >> 4;
	int ccol = cindex & 15;
	int cwidth = font_width - (monospace ? 0 : (var8x10font_kern[cindex][0] + var8x10font_kern[cindex][1]));

	int	line = crow * font_height;
	int	offset = ccol * font_width + (monospace ? 0 : var8x10font_kern[cindex][0]);
	int scale = IPPU.RenderedScreenWidth / SNES_WIDTH;

	uint16* s = GFX.Screen + y * GFX.RealPPL + x * scale;

	for (int h = 0; h < font_height; h++, line++, s += GFX.RealPPL - cwidth * scale)
	{
		for (int w = 0; w < cwidth; w++, s++)
		{
			if (var8x10font[line][offset + w] == '#')
				*s = Settings.DisplayColor;
			else if (var8x10font[line][offset + w] == '.')
				*s = 0x0000;
			//            else if (!monospace && w >= overlap)
			//                *s = (*s & 0xf7de) >> 1;
			//                *s = (*s & 0xe79c) >> 2;

			if (scale > 1)
			{
				s[1] = s[0];
				s++;
			}
		}
	}
}

void S9xVariableDisplayString(const char* string, int linesFromBottom,	int pixelsFromLeft, bool allowWrap, int type)
{
	if (GFX.ScreenBuffer.empty() || IPPU.RenderedScreenWidth == 0)
		return;

	bool monospace = true;
	if (type == S9X_NO_INFO)
	{
		if (linesFromBottom <= 0)
			linesFromBottom = 1;

		if (linesFromBottom >= 5 && !Settings.DisplayPressedKeys)
		{
			if (!Settings.DisplayPressedKeys)
				linesFromBottom -= 3;
			else
				linesFromBottom -= 1;
		}

		if (pixelsFromLeft > 128)
			pixelsFromLeft = SNES_WIDTH - StringWidth(string);

		monospace = false;
	}

	int min_lines = 1;
	std::string msg(string);
	for (auto& c : msg)
		if (c == '\n')
			min_lines++;
	if (min_lines > linesFromBottom)
		linesFromBottom = min_lines;

	int dst_x = pixelsFromLeft;
	int dst_y = IPPU.RenderedScreenHeight - (font_height)*linesFromBottom;
	int len = strlen(string);

	if (IPPU.RenderedScreenHeight % 224 && !Settings.ShowOverscan)
		dst_y -= 8;
	else if (Settings.ShowOverscan)
		dst_y += 8;

	int overlap = 0;

	for (int i = 0; i < len; i++)
	{
		int cindex = (uint8)string[i] - 32;
		int char_width = font_width - (monospace ? 1 : (var8x10font_kern[cindex][0] + var8x10font_kern[cindex][1]));

		if (dst_x + char_width > SNES_WIDTH || string[i] == '\n')
		{
			if (!allowWrap)
				break;

			linesFromBottom--;
			dst_y = IPPU.RenderedScreenHeight - font_height * linesFromBottom;
			dst_x = pixelsFromLeft;

			if (dst_y >= IPPU.RenderedScreenHeight)
				break;
		}

		if (string[i] == '\n')
			continue;

		VariableDisplayChar(dst_x, dst_y, string[i], monospace, overlap);

		dst_x += char_width - 1;
		overlap = 1;
	}
}

static void DisplayStringFromBottom(const char* string, int linesFromBottom, int pixelsFromLeft, bool allowWrap)
{
	if (S9xCustomDisplayString)
	{
		S9xCustomDisplayString(string, linesFromBottom, pixelsFromLeft, allowWrap, S9X_NO_INFO);
		return;
	}

	S9xVariableDisplayString(string, linesFromBottom, pixelsFromLeft, allowWrap, S9X_NO_INFO);
}

static void S9xDisplayStringType(const char* string, int linesFromBottom, int pixelsFromLeft, bool allowWrap, int type)
{
	if (S9xCustomDisplayString)
	{
		S9xCustomDisplayString(string, linesFromBottom, pixelsFromLeft, allowWrap, type);
		return;
	}

	S9xVariableDisplayString(string, linesFromBottom, pixelsFromLeft, allowWrap, type);
}

static void DisplayTime (void)
{
	char string[10];

	time_t rawtime;
	struct tm *timeinfo;

	time (&rawtime);
	timeinfo = localtime(&rawtime);

	sprintf(string, "%02u:%02u", timeinfo->tm_hour, timeinfo->tm_min);
	S9xDisplayString(string, 0, 0, false);
}

static void DisplayFrameRate (void)
{
	char	string[10];
	static uint32 lastFrameCount = 0, calcFps = 0;
	static time_t lastTime = time(NULL);

	time_t currTime = time(NULL);
	if (lastTime != currTime) {
		if (lastFrameCount < IPPU.TotalEmulatedFrames) {
			calcFps = (IPPU.TotalEmulatedFrames - lastFrameCount) / (uint32)(currTime - lastTime);
		}
		lastTime = currTime;
		lastFrameCount = IPPU.TotalEmulatedFrames;
	}
	sprintf(string, "%u fps", calcFps);
	S9xDisplayString(string, 2, IPPU.RenderedScreenWidth - (font_width - 1) * strlen(string) - 1, false);

#ifdef DEBUGGER
	const int	len = 8;
	sprintf(string, "%02d/%02d %02d", (int) IPPU.DisplayedRenderedFrameCount, (int) Memory.ROMFramesPerSecond, (int) IPPU.FrameCount);
#else
	const int	len = 5;
	sprintf(string, "%02d/%02d",      (int) IPPU.DisplayedRenderedFrameCount, (int) Memory.ROMFramesPerSecond);
#endif

	S9xDisplayString(string, 1, IPPU.RenderedScreenWidth - (font_width - 1) * len - 1, false);
}

static void DisplayPressedKeys (void)
{
	static unsigned char	KeyMap[]   = { '0', '1', '2', 'R', 'L', 'X', 'A', 225, 224, 227, 226, 'S', 's', 'Y', 'B' };
	static int		KeyOrder[] = { 8, 10, 7, 9, 0, 6, 14, 13, 5, 1, 4, 3, 2, 11, 12 }; // < ^ > v   A B Y X  L R  S s

	enum controllers	controller;
    int					line = Settings.DisplayMovieFrame && S9xMovieActive() ? 2 : 1;
	int8				ids[4];
	char				string[255];

	for (int port = 0; port < 2; port++)
	{
		S9xGetController(port, &controller, &ids[0], &ids[1], &ids[2], &ids[3]);

		switch (controller)
		{
			case CTL_MOUSE:
			{
				uint8 buf[5];
				if (!MovieGetMouse(port, buf))
					break;
				int16 x = READ_WORD(buf);
				int16 y = READ_WORD(buf + 2);
				uint8 buttons = buf[4];
				sprintf(string, "#%d %d: (%03d,%03d) %c%c", port + 1, ids[0] + 1, x, y,
						(buttons & 0x40) ? 'L' : ' ', (buttons & 0x80) ? 'R' : ' ');
				S9xDisplayStringType(string, line++, 1, false, S9X_PRESSED_KEYS_INFO);
				break;
			}

			case CTL_SUPERSCOPE:
			{
				uint8 buf[6];
				if (!MovieGetScope(port, buf))
					break;
				int16 x = READ_WORD(buf);
				int16 y = READ_WORD(buf + 2);
				uint8 buttons = buf[4];
				sprintf(string, "#%d %d: (%03d,%03d) %c%c%c%c", port + 1, ids[0] + 1, x, y,
						(buttons & 0x80) ? 'F' : ' ', (buttons & 0x40) ? 'C' : ' ',
						(buttons & 0x20) ? 'T' : ' ', (buttons & 0x10) ? 'P' : ' ');
				S9xDisplayStringType(string, line++, 1, false, S9X_PRESSED_KEYS_INFO);
				break;
			}

			case CTL_JUSTIFIER:
			{
				uint8 buf[11];
				if (!MovieGetJustifier(port, buf))
					break;
				int16 x1 = READ_WORD(buf);
				int16 x2 = READ_WORD(buf + 2);
				int16 y1 = READ_WORD(buf + 4);
				int16 y2 = READ_WORD(buf + 6);
				uint8 buttons = buf[8];
				bool8 offscreen1 = buf[9];
				bool8 offscreen2 = buf[10];
				sprintf(string, "#%d %d: (%03d,%03d) %c%c%c / (%03d,%03d) %c%c%c", port + 1, ids[0] + 1,
						x1, y1, (buttons & 0x80) ? 'T' : ' ', (buttons & 0x20) ? 'S' : ' ', offscreen1 ? 'O' : ' ',
						x2, y2, (buttons & 0x40) ? 'T' : ' ', (buttons & 0x10) ? 'S' : ' ', offscreen2 ? 'O' : ' ');
				S9xDisplayStringType(string, line++, 1, false, S9X_PRESSED_KEYS_INFO);
				break;
			}

			case CTL_JOYPAD:
			{
				sprintf(string, "#%d %d:                  ", port + 1, ids[0] + 1);
				uint16 pad = MovieGetJoypad(ids[0]);
				for (int i = 0; i < 15; i++)
				{
					int j = KeyOrder[i];
					int mask = (1 << (j + 1));
					string[6 + i]= (pad & mask) ? KeyMap[j] : ' ';
				}

				S9xDisplayStringType(string, line++, 1, false, S9X_PRESSED_KEYS_INFO);
				break;
			}

			case CTL_MP5:
			{
				for (int n = 0; n < 4; n++)
				{
					if (ids[n] != -1)
					{
						sprintf(string, "#%d %d:                  ", port + 1, ids[n] + 1);
						uint16 pad = MovieGetJoypad(ids[n]);
						for (int i = 0; i < 15; i++)
						{
							int j = KeyOrder[i];
							int mask = (1 << (j + 1));
							string[6 + i]= (pad & mask) ? KeyMap[j] : ' ';
						}

						S9xDisplayStringType(string, line++, 1, false, S9X_PRESSED_KEYS_INFO);
					}
				}

				break;
			}

			case CTL_MACSRIFLE:
			{
				/*
				uint8 buf[6], *p = buf;
				MovieGetScope(port, buf);
				int16 x = READ_WORD(p);
				int16 y = READ_WORD(p + 2);
				uint8 buttons = buf[4];
				sprintf(string, "#%d %d: (%03d,%03d) %c%c%c%c", port, ids[0], x, y,
						(buttons & 0x80) ? 'F' : ' ', (buttons & 0x40) ? 'C' : ' ',
						(buttons & 0x20) ? 'T' : ' ', (buttons & 0x10) ? 'P' : ' ');
				S9xDisplayString(string, line++, 1, false);
				*/
				break;
			}

			case CTL_NONE:
			{
				// Display Nothing
				break;
			}
		}
	}
}

static void DisplayWatchedAddresses (void)
{
	for (unsigned int i = 0; i < sizeof(watches) / sizeof(watches[0]); i++)
	{
		if (!watches[i].on)
			break;

		int32	displayNumber = 0;
		char	buf[64];

		for (int r = 0; r < watches[i].size; r++)
			displayNumber += (Cheat.CWatchRAM[(watches[i].address - 0x7E0000) + r]) << (8 * r);

		if (watches[i].format == 1)
			sprintf(buf, "%s,%du = %u", watches[i].desc, watches[i].size, (unsigned int) displayNumber);
		else
		if (watches[i].format == 3)
			sprintf(buf, "%s,%dx = %X", watches[i].desc, watches[i].size, (unsigned int) displayNumber);
		else // signed
		{
			if (watches[i].size == 1)
				displayNumber = (int32) ((int8)  displayNumber);
			else if (watches[i].size == 2)
				displayNumber = (int32) ((int16) displayNumber);
			else if (watches[i].size == 3)
				if (displayNumber >= 8388608)
					displayNumber -= 16777216;

			sprintf(buf, "%s,%ds = %d", watches[i].desc, watches[i].size, (int) displayNumber);
		}

		S9xDisplayString(buf, 6 + i, 1, false);
	}
}

void S9xDisplayMessages (uint16 *screen, int ppl, int width, int height, int scale)
{
	if (Settings.DisplayTime)
		DisplayTime();

	if (Settings.DisplayFrameRate)
		DisplayFrameRate();

	if (Settings.DisplayWatchedAddresses)
		DisplayWatchedAddresses();

	if (Settings.DisplayPressedKeys)
		DisplayPressedKeys();

	if (Settings.DisplayMovieFrame && S9xMovieActive())
		S9xDisplayString(GFX.FrameDisplayString, 1, 1, false);

	if (!GFX.InfoString.empty())
		S9xDisplayString(GFX.InfoString.c_str(), 5, 1, true);
}

static uint16 get_crosshair_color (uint8 color)
{
	switch (color & 15)
	{
		case  0: return (BUILD_PIXEL( 0,  0,  0)); // transparent, shouldn't be used
		case  1: return (BUILD_PIXEL( 0,  0,  0)); // Black
		case  2: return (BUILD_PIXEL( 8,  8,  8)); // 25Grey
		case  3: return (BUILD_PIXEL(16, 16, 16)); // 50Grey
		case  4: return (BUILD_PIXEL(23, 23, 23)); // 75Grey
		case  5: return (BUILD_PIXEL(31, 31, 31)); // White
		case  6: return (BUILD_PIXEL(31,  0,  0)); // Red
		case  7: return (BUILD_PIXEL(31, 16,  0)); // Orange
		case  8: return (BUILD_PIXEL(31, 31,  0)); // Yellow
		case  9: return (BUILD_PIXEL( 0, 31,  0)); // Green
		case 10: return (BUILD_PIXEL( 0, 31, 31)); // Cyan
		case 11: return (BUILD_PIXEL( 0, 23, 31)); // Sky
		case 12: return (BUILD_PIXEL( 0,  0, 31)); // Blue
		case 13: return (BUILD_PIXEL(23,  0, 31)); // Violet
		case 14: return (BUILD_PIXEL(31,  0, 31)); // Magenta
		case 15: return (BUILD_PIXEL(31,  0, 16)); // Purple
	}

	return (0);
}

void S9xDrawCrosshair (const char *crosshair, uint8 fgcolor, uint8 bgcolor, int16 x, int16 y)
{
	if (!crosshair)
		return;

	int16	r, rx = 1, c, cx = 1, W = SNES_WIDTH, H = PPU.ScreenHeight;
	uint16	fg, bg;

	x -= 7;
	y -= 7;

	if (IPPU.DoubleWidthPixels)  { cx = 2; x *= 2; W *= 2; }
	if (IPPU.DoubleHeightPixels) { rx = 2; y *= 2; H *= 2; }

	fg = get_crosshair_color(fgcolor);
	bg = get_crosshair_color(bgcolor);

	uint16	*s = GFX.Screen + y * (int32)GFX.RealPPL + x;

	for (r = 0; r < 15 * rx; r++, s += GFX.RealPPL - 15 * cx)
	{
		if (y + r < 0)
		{
			s += 15 * cx;
			continue;
		}

		if (y + r >= H)
			break;

		for (c = 0; c < 15 * cx; c++, s++)
		{
			if (x + c < 0 || s < GFX.Screen)
				continue;

			if (x + c >= W)
			{
				s += 15 * cx - c;
				break;
			}

			uint8	p = crosshair[(r / rx) * 15 + (c / cx)];

			if (p == '#' && fgcolor)
				*s = (fgcolor & 0x10) ? COLOR_ADD::fn1_2(fg, *s) : fg;
			else
			if (p == '.' && bgcolor)
				*s = (bgcolor & 0x10) ? COLOR_ADD::fn1_2(*s, bg) : bg;
		}
	}
}
