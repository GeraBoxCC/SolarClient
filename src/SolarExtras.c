#include "SolarExtras.h"
#include "Bitmap.h"
#include "Block.h"
#include "Camera.h"
#include "Constants.h"
#include "Drawer2D.h"
#include "Entity.h"
#include "Event.h"
#include "ExtMath.h"
#include "Funcs.h"
#include "Game.h"
#include "Graphics.h"
#include "Http.h"
#include "PackedCol.h"
#include "Platform.h"
#include "Stream.h"
#include "TexturePack.h"
#include "World.h"

/*########################################################################################################################*
*-------------------------------------------------------Caras de jugadores------------------------------------------------*
*#########################################################################################################################*/
#define FACES_MAX        192
#define FACES_ACTIVE_MAX 4
#define FACES_MAX_SIZE   256

enum FaceState { FACE_NONE, FACE_LOADING, FACE_READY, FACE_FAILED };

static struct FaceEntry {
	int state, reqID;
	struct Bitmap bmp;
	cc_string name;
	char nameBuffer[20];
} faces[FACES_MAX];
static int facesCount, facesActive;

cc_bool Faces_ValidName(const cc_string* name) {
	int i, dots = 0;
	char c;
	if (name->length < 1 || name->length > 16) return false;

	for (i = 0; i < name->length; i++)
	{
		c = name->buffer[i];
		if (c == '.') { dots++; continue; }
		if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_') continue;
		return false;
	}
	return dots < name->length; /* ".." no se puede buscar */
}

static struct FaceEntry* Faces_Find(const cc_string* name) {
	int i;
	for (i = 0; i < facesCount; i++)
	{
		if (String_CaselessEquals(&faces[i].name, name)) return &faces[i];
	}
	return NULL;
}

static void Faces_Start(struct FaceEntry* f) {
	cc_string url; char urlBuffer[MAX_URL_LEN];
	String_InitArray(url, urlBuffer);
	String_Format1(&url, "https://classicube.net/face/%s.png", &f->name);

	f->reqID = Http_AsyncGetData(&url, 0);
	f->state = FACE_LOADING;
	facesActive++;
}

struct Bitmap* Faces_Get(const cc_string* name) {
	struct FaceEntry* f;
	if (!Faces_ValidName(name)) return NULL;

	f = Faces_Find(name);
	if (!f) {
		if (facesCount >= FACES_MAX) return NULL;

		f = &faces[facesCount++];
		String_InitArray(f->name, f->nameBuffer);
		String_Copy(&f->name, name);
		f->state = FACE_NONE;
	}

	if (f->state == FACE_NONE && facesActive < FACES_ACTIVE_MAX) Faces_Start(f);
	return f->state == FACE_READY ? &f->bmp : NULL;
}

cc_bool Faces_Poll(void) {
	struct HttpRequest item;
	struct Stream mem;
	struct FaceEntry* f;
	cc_bool changed = false;
	int i;

	for (i = 0; i < facesCount; i++)
	{
		f = &faces[i];
		if (f->state != FACE_LOADING) continue;
		if (!Http_GetResult(f->reqID, &item)) continue;

		facesActive--;
		f->state = FACE_FAILED;

		if (item.success && item.size > 0) {
			Stream_ReadonlyMemory(&mem, item.data, item.size);

			if (Png_Decode(&f->bmp, &mem) == 0 && f->bmp.width <= FACES_MAX_SIZE && f->bmp.height <= FACES_MAX_SIZE) {
				f->state = FACE_READY;
				changed  = true;
			} else {
				Mem_Free(f->bmp.scan0);
				f->bmp.scan0 = NULL;
			}
		}
		HttpRequest_Free(&item);
	}

	/* las que estaban esperando para descargarse */
	for (i = 0; i < facesCount && facesActive < FACES_ACTIVE_MAX; i++)
	{
		if (faces[i].state == FACE_NONE) Faces_Start(&faces[i]);
	}
	return changed;
}

void Faces_Draw(struct Context2D* ctx, const struct Bitmap* face, int x, int y, int size) {
	BitmapCol* dstRow;
	BitmapCol* srcRow;
	BitmapCol c;
	int ix, iy, sx, sy, dx, dy, x0, x1, y0, y1, r, g, b, a, n;

	for (iy = 0; iy < size; iy++)
	{
		dy = y + iy;
		if (dy < 0 || dy >= ctx->height) continue;

		dstRow = Bitmap_GetRow(&ctx->bmp, dy);
		y0 = iy * face->height / size;
		y1 = (iy + 1) * face->height / size;
		if (y1 <= y0) y1 = y0 + 1;

		for (ix = 0; ix < size; ix++)
		{
			dx = x + ix;
			if (dx < 0 || dx >= ctx->width) continue;

			x0 = ix * face->width / size;
			x1 = (ix + 1) * face->width / size;
			if (x1 <= x0) x1 = x0 + 1;

			/* promedio de los pixeles de la zona (si se amplia, es un solo pixel y queda nitido) */
			r = 0; g = 0; b = 0; a = 0; n = 0;
			for (sy = y0; sy < y1 && sy < face->height; sy++)
			{
				srcRow = Bitmap_GetRow((struct Bitmap*)face, sy);
				for (sx = x0; sx < x1 && sx < face->width; sx++)
				{
					c = srcRow[sx];
					r += BitmapCol_R(c); g += BitmapCol_G(c); b += BitmapCol_B(c); a += BitmapCol_A(c);
					n++;
				}
			}
			if (!n || a / n < 128) continue;
			dstRow[dx] = BitmapCol_Make(r / n, g / n, b / n, 255);
		}
	}
}


/*########################################################################################################################*
*---------------------------------------------------------Render 2.5D-----------------------------------------------------*
*#########################################################################################################################*/
/* Dibujo del mundo como en el Doom/Wolfenstein clasicos: se lanza un rayo por cada columna de la pantalla */
/* sobre el nivel donde esta el jugador (el de sus pies y el de su cabeza), y se dibujan las paredes, el  */
/* piso y el techo con las texturas de los bloques. No hay mirar arriba/abajo "real", solo se desplaza el  */
/* horizonte, como en Doom. */
cc_bool Render25D_Enabled;

#define R25_MAX_QUADS    24000
#define R25_MAX_VERTS    40000
#define R25_WALL_HEIGHT  2      /* altura de las paredes, en bloques (lo que mide un jugador) */
#define R25_COL_STEP     2      /* ancho en pixeles de cada columna de pared */
#define R25_ROW_STEP     2      /* alto en pixeles de cada fila de piso o techo */

struct R25Quad { struct VertexTextured v[4]; int atlas; };

static struct R25Quad* r25Spans;
static struct R25Quad* r25Walls;
static struct VertexTextured* r25Verts;
static float* r25ColDepth;
static int r25SpanCount, r25WallCount, r25Cols;
static GfxResourceID r25Vb;
static cc_bool r25Events;

static void R25_ContextLost(void* obj) { Gfx_DeleteDynamicVb(&r25Vb); }

static cc_bool R25_Init(int cols) {
	if (!r25Events) {
		Event_Register_(&GfxEvents.ContextLost, NULL, R25_ContextLost);
		r25Events = true;
	}
	if (!r25Spans) r25Spans = (struct R25Quad*)Mem_TryAlloc(R25_MAX_QUADS, sizeof(struct R25Quad));
	if (!r25Walls) r25Walls = (struct R25Quad*)Mem_TryAlloc(R25_MAX_QUADS, sizeof(struct R25Quad));
	if (!r25Verts) r25Verts = (struct VertexTextured*)Mem_TryAlloc(R25_MAX_VERTS, sizeof(struct VertexTextured));
	if (!r25Spans || !r25Walls || !r25Verts) return false;

	if (cols > r25Cols) {
		Mem_Free(r25ColDepth);
		r25ColDepth = (float*)Mem_TryAlloc(cols, sizeof(float));
		r25Cols     = r25ColDepth ? cols : 0;
		if (!r25ColDepth) return false;
	}
	if (!r25Vb) r25Vb = Gfx_CreateDynamicVb(VERTEX_FORMAT_TEXTURED, R25_MAX_VERTS);
	return r25Vb != 0;
}

static void R25_Add(struct R25Quad* arr, int* count, int atlas, PackedCol col,
					float x1, float y1, float x2, float y2,
					float uTL, float vTL, float uTR, float vTR,
					float uBL, float vBL, float uBR, float vBR) {
	struct R25Quad* q;
	struct VertexTextured* v;
	if (*count >= R25_MAX_QUADS) return;

	q = &arr[(*count)++];
	q->atlas = atlas;
	v = q->v;
	v[0].x = x1; v[0].y = y1; v[0].z = 0.0f; v[0].Col = col; v[0].U = uTL; v[0].V = vTL;
	v[1].x = x2; v[1].y = y1; v[1].z = 0.0f; v[1].Col = col; v[1].U = uTR; v[1].V = vTR;
	v[2].x = x2; v[2].y = y2; v[2].z = 0.0f; v[2].Col = col; v[2].U = uBR; v[2].V = vBR;
	v[3].x = x1; v[3].y = y2; v[3].z = 0.0f; v[3].Col = col; v[3].U = uBL; v[3].V = vBL;
}

static void R25_DrawVerts(int atlas, int count) {
	Atlas1D_Bind(atlas);
	Gfx_SetDynamicVbData(r25Vb, r25Verts, count);
	Gfx_SetVertexFormat(VERTEX_FORMAT_TEXTURED);
	Gfx_BindDynamicVb(r25Vb);
	Gfx_DrawVb_IndexedTris(count);
}

/* Dibuja todos los cuadrados, agrupados por atlas de texturas */
static void R25_Flush(struct R25Quad* arr, int count) {
	int a, i, n;

	for (a = 0; a < Atlas1D.Count; a++)
	{
		n = 0;
		for (i = 0; i < count; i++)
		{
			if (arr[i].atlas != a) continue;

			Mem_Copy(&r25Verts[n], arr[i].v, 4 * sizeof(struct VertexTextured));
			n += 4;
			if (n + 4 > R25_MAX_VERTS) { R25_DrawVerts(a, n); n = 0; }
		}
		if (n) R25_DrawVerts(a, n);
	}
}

/* Una pared o piso: cualquier bloque que bloquee el paso */
static CC_INLINE cc_bool R25_IsWall(BlockID b) {
	return b != BLOCK_AIR && Blocks.Collide[b] == COLLIDE_SOLID;
}

static BlockID R25_GetBlock(int x, int y, int z) {
	if (!World_Contains(x, y, z)) return BLOCK_AIR;
	return World_GetBlock(x, y, z);
}

static PackedCol R25_Shade(float brightness) {
	int v;
	if (brightness < 0.0f) brightness = 0.0f;
	if (brightness > 1.0f) brightness = 1.0f;

	v = (int)(brightness * 255.0f);
	return PackedCol_Make(v, v, v, 255);
}

/* Piso o techo: una fila de la pantalla es una linea recta en el mundo, asi que cada celda */
/* que cruza se dibuja como un cuadrado con su textura */
static void R25_DrawRow(float y1, float y2, int w, float depth, float eyeX, float eyeZ, 
						float dirX, float dirZ, float rightX, float rightZ, float focal,
						int blockY, int face, float maxDist) {
	float halfW = w * 0.5f;
	float lat0 = -halfW / focal, lat1 = halfW / focal;
	float x0 = eyeX + dirX * depth + rightX * depth * lat0;
	float z0 = eyeZ + dirZ * depth + rightZ * depth * lat0;
	float dX = rightX * depth * (lat1 - lat0);
	float dZ = rightZ * depth * (lat1 - lat0);
	float s = 0.0f, sNext, tx, tz, fx, fz, fx2, fz2;
	float u1, v1, u2, v2;
	TextureRec rec;
	BlockID b;
	int cx = Math_Floor(x0), cz = Math_Floor(z0);
	int atlas, guard;
	PackedCol col = R25_Shade(1.15f - depth / maxDist);

	for (guard = 0; s < 1.0f && guard < 600; guard++)
	{
		tx = 2.0f; tz = 2.0f;
		if (dX > 0.0f)      tx = ((cx + 1) - x0) / dX;
		else if (dX < 0.0f) tx = (cx - x0) / dX;
		if (dZ > 0.0f)      tz = ((cz + 1) - z0) / dZ;
		else if (dZ < 0.0f) tz = (cz - z0) / dZ;

		sNext = min(min(tx, tz), 1.0f);
		if (sNext <= s) sNext = s + 0.0005f;

		b = R25_GetBlock(cx, blockY, cz);
		if (R25_IsWall(b) && sNext > s) {
			rec = Atlas1D_TexRec(Block_Tex(b, face), 1, &atlas);

			fx  = (x0 + dX * s)     - cx; fz  = (z0 + dZ * s)     - cz;
			fx2 = (x0 + dX * sNext) - cx; fz2 = (z0 + dZ * sNext) - cz;
			fx  = min(max(fx,  0.002f), 0.998f); fz  = min(max(fz,  0.002f), 0.998f);
			fx2 = min(max(fx2, 0.002f), 0.998f); fz2 = min(max(fz2, 0.002f), 0.998f);

			u1 = rec.u1 + (rec.u2 - rec.u1) * fx;  v1 = rec.v1 + (rec.v2 - rec.v1) * fz;
			u2 = rec.u1 + (rec.u2 - rec.u1) * fx2; v2 = rec.v1 + (rec.v2 - rec.v1) * fz2;

			R25_Add(r25Spans, &r25SpanCount, atlas, col, w * s, y1, w * sNext, y2,
					u1, v1, u2, v2, u1, v1, u2, v2);
		}

		s = sNext;
		if (tx <= tz) { cx += dX > 0.0f ? 1 : -1; }
		else          { cz += dZ > 0.0f ? 1 : -1; }
	}
}

void Render25D_Frame(float delta, float t) {
	struct Entity* p = &Entities.CurPlayer->Base;
	int w = Game.Width, h = Game.Height;
	Vec3 eye;
	float yaw, pitch, dirX, dirZ, rightX, rightZ, focal, tanHalf, halfW, horizon, eyeH;
	float rowDepth, y, maxDist;
	int floorY, x, row, cols, i;
	TextureRec rec;
	PackedCol skyCol, fogCol;

	if (w < 16 || h < 16 || World.Blocks == NULL) return;
	cols = w / R25_COL_STEP + 2;
	if (!R25_Init(cols)) { Render25D_Enabled = false; return; }

	eye   = Entity_GetEyePosition(p);
	yaw   = p->Yaw   * MATH_DEG2RAD;
	pitch = p->Pitch * MATH_DEG2RAD;
	dirX  =  Math_SinF(yaw);  dirZ  = -Math_CosF(yaw);
	rightX = Math_CosF(yaw);  rightZ =  Math_SinF(yaw);

	tanHalf = Math_SinF(Camera.Fov * 0.5f * MATH_DEG2RAD) / Math_CosF(Camera.Fov * 0.5f * MATH_DEG2RAD);
	focal   = (h * 0.5f) / tanHalf;
	halfW   = w * 0.5f;

	floorY  = Math_Floor(p->Position.y + 0.01f);
	eyeH    = eye.y - floorY;
	horizon = h * 0.5f - (Math_SinF(pitch) / Math_CosF(pitch)) * focal;
	if (horizon < -h) horizon = (float)-h;
	if (horizon >  2 * h) horizon = (float)(2 * h);

	maxDist = (float)min(Game_ViewDistance, 32);
	if (maxDist < 8.0f) maxDist = 8.0f;

	r25SpanCount = 0;
	r25WallCount = 0;

	Gfx_Begin2D(w, h);
	Gfx_SetAlphaBlending(false);
	Gfx_SetAlphaTest(true);

	/* fondo: cielo arriba, y el color de la niebla hacia abajo */
	skyCol = Env.SkyCol;
	fogCol = Env.FogCol;
	Gfx_SetVertexFormat(VERTEX_FORMAT_COLOURED);
	Gfx_Draw2DGradient(0, 0, w, (int)min(max(horizon, 0.0f), (float)h) + 1, skyCol, fogCol);
	if (horizon < h) Gfx_Draw2DGradient(0, (int)max(horizon, 0.0f), w, h - (int)max(horizon, 0.0f), fogCol, PackedCol_Scale(fogCol, 0.55f));

	/* piso (filas por debajo del horizonte) */
	for (row = (int)horizon + 2; row < h; row += R25_ROW_STEP)
	{
		y = row + R25_ROW_STEP * 0.5f - horizon;
		if (y <= 0.5f) continue;
		rowDepth = focal * eyeH / y;
		if (rowDepth > maxDist) continue;

		R25_DrawRow((float)row, (float)(row + R25_ROW_STEP), w, rowDepth, eye.x, eye.z,
					dirX, dirZ, rightX, rightZ, focal, floorY - 1, FACE_YMAX, maxDist);
	}
	/* techo (filas por encima del horizonte) */
	for (row = (int)horizon - 2 - R25_ROW_STEP; row >= 0; row -= R25_ROW_STEP)
	{
		y = horizon - (row + R25_ROW_STEP * 0.5f);
		if (y <= 0.5f) continue;
		rowDepth = focal * (R25_WALL_HEIGHT - eyeH) / y;
		if (rowDepth > maxDist || rowDepth <= 0.0f) continue;

		R25_DrawRow((float)row, (float)(row + R25_ROW_STEP), w, rowDepth, eye.x, eye.z,
					dirX, dirZ, rightX, rightZ, focal, floorY + R25_WALL_HEIGHT, FACE_YMIN, maxDist);
	}

	/* paredes: un rayo por columna */
	for (x = 0, i = 0; x < w; x += R25_COL_STEP, i++)
	{
		float lat  = (x + R25_COL_STEP * 0.5f - halfW) / focal;
		float rdX  = dirX + rightX * lat, rdZ = dirZ + rightZ * lat;
		float deltaX = rdX == 0.0f ? 1e30f : Math_AbsF(1.0f / rdX);
		float deltaZ = rdZ == 0.0f ? 1e30f : Math_AbsF(1.0f / rdZ);
		int mapX = Math_Floor(eye.x), mapZ = Math_Floor(eye.z);
		int stepX = rdX < 0.0f ? -1 : 1, stepZ = rdZ < 0.0f ? -1 : 1;
		float sideX = rdX < 0.0f ? (eye.x - mapX) * deltaX : (mapX + 1.0f - eye.x) * deltaX;
		float sideZ = rdZ < 0.0f ? (eye.z - mapZ) * deltaZ : (mapZ + 1.0f - eye.z) * deltaZ;
		int side = 0, steps;
		float dist = 0.0f;
		BlockID lower = BLOCK_AIR, upper = BLOCK_AIR;
		cc_bool hit = false;

		r25ColDepth[i] = 1e30f;
		for (steps = 0; steps < 200; steps++)
		{
			if (sideX < sideZ) { dist = sideX; sideX += deltaX; mapX += stepX; side = 0; }
			else               { dist = sideZ; sideZ += deltaZ; mapZ += stepZ; side = 1; }
			if (dist > maxDist) break;
			if (!World_Contains(mapX, 0, mapZ)) break;

			lower = R25_GetBlock(mapX, floorY, mapZ);
			upper = R25_GetBlock(mapX, floorY + 1, mapZ);
			if (R25_IsWall(lower) || R25_IsWall(upper)) { hit = true; break; }
		}
		if (!hit || dist < 0.01f) continue;
		r25ColDepth[i] = dist;

		{
			float hitX = eye.x + rdX * dist, hitZ = eye.z + rdZ * dist;
			float wallU = side == 0 ? hitZ - Math_Floor(hitZ) : hitX - Math_Floor(hitX);
			float yBot = horizon + focal * eyeH / dist;
			float yMid = horizon - focal * (1.0f - eyeH) / dist;
			float yTop = horizon - focal * (R25_WALL_HEIGHT - eyeH) / dist;
			int face = side == 0 ? (stepX > 0 ? FACE_XMIN : FACE_XMAX) : (stepZ > 0 ? FACE_ZMIN : FACE_ZMAX);
			float shade = (side == 0 ? 0.82f : 1.0f) * (1.15f - dist / maxDist);
			PackedCol col = R25_Shade(shade);
			int atlas;
			float u;

			if ((side == 0 && stepX > 0) || (side == 1 && stepZ < 0)) wallU = 1.0f - wallU;
			wallU = min(max(wallU, 0.002f), 0.998f);

			if (R25_IsWall(lower)) {
				rec = Atlas1D_TexRec(Block_Tex(lower, face), 1, &atlas);
				u = rec.u1 + (rec.u2 - rec.u1) * wallU;
				R25_Add(r25Walls, &r25WallCount, atlas, col, (float)x, yMid, (float)(x + R25_COL_STEP), yBot,
						u, rec.v1, u, rec.v1, u, rec.v2, u, rec.v2);
			}
			if (R25_IsWall(upper)) {
				rec = Atlas1D_TexRec(Block_Tex(upper, face), 1, &atlas);
				u = rec.u1 + (rec.u2 - rec.u1) * wallU;
				R25_Add(r25Walls, &r25WallCount, atlas, col, (float)x, yTop, (float)(x + R25_COL_STEP), yMid,
						u, rec.v1, u, rec.v1, u, rec.v2, u, rec.v2);
			}
		}
	}

	R25_Flush(r25Spans, r25SpanCount);
	R25_Flush(r25Walls, r25WallCount);

	/* otros jugadores y entidades: figuras planas, ocultas si hay una pared adelante */
	Gfx_SetAlphaBlending(true);
	Gfx_SetVertexFormat(VERTEX_FORMAT_COLOURED);
	for (i = 0; i < ENTITIES_MAX_COUNT; i++)
	{
		struct Entity* e = Entities.List[i];
		float relX, relZ, depth, lateral, sx, sw, yFeet, sh;
		int col;
		if (!e || e == p) continue;

		relX = e->Position.x - eye.x; relZ = e->Position.z - eye.z;
		depth   = relX * dirX + relZ * dirZ;
		lateral = relX * rightX + relZ * rightZ;
		if (depth < 0.3f || depth > maxDist) continue;

		sx = halfW + focal * lateral / depth;
		col = (int)(sx / R25_COL_STEP);
		if (col >= 0 && col < r25Cols && r25ColDepth[col] < depth) continue;

		sw    = focal * 0.6f / depth;
		sh    = focal * 1.8f / depth;
		yFeet = horizon + focal * (eyeH - (e->Position.y - floorY)) / depth;
		Gfx_Draw2DFlat((int)(sx - sw * 0.5f), (int)(yFeet - sh), (int)max(sw, 2.0f), (int)max(sh, 2.0f),
						PackedCol_Make(230, 120, 60, 255));
	}

	Gfx_SetAlphaTest(false);
	Gfx_End2D();
}