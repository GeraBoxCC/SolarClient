#include "Menus.h"
#include "SolarExtras.h"
#include "LWeb.h"
#include "Widgets.h"
#include "Game.h"
#include "Event.h"
#include "Platform.h"
#include "Inventory.h"
#include "Drawer2D.h"
#include "Graphics.h"
#include "Funcs.h"
#include "Model.h"
#include "Generator.h"
#include "Server.h"
#include "Chat.h"
#include "ExtMath.h"
#include "Window.h"
#include "Camera.h"
#include "Http.h"
#include "Block.h"
#include "World.h"
#include "Formats.h"
#include "BlockPhysics.h"
#include "MapRenderer.h"
#include "TexturePack.h"
#include "Audio.h"
#include "Screens.h"
#include "Gui.h"
#include "Deflate.h"
#include "Stream.h"
#include "Builder.h"
#include "Lighting.h"
#include "Logger.h"
#include "Options.h"
#include "Input.h"
#include "Utils.h"
#include "Errors.h"
#include "SystemFonts.h"
#include "Lighting.h"
#include "InputHandler.h"
#include "Protocol.h"

/*########################################################################################################################*
*--------------------------------------------------------Menu base--------------------------------------------------------*
*#########################################################################################################################*/
void Menu_AddButtons(void* screen, struct ButtonWidget* btns, int width, const struct SimpleButtonDesc* descs, int count) {
	int i;
	for (i = 0; i < count; i++) {
		ButtonWidget_Add(screen, &btns[i], width, descs[i].onClick);
	}
}

void Menu_LayoutButtons(struct ButtonWidget* btns, const struct SimpleButtonDesc* descs, int count) {
	int i;
	for (i = 0; i < count; i++) {
		Widget_SetLocation(&btns[i], ANCHOR_CENTRE, ANCHOR_CENTRE,  descs[i].x, descs[i].y);
	}
}

void Menu_SetButtons(struct ButtonWidget* btns, struct FontDesc* font, const struct SimpleButtonDesc* descs, int count) {
	int i;
	for (i = 0; i < count; i++) {
		ButtonWidget_SetConst(&btns[i], descs[i].title, font);
	}
}

void Menu_LayoutBack(struct ButtonWidget* btn) {
	Widget_SetLocation(btn, ANCHOR_CENTRE, ANCHOR_MAX, 0, 25);
}
static void Menu_CloseKeyboard(void* s) { OnscreenKeyboard_Close(); }

static void Menu_RenderBounds(void) {
	/* These were sourced by taking a screenshot of vanilla
	Then using paint to extract the color components
	Then using wolfram alpha to solve the glblendfunc equation */
	PackedCol topCol    = PackedCol_Make(24, 24, 24, 105);
	PackedCol bottomCol = PackedCol_Make(51, 51, 98, 162);
	Gfx_Draw2DGradient(0, 0, Window_UI.Width, Window_UI.Height, topCol, bottomCol);
}


static void Menu_UnselectAll(struct Screen* s) {
	int i;
	/* TODO: pointer ID mask */

	for (i = 0; i < s->numWidgets; i++) 
	{
		struct Widget* w = s->widgets[i];
		if (w) w->active = false;
	}
}

int Menu_PointerDown(void* screen, int id, int x, int y) {
	Screen_DoPointerDown(screen, id, x, y); 
	return TOUCH_TYPE_GUI;
}

int Menu_DoPointerMove(void* screen, int id, int x, int y) {
	struct Screen* s = (struct Screen*)screen;
	struct Widget** widgets;
	int i, count;

	Menu_UnselectAll(s);
	widgets = s->widgets;
	count   = s->numWidgets;

	for (i = count - 1; i >= 0; i--) 
	{
		struct Widget* w = widgets[i];
		if (!w || !Widget_Contains(w, x, y)) continue;

		w->active = true;
		return i;
	}
	return -1;
}

int Menu_PointerMove(void* screen, int id, int x, int y) {
	Menu_DoPointerMove(screen, id, x, y); return true;
}

static cc_bool Menu_IsSelectable(struct Widget* w) {
	if (!w || (w->flags & WIDGET_FLAG_DISABLED)) return false;
	if (!(w->flags & WIDGET_FLAG_SELECTABLE))    return false;

	return true;
}

static void Menu_SelectWidget(struct Screen* s, int i) {
	struct Widget* w= s->widgets[i];

	Menu_UnselectAll(s);
	s->selectedI = i;
	w->active    = true;
}

static int Menu_CycleSelected(struct Screen* s, int dir) {
	struct Widget* w;
	int index = s->selectedI + dir;
	int i, j;

	for (j = 0; j < s->numWidgets; j++) 
	{
		i = (index + j * dir) % s->numWidgets;
		if (i < 0) i += s->numWidgets;

		w = s->widgets[i];
		if (!Menu_IsSelectable(w)) continue;

		Menu_SelectWidget(s, i);
		return true;
	}
	return false;
}

static int Menu_InputSelected(struct Screen* s, int key, struct InputDevice* device) {
	struct Widget* w;
	if (s->selectedI < 0) return false;

	w = s->widgets[s->selectedI];
	if (!Menu_IsSelectable(w)) return false;

	if (w->MenuClick && InputDevice_IsEnter(key, device)) {
		w->MenuClick(s, w);
		return true;
	}
	return Elem_HandlesKeyDown(w, key, device);
}

static int Menu_DoInputDown(void* screen, int key, struct InputDevice* device) {
	struct Screen* s = (struct Screen*)screen;
	int horDelta, verDelta;
	Input_CalcDelta(key, device, &horDelta, &verDelta);

	if (verDelta) {
		return Menu_CycleSelected(s, verDelta);
	} else if (horDelta && s->widgetsPerPage) {
		return Menu_CycleSelected(s, horDelta * s->widgetsPerPage);
	} else {
		return Menu_InputSelected(s, key, device);
	}
}

int Menu_InputDown(void* screen, int key, struct InputDevice* device) {
	Menu_DoInputDown(screen, key, device);
	return Screen_InputDown(screen, key, device);
}

static int Menu_PadAxis(void* screen, struct PadAxisUpdate* upd) {
	struct Screen* s = (struct Screen*)screen;

	if (upd->ySteps) {
		return Menu_CycleSelected(s, upd->ySteps);
	} else if (upd->xSteps && s->widgetsPerPage) {
		return Menu_CycleSelected(s, upd->xSteps * s->widgetsPerPage);
	} else {
		return 0;
	}
}

static void AddPrimaryButton(void* screen, struct ButtonWidget* btn, Widget_LeftClick click) {
	int width = Game_ClassicMode ? 400 : (Window_Main.Width < 300 ? 200 : 400);
	ButtonWidget_Add(screen, btn, width, click);
}


/*########################################################################################################################*
*------------------------------------------------------Menu utilities-----------------------------------------------------*
*#########################################################################################################################*/
#ifndef CC_DISABLE_UI
static void Menu_SwitchOptions(void* a, void* b)        { OptionsGroupScreen_Show(); }
static void Menu_SwitchPause(void* a, void* b)          { Gui_ShowPauseMenu(); }
static void Menu_SwitchClassicOptions(void* a, void* b) { ClassicOptionsScreen_Show(); }

static void Menu_SwitchBindsClassic(void* a, void* b)      { ClassicBindingsScreen_Show(); }
static void Menu_SwitchBindsClassicHacks(void* a, void* b) { ClassicHacksBindingsScreen_Show(); }
static void Menu_SwitchBindsNormal(void* a, void* b)       { NormalBindingsScreen_Show(); }
static void Menu_SwitchBindsHacks(void* a, void* b)        { HacksBindingsScreen_Show(); }
static void Menu_SwitchBindsOther(void* a, void* b)        { OtherBindingsScreen_Show(); }
static void Menu_SwitchBindsMouse(void* a, void* b)        { MouseBindingsScreen_Show(); }
static void Menu_SwitchBindsHotbar(void* a, void* b)       { HotbarBindingsScreen_Show(); }
static void SwitchBindsMain(void* s, void* w);

static void Menu_SwitchMisc(void* a, void* b)      { MiscOptionsScreen_Show(); }
static void Menu_SwitchChat(void* a, void* b)      { ChatOptionsScreen_Show(); }
static void Menu_SwitchGui(void* a, void* b)       { GuiOptionsScreen_Show(); }
static void Menu_SwitchGfx(void* a, void* b)       { GraphicsOptionsScreen_Show(); }
static void Menu_SwitchHacks(void* a, void* b)     { HacksSettingsScreen_Show(); }
static void Menu_SwitchEnv(void* a, void* b)       { EnvSettingsScreen_Show(); }
static void Menu_SwitchNostalgia(void* a, void* b) { NostalgiaMenuScreen_Show(); }

static void Menu_SwitchGenLevel(void* a, void* b)        { GenLevelScreen_Show(); }
static void Menu_SwitchClassicGenLevel(void* a, void* b) { ClassicGenScreen_Show(); }
static void Menu_SwitchLoadLevel(void* a, void* b)       { LoadLevelScreen_Show(); }
static void Menu_SwitchSaveLevel(void* a, void* b)       { SaveLevelScreen_Show(); }
static void Menu_SwitchTexPacks(void* a, void* b)        { TexturePackScreen_Show(); }
static void Menu_SwitchHotkeys(void* a, void* b)         { HotkeyListScreen_Show(); }
static void Menu_SwitchScreenshots(void* a, void* b)     { ScreenshotsScreen_Show(); }
static void Menu_SwitchPlayerInfo(void* a, void* b)      { PlayerInfoScreen_Show(); }


/*########################################################################################################################*
*--------------------------------------------------------ListScreen-------------------------------------------------------*
*#########################################################################################################################*/
struct ListScreen;
#define LIST_SCREEN_ITEMS 5

static struct ListScreen {
	Screen_Body
	struct ButtonWidget btns[LIST_SCREEN_ITEMS];
	struct ButtonWidget left, right, done, action, action2;
	struct FontDesc font;
	int currentIndex;
	Widget_LeftClick EntryClick, DoneClick, ActionClick, ActionClick2;
	const char* actionText;
	const char* actionText2; /* si no es NULL, hay un segundo boton de accion */
	void (*LoadEntries)(struct ListScreen* s);
	void (*UpdateEntry)(struct ListScreen* s, struct ButtonWidget* btn, const cc_string* text);
	const char* titleText;
	struct TextWidget title;
	struct StringsBuffer entries;
	struct Widget* __widgets[LIST_SCREEN_ITEMS + 5 + 1];
} ListScreen;

#define LISTSCREEN_EMPTY "-"

static void ListScreen_Layout(void* screen) {
	struct ListScreen* s = (struct ListScreen*)screen;
	int i;

	for (i = 0; i < LIST_SCREEN_ITEMS; i++) { 
		Widget_SetLocation(&s->btns[i],
			ANCHOR_CENTRE, ANCHOR_CENTRE, 0, (i - 2) * 50);
	}

	if (Input_TouchMode) {
		Widget_SetLocation(&s->done,   ANCHOR_CENTRE_MIN, ANCHOR_MAX, -150, 25);
		Widget_SetLocation(&s->action, ANCHOR_CENTRE_MAX, ANCHOR_MAX, -150, 25);
	} else if (s->actionText2) {
		Widget_SetLocation(&s->done,    ANCHOR_CENTRE, ANCHOR_MAX,    0, 25);
		Widget_SetLocation(&s->action,  ANCHOR_CENTRE, ANCHOR_MAX, -102, 70);
		Widget_SetLocation(&s->action2, ANCHOR_CENTRE, ANCHOR_MAX,  102, 70);
	} else {
		Widget_SetLocation(&s->done,   ANCHOR_CENTRE, ANCHOR_MAX, 0, 25);
		Widget_SetLocation(&s->action, ANCHOR_CENTRE, ANCHOR_MAX, 0, 70);
	}
	if (s->actionText2 && Input_TouchMode) {
		Widget_SetLocation(&s->action2, ANCHOR_CENTRE, ANCHOR_MAX, 0, 70);
	}

	Widget_SetLocation(&s->left,  ANCHOR_CENTRE, ANCHOR_CENTRE, -220,    0);
	Widget_SetLocation(&s->right, ANCHOR_CENTRE, ANCHOR_CENTRE,  220,    0);
	Widget_SetLocation(&s->title, ANCHOR_CENTRE, ANCHOR_CENTRE,    0, -155);
}

static STRING_REF cc_string ListScreen_UNSAFE_Get(struct ListScreen* s, int index) {
	static const cc_string str = String_FromConst(LISTSCREEN_EMPTY);

	if (index >= 0 && index < s->entries.count) {
		return StringsBuffer_UNSAFE_Get(&s->entries, index);
	}
	return str;
}

static void ListScreen_UpdateTitle(struct ListScreen* s) {
	cc_string str; char strBuffer[STRING_SIZE];
	int num, pages;
	String_InitArray(str, strBuffer);
	String_AppendConst(&str, s->titleText);

	if (!Game_ClassicMode) {
		num   = (s->currentIndex / LIST_SCREEN_ITEMS) + 1;
		pages = Math_CeilDiv(s->entries.count, LIST_SCREEN_ITEMS);

		if (pages == 0) pages = 1;
		String_Format2(&str, " &7(pag. %i/%i)", &num, &pages);
	}
	TextWidget_Set(&s->title, &str, &s->font);
}

static void ListScreen_UpdatePage(struct ListScreen* s) {
	int end = s->entries.count - LIST_SCREEN_ITEMS;
	Widget_SetDisabled(&s->left,  s->currentIndex <= 0);
	Widget_SetDisabled(&s->right, s->currentIndex >= end);
	ListScreen_UpdateTitle(s);
}

static void ListScreen_UpdateEntry(struct ListScreen* s, struct ButtonWidget* button, const cc_string* text) {
	ButtonWidget_Set(button, text, &s->font);
}

static void ListScreen_RedrawEntries(struct ListScreen* s) {
	cc_string str;
	int i;
	for (i = 0; i < LIST_SCREEN_ITEMS; i++) {
		str = ListScreen_UNSAFE_Get(s, s->currentIndex + i);
		
		Widget_SetDisabled(&s->btns[i], String_CaselessEqualsConst(&str, LISTSCREEN_EMPTY));
		s->UpdateEntry(s, &s->btns[i], &str);
	}
}

static void ListScreen_SetCurrentIndex(struct ListScreen* s, int index) {
	if (index >= s->entries.count) { index = s->entries.count - 1; }
	if (index < 0) index = 0;

	s->currentIndex = index;
	ListScreen_RedrawEntries(s);
	ListScreen_UpdatePage(s);
}

static void ListScreen_PageClick(struct ListScreen* s, cc_bool forward) {
	int delta = forward ? LIST_SCREEN_ITEMS : -LIST_SCREEN_ITEMS;
	ListScreen_SetCurrentIndex(s, s->currentIndex + delta);
}

static void ListScreen_MoveBackwards(void* screen, void* b) {
	struct ListScreen* s = (struct ListScreen*)screen;
	ListScreen_PageClick(s, false);
}

static void ListScreen_MoveForwards(void* screen, void* b) {
	struct ListScreen* s = (struct ListScreen*)screen;
	ListScreen_PageClick(s, true);
}

static cc_string ListScreen_UNSAFE_GetCur(struct ListScreen* s, void* widget) {
	struct ButtonWidget* btn = (struct ButtonWidget*)widget;
	int i = btn->meta.val;
	return ListScreen_UNSAFE_Get(s, s->currentIndex + i);
}

static void ListScreen_Select(struct ListScreen* s, const cc_string* str) {
	cc_string entry;
	int i;

	for (i = 0; i < s->entries.count; i++) {
		entry = StringsBuffer_UNSAFE_Get(&s->entries, i);
		if (!String_CaselessEquals(&entry, str)) continue;

		s->currentIndex = i;
		return;
	}
}

static int ListScreen_KeyDown(void* screen, int key, struct InputDevice* device) {
	struct ListScreen* s = (struct ListScreen*)screen;

	if (key == device->leftButton         || key == device->pageUpButton) {
		ListScreen_PageClick(s, false);
	} else if (key == device->rightButton || key == device->pageDownButton) {
		ListScreen_PageClick(s, true);
	} else if (key == CCWHEEL_UP) {
		ListScreen_SetCurrentIndex(s, s->currentIndex - 1);
	} else if (key == CCWHEEL_DOWN) {
		ListScreen_SetCurrentIndex(s, s->currentIndex + 1);
	} else {
		Menu_InputDown(screen, key, device);
	}
	return true;
}

static void ListScreen_Init(void* screen) {
	struct ListScreen* s = (struct ListScreen*)screen;
	int i, width;
	s->widgets    = s->__widgets;
	s->numWidgets = 0;
	s->maxWidgets = Array_Elems(s->__widgets);
	s->currentIndex = 0;

	for (i = 0; i < LIST_SCREEN_ITEMS; i++) 
	{
		ButtonWidget_Add(s, &s->btns[i], 300, s->EntryClick);
		s->btns[i].meta.val = i;
	}
	width = Input_TouchMode ? 140 : 400;
	if (s->actionText2 && !Input_TouchMode) {
		ButtonWidget_Add(s, &s->action,  198, s->ActionClick);
		ButtonWidget_Add(s, &s->action2, 198, s->ActionClick2);
	} else {
		ButtonWidget_Add(s, &s->action, width, s->ActionClick);
		if (s->actionText2) ButtonWidget_Add(s, &s->action2, width, s->ActionClick2);
	}

	ButtonWidget_Add(s, &s->left,  40, ListScreen_MoveBackwards);
	ButtonWidget_Add(s, &s->right, 40, ListScreen_MoveForwards);
	TextWidget_Add(s,   &s->title);
	ButtonWidget_Add(s, &s->done,  width, s->DoneClick);

	s->maxVertices = Screen_CalcDefaultMaxVertices(screen);
	s->LoadEntries(s);
}

static void ListScreen_Render(void* screen, float delta) {
	Menu_RenderBounds();
	Screen_Render2Widgets(screen, delta);
}

static void ListScreen_Free(void* screen) {
	struct ListScreen* s = (struct ListScreen*)screen;
	StringsBuffer_Clear(&s->entries);
}

static void ListScreen_ContextLost(void* screen) {
	struct ListScreen* s = (struct ListScreen*)screen;
	Screen_ContextLost(screen);
	Font_Free(&s->font);
}

static void ListScreen_ContextRecreated(void* screen) {
	struct ListScreen* s = (struct ListScreen*)screen;
	Screen_UpdateVb(screen);
	Gui_MakeTitleFont(&s->font);
	ListScreen_RedrawEntries(s);

	ButtonWidget_SetConst(&s->left,  "<",   &s->font);
	ButtonWidget_SetConst(&s->right, ">",   &s->font);
	ButtonWidget_SetConst(&s->done, "Listo", &s->font);
	ListScreen_UpdatePage(s);

	ButtonWidget_SetConst(&s->action, s->actionText, &s->font);
	if (s->actionText2) ButtonWidget_SetConst(&s->action2, s->actionText2, &s->font);
}

static void ListScreen_Reload(struct ListScreen* s) {
	ListScreen_Free(s);
	s->LoadEntries(s);
	ListScreen_SetCurrentIndex(s, s->currentIndex);
}

static const struct ScreenVTABLE ListScreen_VTABLE = {
	ListScreen_Init,    Screen_NullUpdate, ListScreen_Free,  
	ListScreen_Render,  Screen_BuildMesh,
	ListScreen_KeyDown, Screen_InputUp,    Screen_TKeyPress, Screen_TText,
	Menu_PointerDown,   Screen_PointerUp,  Menu_PointerMove, Screen_TMouseScroll,
	ListScreen_Layout,  ListScreen_ContextLost,  ListScreen_ContextRecreated
};
static void ListScreen_ShowCore(const char* text2, Widget_LeftClick click2) {
	struct ListScreen* s = &ListScreen;
	s->actionText2  = text2;
	s->ActionClick2 = click2;
	s->grabsInput = true;
	s->closable   = true;
	s->VTABLE     = &ListScreen_VTABLE;
	Gui_Add((struct Screen*)s, GUI_PRIORITY_MENU);
}

void ListScreen_Show(void) { ListScreen_ShowCore(NULL, NULL); }


/*########################################################################################################################*
*--------------------------------------------------------MenuScreen-------------------------------------------------------*
*#########################################################################################################################*/
void MenuScreen_Render2(void* screen, float delta) {
	Menu_RenderBounds();
	Screen_Render2Widgets(screen, delta);
}


/*########################################################################################################################*
*-----------------------------------------------------PauseScreenBase-----------------------------------------------------*
*#########################################################################################################################*/
#define PAUSE_MAX_BTNS 8
static struct PauseScreen {
	Screen_Body
	int descsCount;
	const struct SimpleButtonDesc* descs;
	struct ButtonWidget btns[PAUSE_MAX_BTNS], quit, back;
	struct TextWidget title;
} PauseScreen;

static void PauseScreenBase_Quit(void* a, void* b) { 
	Window_RequestClose(); 
}

static void PauseScreenBase_Game(void* a, void* b) { 
	Gui_Remove((struct Screen*)&PauseScreen); 
}

static void PauseScreenBase_ContextRecreated(struct PauseScreen* s, struct FontDesc* titleFont) {
	Screen_UpdateVb(s);
	Gui_MakeTitleFont(titleFont);
	Menu_SetButtons(s->btns, titleFont, s->descs, s->descsCount);
	ButtonWidget_SetConst(&s->back, "Volver", titleFont);
	TextWidget_SetConst(&s->title,  "Menu del juego", titleFont);
}

static void PauseScreenBase_AddWidgets(struct PauseScreen* s, int width) {
	TextWidget_Add(s,   &s->title);
	Menu_AddButtons(s,  s->btns, width, s->descs, s->descsCount);
	AddPrimaryButton(s, &s->back, PauseScreenBase_Game);
}


/*########################################################################################################################*
*-------------------------------------------------------PauseScreen-------------------------------------------------------*
*#########################################################################################################################*/
static struct Widget* pause_widgets[1 + 8 + 2];

static void PauseScreen_CheckHacksAllowed(void* screen) {
	struct PauseScreen* s = (struct PauseScreen*)screen;
	if (Gui.ClassicMenu) return;

	Widget_SetDisabled(&s->btns[1],
			!Entities.CurPlayer->Hacks.CanAnyHacks); /* select texture pack */
	s->dirty = true;
}

static void PauseScreen_ContextRecreated(void* screen) {
	struct PauseScreen* s = (struct PauseScreen*)screen;
	struct FontDesc titleFont;
	PauseScreenBase_ContextRecreated(s, &titleFont);

	ButtonWidget_SetConst(&s->quit, "Salir", &titleFont);
	PauseScreen_CheckHacksAllowed(s);
	Font_Free(&titleFont);
}

static void PauseScreen_Layout(void* screen) {
	struct PauseScreen* s = (struct PauseScreen*)screen;
	Menu_LayoutButtons(s->btns, s->descs, s->descsCount);
	Menu_LayoutBack(&s->back);
	Widget_SetLocation(&s->quit,  ANCHOR_MAX,    ANCHOR_MAX,    5,    5);
	Widget_SetLocation(&s->title, ANCHOR_CENTRE, ANCHOR_CENTRE, 0, -100);
}

static void PauseScreen_Init(void* screen) {
	struct PauseScreen* s = (struct PauseScreen*)screen;
	static const struct SimpleButtonDesc descs[] = {
		{ -160,  -50, "Opciones...",             Menu_SwitchOptions   },
		{ -160,    0, "Cambiar texturas...", Menu_SwitchTexPacks  },
		{ -160,   50, "Hotkeys...",             Menu_SwitchHotkeys   },
		{  160,  -50, "Generar nivel...",  Menu_SwitchGenLevel  },
		{  160,    0, "Cargar nivel...",          Menu_SwitchLoadLevel },
		{  160,   50, "Guardar nivel...",          Menu_SwitchSaveLevel },
		{ -160,  100, "Capturas...",             Menu_SwitchScreenshots },
		{  160,  100, "Info de jugador...",    Menu_SwitchPlayerInfo }
	};

	s->widgets     = pause_widgets;
	s->numWidgets  = 0;
	s->maxWidgets  = Array_Elems(pause_widgets);
	s->widgetsPerPage = 3;
	Event_Register_(&UserEvents.HackPermsChanged, s, PauseScreen_CheckHacksAllowed);

	s->descs      = descs;
	s->descsCount = Array_Elems(descs);
	PauseScreenBase_AddWidgets(s, 300);
	ButtonWidget_Add(s, &s->quit, 120, PauseScreenBase_Quit);
	s->maxVertices = Screen_CalcDefaultMaxVertices(s);

	/* la informacion de jugadores solo tiene sentido en multijugador */
	if (Server.IsSinglePlayer) {
		s->btns[7].flags = WIDGET_FLAG_DISABLED;
		return;
	}
	s->btns[3].flags = WIDGET_FLAG_DISABLED;
	s->btns[4].flags = WIDGET_FLAG_DISABLED;
}

static void PauseScreen_Free(void* screen) {
	Event_Unregister_(&UserEvents.HackPermsChanged, screen, PauseScreen_CheckHacksAllowed);
}

static const struct ScreenVTABLE PauseScreen_VTABLE = {
	PauseScreen_Init,   Screen_NullUpdate, PauseScreen_Free, 
	MenuScreen_Render2, Screen_BuildMesh,
	Menu_InputDown,     Screen_InputUp,    Screen_TKeyPress, Screen_TText,
	Menu_PointerDown,   Screen_PointerUp,  Menu_PointerMove, Screen_TMouseScroll,
	PauseScreen_Layout, Screen_ContextLost, PauseScreen_ContextRecreated,
	Menu_PadAxis
};
void PauseScreen_Show(void) {
	struct PauseScreen* s = &PauseScreen;
	s->grabsInput = true;
	s->closable   = true;
	s->VTABLE     = &PauseScreen_VTABLE;
	Gui_Add((struct Screen*)s, GUI_PRIORITY_MENU);
}


/*########################################################################################################################*
*----------------------------------------------------ClassicPauseScreen---------------------------------------------------*
*#########################################################################################################################*/
static struct Widget* classicPause_widgets[1 + 5 + 1];

static void ClassicPauseScreen_ContextRecreated(void* screen) {
	struct PauseScreen* s = (struct PauseScreen*)screen;
	struct FontDesc titleFont;
	PauseScreenBase_ContextRecreated(s, &titleFont);
	Font_Free(&titleFont);
}

static void ClassicPauseScreen_Layout(void* screen) {
	struct PauseScreen* s = (struct PauseScreen*)screen;
	Menu_LayoutButtons(s->btns, s->descs, s->descsCount);
	Widget_SetLocation(&s->back,  ANCHOR_CENTRE, ANCHOR_MAX, 0, Game_ClassicMode ? 80 : 25);
	Widget_SetLocation(&s->title, ANCHOR_CENTRE, ANCHOR_CENTRE, 0, -150);
}

static void ClassicPauseScreen_Init(void* screen) {
	struct PauseScreen* s = (struct PauseScreen*)screen;
	static const struct SimpleButtonDesc descs[] = {
		{    0, -100, "Opciones...",             Menu_SwitchClassicOptions },
		{    0,  -50, "Generar nivel...",  Menu_SwitchClassicGenLevel },
		{    0,    0, "Guardar nivel...",           Menu_SwitchSaveLevel },
		{    0,   50, "Cargar nivel...",           Menu_SwitchLoadLevel },
		{    0,  100, "Opciones nostalgia...",   Menu_SwitchNostalgia }
	};
	s->widgets    = classicPause_widgets;
	s->numWidgets = 0;
	s->maxWidgets = Array_Elems(classicPause_widgets);
	s->descs      = descs;

	/* Don't show nostalgia options in classic mode */
	s->descsCount = Game_ClassicMode ? 4 : 5;
	PauseScreenBase_AddWidgets(s, 400);
	s->maxVertices = Screen_CalcDefaultMaxVertices(s);

	if (Server.IsSinglePlayer) return;
	s->btns[1].flags = WIDGET_FLAG_DISABLED;
	s->btns[3].flags = WIDGET_FLAG_DISABLED;

	if (Game_PureClassic) s->btns[2].flags = WIDGET_FLAG_DISABLED;
}

static const struct ScreenVTABLE ClassicPauseScreen_VTABLE = {
	ClassicPauseScreen_Init,   Screen_NullUpdate, Screen_NullFunc, 
	MenuScreen_Render2,        Screen_BuildMesh,
	Menu_InputDown,            Screen_InputUp,    Screen_TKeyPress, Screen_TText,
	Menu_PointerDown,          Screen_PointerUp,  Menu_PointerMove, Screen_TMouseScroll,
	ClassicPauseScreen_Layout, Screen_ContextLost, ClassicPauseScreen_ContextRecreated,
	Menu_PadAxis
};
void ClassicPauseScreen_Show(void) {
	struct PauseScreen* s = &PauseScreen;
	s->grabsInput = true;
	s->closable   = true;
	s->VTABLE     = &ClassicPauseScreen_VTABLE;
	Gui_Add((struct Screen*)s, GUI_PRIORITY_MENU);
}


/*########################################################################################################################*
*--------------------------------------------------OptionsGroupScreen-----------------------------------------------------*
*#########################################################################################################################*/
static struct OptionsGroupScreen {
	Screen_Body
	struct FontDesc textFont;
	struct ButtonWidget btns[8];
	struct TextWidget desc;
	struct ButtonWidget done;
	struct Widget* __widgets[8 + 2];
} OptionsGroupScreen;

static const char* const optsGroup_descs[8] = {
	"&eMusica/Sonido, balanceo de vista y mas",
	"&eEscala de GUI, fuente y mas",
	"&eLimite de FPS, distancia, nombres y sombras",
	"&eTeclas y botones del mouse",
	"&eOpciones del chat",
	"&eTrucos permitidos, salto y mas",
	"&eColores, nivel del agua, clima y mas",
	"&eAjustes para parecerse al classic original",
};
static const struct SimpleButtonDesc optsGroup_btns[8] = {
	{ -160, -100, "Opciones varias...",      Menu_SwitchMisc        },
	{ -160,  -50, "Opciones de GUI...",       Menu_SwitchGui         },
	{ -160,    0, "Graficos...",  Menu_SwitchGfx         },
	{ -160,   50, "Controles...",          SwitchBindsMain        },
	{  160, -100, "Opciones de chat...",      Menu_SwitchChat        },
	{  160,  -50, "Trucos...",    Menu_SwitchHacks       },
	{  160,    0, "Entorno...",      Menu_SwitchEnv         },
	{  160,   50, "Opciones nostalgia...", Menu_SwitchNostalgia   }
};

static void OptionsGroupScreen_CheckHacksAllowed(void* screen) {
	struct OptionsGroupScreen* s = (struct OptionsGroupScreen*)screen;
	Widget_SetDisabled(&s->btns[6],
			!Entities.CurPlayer->Hacks.CanAnyHacks); /* env settings */
	s->dirty = true;
}

CC_NOINLINE static void OptionsGroupScreen_UpdateDesc(struct OptionsGroupScreen* s) {
	TextWidget_SetConst(&s->desc, optsGroup_descs[s->selectedI], &s->textFont);
}

static void OptionsGroupScreen_ContextLost(void* screen) {
	struct OptionsGroupScreen* s = (struct OptionsGroupScreen*)screen;
	Font_Free(&s->textFont);
	Screen_ContextLost(screen);
}

static void OptionsGroupScreen_ContextRecreated(void* screen) {
	struct OptionsGroupScreen* s = (struct OptionsGroupScreen*)screen;
	struct FontDesc titleFont;
	Screen_UpdateVb(screen);

	Gui_MakeTitleFont(&titleFont);
	Gui_MakeBodyFont(&s->textFont);

	Menu_SetButtons(s->btns, &titleFont, optsGroup_btns, 8);
	ButtonWidget_SetConst(&s->done, "Listo", &titleFont);

	if (s->selectedI >= 0) OptionsGroupScreen_UpdateDesc(s);
	OptionsGroupScreen_CheckHacksAllowed(s);
	Font_Free(&titleFont);
}

static void OptionsGroupScreen_Layout(void* screen) {
	struct OptionsGroupScreen* s = (struct OptionsGroupScreen*)screen;
	Menu_LayoutButtons(s->btns, optsGroup_btns, 8);
	Widget_SetLocation(&s->desc, ANCHOR_CENTRE, ANCHOR_CENTRE, 0, 100);
	Menu_LayoutBack(&s->done);
}

static void OptionsGroupScreen_Init(void* screen) {
	struct OptionsGroupScreen* s = (struct OptionsGroupScreen*)screen;

	Event_Register_(&UserEvents.HackPermsChanged, s, OptionsGroupScreen_CheckHacksAllowed);
	s->widgets     = s->__widgets;
	s->numWidgets  = 0;
	s->maxWidgets  = Array_Elems(s->__widgets);
	s->selectedI   = -1;
	s->widgetsPerPage = 4;

	Menu_AddButtons(s,  s->btns, 300, optsGroup_btns, 8);
	TextWidget_Add(s,   &s->desc);
	AddPrimaryButton(s, &s->done, Menu_SwitchPause);

	s->maxVertices = Screen_CalcDefaultMaxVertices(s);
}

static void OptionsGroupScreen_Free(void* screen) {
	struct OptionsGroupScreen* s = (struct OptionsGroupScreen*)screen;
	Event_Unregister_(&UserEvents.HackPermsChanged, s, OptionsGroupScreen_CheckHacksAllowed);
}

static int OptionsGroupScreen_PointerMove(void* screen, int id, int x, int y) {
	struct OptionsGroupScreen* s = (struct OptionsGroupScreen*)screen;
	int i = Menu_DoPointerMove(s, id, x, y);
	if (i == -1 || i == s->selectedI) return true;
	if (i >= Array_Elems(optsGroup_descs)) return true;

	s->selectedI = i;
	OptionsGroupScreen_UpdateDesc(s);
	return true;
}

static const struct ScreenVTABLE OptionsGroupScreen_VTABLE = {
	OptionsGroupScreen_Init,   Screen_NullUpdate, OptionsGroupScreen_Free,
	MenuScreen_Render2,        Screen_BuildMesh,
	Menu_InputDown,            Screen_InputUp,    Screen_TKeyPress,               Screen_TText,
	Menu_PointerDown,          Screen_PointerUp,  OptionsGroupScreen_PointerMove, Screen_TMouseScroll,
	OptionsGroupScreen_Layout, OptionsGroupScreen_ContextLost, OptionsGroupScreen_ContextRecreated,
	Menu_PadAxis
};
void OptionsGroupScreen_Show(void) {
	struct OptionsGroupScreen* s = &OptionsGroupScreen;
	s->grabsInput = true;
	s->closable   = true;
	s->VTABLE     = &OptionsGroupScreen_VTABLE;
	Gui_Add((struct Screen*)s, GUI_PRIORITY_MENU);
}


/*########################################################################################################################*
*----------------------------------------------------EditHotkeyScreen-----------------------------------------------------*
*#########################################################################################################################*/
static struct EditHotkeyScreen {
	Screen_Body
	struct HotkeyData curHotkey, origHotkey;
	cc_bool supressNextPress;
	int barX, barY[2], barWidth, barHeight;
	struct FontDesc titleFont, textFont;
	struct TextInputWidget input;
	struct ButtonWidget btns[5], cancel;
	struct Widget* __widgets[1 + 5 + 1];
} EditHotkeyScreen;

static void HotkeyListScreen_MakeFlags(int flags, cc_string* str);
static void EditHotkeyScreen_MakeFlags(int flags, cc_string* str) {
	if (flags == 0) String_AppendConst(str, " Ninguno");
	HotkeyListScreen_MakeFlags(flags, str);
}

static void EditHotkeyScreen_UpdateBaseKey(struct EditHotkeyScreen* s) {
	cc_string text; char textBuffer[STRING_SIZE];
	String_InitArray(text, textBuffer);

	if (s->selectedI == 0) {
		String_AppendConst(&text, "Tecla: presiona una tecla..");
	} else {
		String_AppendConst(&text, "Tecla: ");
		String_AppendConst(&text, Input_DisplayNames[s->curHotkey.trigger]);
	}
	ButtonWidget_Set(&s->btns[0], &text, &s->titleFont);
}

static void EditHotkeyScreen_UpdateModifiers(struct EditHotkeyScreen* s) {
	cc_string text; char textBuffer[STRING_SIZE];
	String_InitArray(text, textBuffer);

	if (s->selectedI == 1) {
		String_AppendConst(&text, "Mods: presiona una tecla..");
	} else {
		String_AppendConst(&text, "Mods:");
		EditHotkeyScreen_MakeFlags(s->curHotkey.mods, &text);
	}
	ButtonWidget_Set(&s->btns[1], &text, &s->titleFont);
}

static void EditHotkeyScreen_UpdateLeaveOpen(struct EditHotkeyScreen* s) {
	cc_string text; char textBuffer[STRING_SIZE];
	String_InitArray(text, textBuffer);

	String_AppendConst(&text, "Dejar chat abierto: ");
	String_AppendConst(&text, 
		(s->curHotkey.flags & HOTKEY_FLAG_STAYS_OPEN) ? "Si" : "No");
	ButtonWidget_Set(&s->btns[2], &text, &s->titleFont);
}

static void EditHotkeyScreen_BaseKey(void* screen, void* b) {
	struct EditHotkeyScreen* s = (struct EditHotkeyScreen*)screen;
	s->selectedI        = 0;
	s->supressNextPress = true;
	EditHotkeyScreen_UpdateBaseKey(s);
}

static void EditHotkeyScreen_Modifiers(void* screen, void* b) {
	struct EditHotkeyScreen* s = (struct EditHotkeyScreen*)screen;
	s->selectedI        = 1;
	s->supressNextPress = true;
	EditHotkeyScreen_UpdateModifiers(s);
}

static void EditHotkeyScreen_LeaveOpen(void* screen, void* b) {
	struct EditHotkeyScreen* s = (struct EditHotkeyScreen*)screen;
	/* Reset 'waiting for key..' state of two other buttons */
	if (s->selectedI >= 0) {
		s->selectedI        = -1;
		s->supressNextPress = false;
		EditHotkeyScreen_UpdateBaseKey(s);
		EditHotkeyScreen_UpdateModifiers(s);
	}
	
	/* Toggle Input Stays Open flag */
	s->curHotkey.flags ^= HOTKEY_FLAG_STAYS_OPEN;
	EditHotkeyScreen_UpdateLeaveOpen(s);
}

static void EditHotkeyScreen_SaveChanges(void* screen, void* b) {
	struct EditHotkeyScreen* s = (struct EditHotkeyScreen*)screen;
	struct HotkeyData hk = s->origHotkey;

	if (hk.trigger) {
		Hotkeys_Remove(hk.trigger, hk.mods);
		StoredHotkeys_Remove(hk.trigger, hk.mods);
	}
	hk = s->curHotkey;

	if (hk.trigger) {
		cc_string text    = s->input.base.text;
		cc_bool staysOpen = hk.flags & HOTKEY_FLAG_STAYS_OPEN;

		Hotkeys_Add(hk.trigger, hk.mods, &text, hk.flags);
		StoredHotkeys_Add(hk.trigger, hk.mods, staysOpen, &text);
	}
	HotkeyListScreen_Show();
}

static void EditHotkeyScreen_RemoveHotkey(void* screen, void* b) {
	struct EditHotkeyScreen* s = (struct EditHotkeyScreen*)screen;
	struct HotkeyData hk = s->origHotkey;

	if (hk.trigger) {
		Hotkeys_Remove(hk.trigger, hk.mods);
		StoredHotkeys_Remove(hk.trigger, hk.mods);
	}
	HotkeyListScreen_Show();
}

static void EditHotkeyScreen_Render(void* screen, float delta) {
	struct EditHotkeyScreen* s = (struct EditHotkeyScreen*)screen;
	PackedCol grey = PackedCol_Make(150, 150, 150, 255);

	MenuScreen_Render2(screen, delta);
	Gfx_Draw2DFlat(s->barX, s->barY[0], s->barWidth, s->barHeight, grey);
	Gfx_Draw2DFlat(s->barX, s->barY[1], s->barWidth, s->barHeight, grey);
}

static int EditHotkeyScreen_KeyPress(void* screen, char keyChar) {
	struct EditHotkeyScreen* s = (struct EditHotkeyScreen*)screen;
	if (s->supressNextPress) {
		s->supressNextPress = false;
	} else {
		InputWidget_Append(&s->input.base, keyChar);
	}
	return true;
}

static int EditHotkeyScreen_TextChanged(void* screen, const cc_string* str) {
	struct EditHotkeyScreen* s = (struct EditHotkeyScreen*)screen;
	InputWidget_SetText(&s->input.base, str);
	return true;
}

static int EditHotkeyScreen_KeyDown(void* screen, int key, struct InputDevice* device) {
	struct EditHotkeyScreen* s = (struct EditHotkeyScreen*)screen;
	if (s->selectedI >= 0) {
		if (s->selectedI == 0) {
			s->curHotkey.trigger = key;
		} else if (s->selectedI == 1) {
			if      (key == CCKEY_LCTRL  || key == CCKEY_RCTRL)  s->curHotkey.mods |= HOTKEY_MOD_CTRL;
			else if (key == CCKEY_LSHIFT || key == CCKEY_RSHIFT) s->curHotkey.mods |= HOTKEY_MOD_SHIFT;
			else if (key == CCKEY_LALT   || key == CCKEY_RALT)   s->curHotkey.mods |= HOTKEY_MOD_ALT;
			else s->curHotkey.mods = 0;
		}

		s->supressNextPress = true;
		s->selectedI        = -1;

		EditHotkeyScreen_UpdateBaseKey(s);
		EditHotkeyScreen_UpdateModifiers(s);
		return true;
	}
	return Elem_HandlesKeyDown(&s->input.base, key, device) || Screen_InputDown(s, key, device);
}

static void EditHotkeyScreen_ContextLost(void* screen) {
	struct EditHotkeyScreen* s = (struct EditHotkeyScreen*)screen;
	Font_Free(&s->titleFont);
	Font_Free(&s->textFont);
	Screen_ContextLost(screen);
}

static void EditHotkeyScreen_ContextRecreated(void* screen) {
	struct EditHotkeyScreen* s = (struct EditHotkeyScreen*)screen;
	cc_bool existed = s->origHotkey.trigger != INPUT_NONE;

	Gui_MakeTitleFont(&s->titleFont);
	Gui_MakeBodyFont(&s->textFont);
	Screen_UpdateVb(screen);

	EditHotkeyScreen_UpdateBaseKey(s);
	EditHotkeyScreen_UpdateModifiers(s);
	EditHotkeyScreen_UpdateLeaveOpen(s);

	ButtonWidget_SetConst(&s->btns[3], existed ? "Guardar cambios" : "Agregar hotkey", &s->titleFont);
	ButtonWidget_SetConst(&s->btns[4], existed ? "Eliminar hotkey" : "Cancelar",    &s->titleFont);
	TextInputWidget_SetFont(&s->input, &s->textFont);
	ButtonWidget_SetConst(&s->cancel, "Cancelar", &s->titleFont);
}

static void EditHotkeyScreen_Update(void* screen, float delta) {
	struct EditHotkeyScreen* s = (struct EditHotkeyScreen*)screen;
	s->input.base.caretAccumulator += delta;
}

static void EditHotkeyScreen_Layout(void* screen) {
	struct EditHotkeyScreen* s = (struct EditHotkeyScreen*)screen;
	s->barWidth  = Display_ScaleX(500);
	s->barX      = Gui_CalcPos(ANCHOR_CENTRE, 0, s->barWidth, Window_UI.Width);
	s->barHeight = Display_ScaleY(2);

	s->barY[0] = Gui_CalcPos(ANCHOR_CENTRE, Display_ScaleY(-65), 
					s->barHeight, Window_UI.Height);
	s->barY[1] = Gui_CalcPos(ANCHOR_CENTRE, Display_ScaleY( 45), 
					s->barHeight, Window_UI.Height);

	Widget_SetLocation(&s->btns[0], ANCHOR_CENTRE, ANCHOR_CENTRE,    0, -150);
	Widget_SetLocation(&s->btns[1], ANCHOR_CENTRE, ANCHOR_CENTRE,    0, -100);
	Widget_SetLocation(&s->btns[2], ANCHOR_CENTRE, ANCHOR_CENTRE, -100,   10);
	Widget_SetLocation(&s->btns[3], ANCHOR_CENTRE, ANCHOR_CENTRE,    0,   80);
	Widget_SetLocation(&s->btns[4], ANCHOR_CENTRE, ANCHOR_CENTRE,    0,  130);
	Widget_SetLocation(&s->input,   ANCHOR_CENTRE, ANCHOR_CENTRE,    0,  -35);
	Menu_LayoutBack(&s->cancel);
}

static void EditHotkeyScreen_Init(void* screen) {
	struct EditHotkeyScreen* s = (struct EditHotkeyScreen*)screen;
	struct MenuInputDesc desc;
	cc_string text;

	s->widgets     = s->__widgets;
	s->numWidgets  = 0;
	s->maxWidgets  = Array_Elems(s->__widgets);
	
	s->selectedI   = -1;
	MenuInput_String(desc);

	ButtonWidget_Add(s, &s->btns[0], 300, EditHotkeyScreen_BaseKey);
	ButtonWidget_Add(s, &s->btns[1], 300, EditHotkeyScreen_Modifiers);
	ButtonWidget_Add(s, &s->btns[2], 300, EditHotkeyScreen_LeaveOpen);
	ButtonWidget_Add(s, &s->btns[3], 300, EditHotkeyScreen_SaveChanges);
	ButtonWidget_Add(s, &s->btns[4], 300, EditHotkeyScreen_RemoveHotkey);

	if (s->origHotkey.trigger) {
		text = StringsBuffer_UNSAFE_Get(&HotkeysText, s->origHotkey.textIndex);
	} else { text = String_Empty; }

	TextInputWidget_Add(s, &s->input, 500, &text, &desc);
	AddPrimaryButton(s,    &s->cancel, Menu_SwitchHotkeys);
	s->input.onscreenPlaceholder = "Texto de hotkey";

	s->maxVertices = Screen_CalcDefaultMaxVertices(s);
}

static const struct ScreenVTABLE EditHotkeyScreen_VTABLE = {
	EditHotkeyScreen_Init,    EditHotkeyScreen_Update, Menu_CloseKeyboard,
	EditHotkeyScreen_Render,  Screen_BuildMesh,
	EditHotkeyScreen_KeyDown, Screen_InputUp,    EditHotkeyScreen_KeyPress, EditHotkeyScreen_TextChanged,
	Menu_PointerDown,         Screen_PointerUp,  Menu_PointerMove,          Screen_TMouseScroll,
	EditHotkeyScreen_Layout,  EditHotkeyScreen_ContextLost, EditHotkeyScreen_ContextRecreated
};
void EditHotkeyScreen_Show(struct HotkeyData original) {
	struct EditHotkeyScreen* s = &EditHotkeyScreen;
	s->grabsInput = true;
	s->closable   = true;
	s->VTABLE     = &EditHotkeyScreen_VTABLE;
	s->origHotkey = original;
	s->curHotkey  = original;
	Gui_Add((struct Screen*)s, GUI_PRIORITY_MENU);
}


/*########################################################################################################################*
*-----------------------------------------------------GenLevelScreen------------------------------------------------------*
*#########################################################################################################################*/
#define GENLEVEL_NUM_INPUTS 4

static struct GenLevelScreen {
	Screen_Body
	struct FontDesc textFont;
	struct ButtonWidget flatgrass, vanilla, cancel;
	struct TextInputWidget inputs[4];
	struct TextWidget labels[4], title;
	struct Widget* __widgets[2 * GENLEVEL_NUM_INPUTS + 4];
} GenLevelScreen;

CC_NOINLINE static int GenLevelScreen_GetInt(struct GenLevelScreen* s, int index) {
	struct TextInputWidget* input = &s->inputs[index];
	struct MenuInputDesc* desc;
	cc_string text = input->base.text;
	int value;

	desc = &input->desc;
	if (!desc->VTABLE->IsValidValue(desc, &text)) return 0;
	Convert_ParseInt(&text, &value); return value;
}

CC_NOINLINE static int GenLevelScreen_GetSeedInt(struct GenLevelScreen* s, int index) {
	struct TextInputWidget* input = &s->inputs[index];
	RNGState rnd;

	if (!input->base.text.length) {
		Random_SeedFromCurrentTime(&rnd);
		return Random_Next(&rnd, Int32_MaxValue);
	}
	return GenLevelScreen_GetInt(s, index);
}

static void GenLevelScreen_Gen(void* screen, const struct MapGenerator* gen) {
	struct GenLevelScreen* s = (struct GenLevelScreen*)screen;
	int width  = GenLevelScreen_GetInt(s, 0);
	int height = GenLevelScreen_GetInt(s, 1);
	int length = GenLevelScreen_GetInt(s, 2);
	int seed   = GenLevelScreen_GetSeedInt(s, 3);

	if (!World_CheckVolume(width, height, length)) {
		Chat_AddRaw("&cEl volumen del mapa es muy grande.");
	} else if (!width || !height || !length) {
		Chat_AddRaw("&cUna de las dimensiones es invalida.");
	} else {
		Gui_Remove((struct Screen*)s);
		Gen_Start(gen, seed, width, height, length);
	}
}

static void GenLevelScreen_Flatgrass(void* a, void* b) { GenLevelScreen_Gen(a, &FlatgrassGen); }
static void GenLevelScreen_Notchy(void* a, void* b)    { GenLevelScreen_Gen(a, &NotchyGen);    }

static void GenLevelScreen_Make(struct GenLevelScreen* s, int i, int def) {
	cc_string tmp; char tmpBuffer[STRING_SIZE];
	struct MenuInputDesc desc;

	if (i == 3) {
		MenuInput_Seed(desc);
	} else {
		MenuInput_Int(desc, 1, 8192, def);
	}

	String_InitArray(tmp, tmpBuffer);
	desc.VTABLE->GetDefault(&desc, &tmp);

	TextWidget_Add(s, &s->labels[i]);
	s->labels[i].color = PackedCol_Make(224, 224, 224, 255);
	
	/* TODO placeholder */
	TextInputWidget_Add(s, &s->inputs[i], 200, &tmp, &desc);
	s->inputs[i].base.showCaret = false;
	s->inputs[i].onscreenType = KEYBOARD_TYPE_INTEGER;
	s->inputs[i].base.meta.val = 10000;
}
#define GenLevelScreen_IsInput(w) (w)->meta.val == 10000

static struct TextInputWidget* GenLevelScreen_SelectedInput(struct GenLevelScreen* s) {
	if (s->selectedI >= 0 && GenLevelScreen_IsInput(s->widgets[s->selectedI])) {
		return (struct TextInputWidget*)s->widgets[s->selectedI];
	}
	return NULL;
}

static int GenLevelScreen_KeyPress(void* screen, char keyChar) {
	struct GenLevelScreen* s = (struct GenLevelScreen*)screen;
	struct TextInputWidget* selected = GenLevelScreen_SelectedInput(s);

	if (selected) InputWidget_Append(&selected->base, keyChar);
	return true;
}

static int GenLevelScreen_TextChanged(void* screen, const cc_string* str) {
	struct GenLevelScreen* s = (struct GenLevelScreen*)screen;
	struct TextInputWidget* selected = GenLevelScreen_SelectedInput(s);

	if (selected) InputWidget_SetText(&selected->base, str);
	return true;
}

static int GenLevelScreen_PointerDown(void* screen, int id, int x, int y) {
	struct GenLevelScreen* s = (struct GenLevelScreen*)screen;
	struct TextInputWidget* selected;
	s->selectedI = Screen_DoPointerDown(screen, id, x, y);

	selected = GenLevelScreen_SelectedInput(s);
	if (selected) OnscreenKeyboard_SetText(&selected->base.text);
	return TOUCH_TYPE_GUI;
}

static void GenLevelScreen_ContextLost(void* screen) {
	struct GenLevelScreen* s = (struct GenLevelScreen*)screen;
	Font_Free(&s->textFont);
	Screen_ContextLost(screen);
}

static void GenLevelScreen_ContextRecreated(void* screen) {
	struct GenLevelScreen* s  = (struct GenLevelScreen*)screen;
	struct FontDesc titleFont;
	Gui_MakeTitleFont(&titleFont);
	Gui_MakeBodyFont(&s->textFont);
	Screen_UpdateVb(screen);

	TextInputWidget_SetFont(&s->inputs[0], &s->textFont);
	TextInputWidget_SetFont(&s->inputs[1], &s->textFont);
	TextInputWidget_SetFont(&s->inputs[2], &s->textFont);
	TextInputWidget_SetFont(&s->inputs[3], &s->textFont);

	TextWidget_SetConst(&s->labels[0], "Ancho:",  &s->textFont);
	TextWidget_SetConst(&s->labels[1], "Alto:", &s->textFont);
	TextWidget_SetConst(&s->labels[2], "Altura:", &s->textFont);
	TextWidget_SetConst(&s->labels[3], "Semilla:",   &s->textFont);
	
	TextWidget_SetConst(&s->title,       "Generar nuevo nivel", &s->textFont);
	ButtonWidget_SetConst(&s->flatgrass, "Mundo plano",          &titleFont);
	ButtonWidget_SetConst(&s->vanilla,   "Vanilla",            &titleFont);
	ButtonWidget_SetConst(&s->cancel,    "Cancelar",             &titleFont);
	Font_Free(&titleFont);
}

static void GenLevelScreen_Update(void* screen, float delta) {
	struct GenLevelScreen* s = (struct GenLevelScreen*)screen;
	struct TextInputWidget* selected = GenLevelScreen_SelectedInput(s);
	int i;
	
	for (i = 0; i < GENLEVEL_NUM_INPUTS; i++)
	{
		s->inputs[i].base.showCaret = &s->inputs[i] == selected;
	}
	if (selected) selected->base.caretAccumulator += delta;
}

static void GenLevelScreen_Layout(void* screen) {
	struct GenLevelScreen* s = (struct GenLevelScreen*)screen;
	int i, y;
	for (i = 0; i < 4; i++) {
		y = (i - 2) * 40;
		Widget_SetLocation(&s->inputs[i], ANCHOR_CENTRE,     ANCHOR_CENTRE,   0, y);
		Widget_SetLocation(&s->labels[i], ANCHOR_CENTRE_MAX, ANCHOR_CENTRE, 110, y);
	}

	Widget_SetLocation(&s->title,     ANCHOR_CENTRE, ANCHOR_CENTRE,    0, -130);
	Widget_SetLocation(&s->flatgrass, ANCHOR_CENTRE, ANCHOR_CENTRE, -120,  100);
	Widget_SetLocation(&s->vanilla,   ANCHOR_CENTRE, ANCHOR_CENTRE,  120,  100);
	Menu_LayoutBack(&s->cancel);
}

static void GenLevelScreen_Init(void* screen) {
	struct GenLevelScreen* s = (struct GenLevelScreen*)screen;
	s->widgets    = s->__widgets;
	s->numWidgets = 0;
	s->maxWidgets = Array_Elems(s->__widgets);
	s->selectedI  = -1;

	GenLevelScreen_Make(s, 0, World.Width);
	GenLevelScreen_Make(s, 1, World.Height);
	GenLevelScreen_Make(s, 2, World.Length);
	GenLevelScreen_Make(s, 3, 0);

	TextWidget_Add(s,   &s->title);
	ButtonWidget_Add(s, &s->flatgrass, 200, GenLevelScreen_Flatgrass);
	ButtonWidget_Add(s, &s->vanilla,   200, GenLevelScreen_Notchy);
	AddPrimaryButton(s, &s->cancel,         Menu_SwitchPause);

	s->maxVertices = Screen_CalcDefaultMaxVertices(s);
}

static const struct ScreenVTABLE GenLevelScreen_VTABLE = {
	GenLevelScreen_Init,        GenLevelScreen_Update, Menu_CloseKeyboard,
	MenuScreen_Render2,         Screen_BuildMesh,
	Menu_InputDown,             Screen_InputUp,    GenLevelScreen_KeyPress, GenLevelScreen_TextChanged,
	GenLevelScreen_PointerDown, Screen_PointerUp,  Menu_PointerMove,        Screen_TMouseScroll,
	GenLevelScreen_Layout,      GenLevelScreen_ContextLost, GenLevelScreen_ContextRecreated,
	Menu_PadAxis
};
void GenLevelScreen_Show(void) {	
	struct GenLevelScreen* s = &GenLevelScreen;
	s->grabsInput = true;
	s->closable   = true;
	s->VTABLE     = &GenLevelScreen_VTABLE;
	Gui_Add((struct Screen*)s, GUI_PRIORITY_MENU);
}


/*########################################################################################################################*
*----------------------------------------------------ClassicGenScreen-----------------------------------------------------*
*#########################################################################################################################*/
static struct ClassicGenScreen {
	Screen_Body
	struct ButtonWidget btns[3], cancel;
	struct TextWidget title;
	struct Widget* __widgets[1 + 3 + 1];
} ClassicGenScreen;

static void ClassicGenScreen_Gen(int size) {
	RNGState rnd; 
	int seed;

	Random_SeedFromCurrentTime(&rnd);
	seed = Random_Next(&rnd, Int32_MaxValue);

	Gui_Remove((struct Screen*)&ClassicGenScreen);
	Gen_Start(&NotchyGen, seed, size, 64, size);
}

static void ClassicGenScreen_Small(void* a, void* b)  { ClassicGenScreen_Gen(128); }
static void ClassicGenScreen_Medium(void* a, void* b) { ClassicGenScreen_Gen(256); }
static void ClassicGenScreen_Huge(void* a, void* b)   { ClassicGenScreen_Gen(512); }

static void ClassicGenScreen_ContextRecreated(void* screen) {
	struct ClassicGenScreen* s = (struct ClassicGenScreen*)screen;
	struct FontDesc titleFont;

	Screen_UpdateVb(screen);
	Gui_MakeTitleFont(&titleFont);
	TextWidget_SetConst(&s->title, "Generar nuevo mapa", &titleFont);

	ButtonWidget_SetConst(&s->btns[0], "Chico",  &titleFont);
	ButtonWidget_SetConst(&s->btns[1], "Normal", &titleFont);
	ButtonWidget_SetConst(&s->btns[2], "Enorme",   &titleFont);
	ButtonWidget_SetConst(&s->cancel,  "Cancelar", &titleFont);
	Font_Free(&titleFont);
}

static void ClassicGenScreen_Layout(void* screen) {
	struct ClassicGenScreen* s = (struct ClassicGenScreen*)screen;
	Widget_SetLocation(&s->title,   ANCHOR_CENTRE, ANCHOR_CENTRE, 0, -150);
	Widget_SetLocation(&s->btns[0], ANCHOR_CENTRE, ANCHOR_CENTRE, 0, -100);
	Widget_SetLocation(&s->btns[1], ANCHOR_CENTRE, ANCHOR_CENTRE, 0,  -50);
	Widget_SetLocation(&s->btns[2], ANCHOR_CENTRE, ANCHOR_CENTRE, 0,    0);
	Widget_SetLocation(&s->cancel,  ANCHOR_CENTRE, ANCHOR_MAX,    0,   80);
}

static void ClassicGenScreen_Init(void* screen) {
	struct ClassicGenScreen* s = (struct ClassicGenScreen*)screen;
	s->widgets     = s->__widgets;
	s->numWidgets  = 0;
	s->maxWidgets  = Array_Elems(s->__widgets);

	TextWidget_Add(s,   &s->title);
	ButtonWidget_Add(s, &s->btns[0], 400, ClassicGenScreen_Small);
	ButtonWidget_Add(s, &s->btns[1], 400, ClassicGenScreen_Medium);
	ButtonWidget_Add(s, &s->btns[2], 400, ClassicGenScreen_Huge);
	AddPrimaryButton(s, &s->cancel,       Menu_SwitchPause);

	s->maxVertices = Screen_CalcDefaultMaxVertices(s);
}

static const struct ScreenVTABLE ClassicGenScreen_VTABLE = {
	ClassicGenScreen_Init,   Screen_NullUpdate,  Screen_NullFunc,
	MenuScreen_Render2,      Screen_BuildMesh,
	Menu_InputDown,          Screen_InputUp,     Screen_TKeyPress, Screen_TText,
	Menu_PointerDown,        Screen_PointerUp,   Menu_PointerMove, Screen_TMouseScroll,
	ClassicGenScreen_Layout, Screen_ContextLost, ClassicGenScreen_ContextRecreated,
	Menu_PadAxis
};
void ClassicGenScreen_Show(void) {
	struct ClassicGenScreen* s = &ClassicGenScreen;
	s->grabsInput = true;
	s->closable   = true;
	s->VTABLE     = &ClassicGenScreen_VTABLE;
	Gui_Add((struct Screen*)s, GUI_PRIORITY_MENU);
}


/*########################################################################################################################*
*----------------------------------------------------SaveLevelScreen------------------------------------------------------*
*#########################################################################################################################*/
static struct SaveLevelScreen {
	Screen_Body
	struct FontDesc titleFont, textFont;
	struct ButtonWidget save, file, cancel;
	struct TextInputWidget input;
	struct TextWidget desc;
	struct Widget* __widgets[3 + 1 + 1];
} SaveLevelScreen;

static void SaveLevelScreen_UpdateSave(struct SaveLevelScreen* s) {
	ButtonWidget_SetConst(&s->save, 
		s->save.optName ? "&cSobreescribir existente?" : "Guardar", &s->titleFont);
}

static void SaveLevelScreen_RemoveOverwrites(struct SaveLevelScreen* s) {
	if (s->save.optName) {
		s->save.optName = NULL;
		SaveLevelScreen_UpdateSave(s);
	}
}

static void SaveLevelScreen_OnInputTextChanged(void* elem) {
	SaveLevelScreen_RemoveOverwrites(&SaveLevelScreen);
}

static cc_result DoSaveMap(const cc_string* path, struct GZipState* state) {
	static const cc_string schematic = String_FromConst(".schematic");
	static const cc_string mine      = String_FromConst(".mine");
	struct Stream stream, compStream;
	cc_filepath raw_path;
	cc_result res;

	Platform_EncodePath(&raw_path, path);
	res = Stream_CreatePath(&stream, &raw_path);
	if (res) { Logger_IOWarn2(res, "Creando", &raw_path); return res; }

	GZip_MakeStream(&compStream, state, &stream);

	if (String_CaselessEnds(path, &schematic)) {
		res = Schematic_Save(&compStream);
	} else if (String_CaselessEnds(path, &mine)) {
		res = Dat_Save(&compStream);
	} else {
		res = Cw_Save(&compStream);
	}

	if (res) {
		stream.Close(&stream);
		Logger_IOWarn2(res, "Codificando", &raw_path); return res;
	}

	if ((res = compStream.Close(&compStream))) {
		stream.Close(&stream);
		Logger_IOWarn2(res, "Cerrando", &raw_path); return res;
	}

	res = stream.Close(&stream);
	if (res) { Logger_IOWarn2(res, "Cerrando", &raw_path); return res; }
	return 0;
}

static cc_result SaveLevelScreen_SaveMap(const cc_string* path) {
	struct GZipState* state;
	cc_result res;

	state = (struct GZipState*)Mem_TryAlloc(1, sizeof(struct GZipState));
	res   = ERR_OUT_OF_MEMORY;
	if (!state) { Logger_SysWarn(res, "reservando memoria temporal"); return res; }

	res = DoSaveMap(path, state);
	Mem_Free(state);
	if (res) return res;

	World.LastSave = Game.Time;
	Gui_ShowPauseMenu();
	return 0;
}

static void SaveLevelScreen_Save(void* screen, void* widget) { 
	struct SaveLevelScreen* s = (struct SaveLevelScreen*)screen;
	struct ButtonWidget* btn  = (struct ButtonWidget*)widget;
	cc_string path; char pathBuffer[FILENAME_SIZE];
	cc_string file = s->input.base.text;
	cc_filepath str;
	cc_result res;

	if (!file.length) {
		TextWidget_SetConst(&s->desc, "&ePor favor ingresa un nombre de archivo", &s->textFont);
		return;
	}

	String_InitArray(path, pathBuffer);
	String_Format1(&path, "maps/%s.cw", &file);
	String_Copy(&World.Name, &file);

	Platform_EncodePath(&str, &path);
	if (File_Exists(&str) && !btn->optName) {
		btn->optName = "";
		SaveLevelScreen_UpdateSave(s);
		return;
	}
		
	SaveLevelScreen_RemoveOverwrites(s);
	if ((res = SaveLevelScreen_SaveMap(&path))) return;

	Chat_Add1("&eMapa guardado en: %s", &path);
	CPE_SendNotifyAction(NOTIFY_ACTION_LEVEL_SAVED, 0);
}

static void SaveLevelScreen_UploadCallback(const cc_string* path) {
	cc_result res = SaveLevelScreen_SaveMap(path);
	if (!res) {
		Chat_Add1("&eMapa guardado en: %s", path);
		CPE_SendNotifyAction(NOTIFY_ACTION_LEVEL_SAVED, 0);
	}
}

static void SaveLevelScreen_File(void* screen, void* b) {
	static const char* const titles[] = {
		"Mapa de ClassiCube", "Esquema de Minecraft", "Mapa Minecraft classic", NULL
	};
	static const char* const filters[] = {
		".cw", ".schematic", ".mine", NULL
	};
	struct SaveLevelScreen* s = (struct SaveLevelScreen*)screen;
	struct SaveFileDialogArgs args;
	cc_result res;

	args.filters     = filters;
	args.titles      = titles;
	args.defaultName = s->input.base.text;
	args.Callback    = SaveLevelScreen_UploadCallback;

	res = Window_SaveFileDialog(&args);
	if (res == SFD_ERR_NEED_DEFAULT_NAME) {
		TextWidget_SetConst(&s->desc, "&ePor favor ingresa un nombre de archivo", &s->textFont);
	} else if (res) {
		Logger_SimpleWarn(res, "mostrando dialogo de guardado");
	}
}

static int SaveLevelScreen_KeyPress(void* screen, char keyChar) {
	struct SaveLevelScreen* s = (struct SaveLevelScreen*)screen;
	InputWidget_Append(&s->input.base, keyChar);
	return true;
}

static int SaveLevelScreen_TextChanged(void* screen, const cc_string* str) {
	struct SaveLevelScreen* s = (struct SaveLevelScreen*)screen;
	InputWidget_SetText(&s->input.base, str);
	return true;
}

static int SaveLevelScreen_KeyDown(void* screen, int key, struct InputDevice* device) {
	struct SaveLevelScreen* s = (struct SaveLevelScreen*)screen;
	int handled;
	
	handled = Menu_DoInputDown(s, key, device);
	/* Pressing Enter in general triggers save */
	if (!handled && InputDevice_IsEnter(key, device))
		SaveLevelScreen_Save(s, &s->save);

	return Screen_InputDown(s, key, device);
}

static void SaveLevelScreen_ContextLost(void* screen) {
	struct SaveLevelScreen* s = (struct SaveLevelScreen*)screen;
	Font_Free(&s->titleFont);
	Font_Free(&s->textFont);
	Screen_ContextLost(screen);
}

static void SaveLevelScreen_ContextRecreated(void* screen) {
	struct SaveLevelScreen* s = (struct SaveLevelScreen*)screen;
	Gui_MakeTitleFont(&s->titleFont);
	Gui_MakeBodyFont(&s->textFont);

	Screen_UpdateVb(screen);
	SaveLevelScreen_UpdateSave(s);

	TextInputWidget_SetFont(&s->input,                &s->textFont);
	ButtonWidget_SetConst(&s->cancel, "Cancelar",       &s->titleFont);
#ifdef CC_BUILD_WEB
	ButtonWidget_SetConst(&s->file,   "Descargar",     &s->titleFont);
#else
	ButtonWidget_SetConst(&s->file,   "Guardar archivo...", &s->titleFont);
#endif
}

static void SaveLevelScreen_Update(void* screen, float delta) {
	struct SaveLevelScreen* s = (struct SaveLevelScreen*)screen;
	s->input.base.caretAccumulator += delta;
}

static void SaveLevelScreen_Layout(void* screen) {
	struct SaveLevelScreen* s = (struct SaveLevelScreen*)screen;
	Widget_SetLocation(&s->input, ANCHOR_CENTRE, ANCHOR_CENTRE, 0, -30);
	Widget_SetLocation(&s->save,  ANCHOR_CENTRE, ANCHOR_CENTRE, 0,  20);
	Widget_SetLocation(&s->desc,  ANCHOR_CENTRE, ANCHOR_CENTRE, 0,  65);

	Widget_SetLocation(&s->file, ANCHOR_CENTRE, ANCHOR_MAX, 0, 70);
	Menu_LayoutBack(&s->cancel);
}

static void SaveLevelScreen_Init(void* screen) {
	struct SaveLevelScreen* s = (struct SaveLevelScreen*)screen;
	struct MenuInputDesc desc;
	
	s->widgets     = s->__widgets;
	s->numWidgets  = 0;
	s->maxWidgets  = Array_Elems(s->__widgets);
	MenuInput_Path(desc);
	
	ButtonWidget_Add(s, &s->save, 400, SaveLevelScreen_Save);
	ButtonWidget_Add(s, &s->file, 400, SaveLevelScreen_File);

	AddPrimaryButton(s, &s->cancel, Menu_SwitchPause);
	TextInputWidget_Add(s, &s->input, 400, &World.Name, &desc);	
	Menu_SelectWidget((struct Screen*)s, 3); /* s->input */

	TextWidget_Add(s, &s->desc);
	s->input.onscreenPlaceholder = "Nombre de mapa";
	s->input.base.OnTextChanged  = SaveLevelScreen_OnInputTextChanged;

	s->maxVertices = Screen_CalcDefaultMaxVertices(s);
}

static const struct ScreenVTABLE SaveLevelScreen_VTABLE = {
	SaveLevelScreen_Init,    SaveLevelScreen_Update, Menu_CloseKeyboard,
	MenuScreen_Render2,      Screen_BuildMesh,
	SaveLevelScreen_KeyDown, Screen_InputUp,   SaveLevelScreen_KeyPress, SaveLevelScreen_TextChanged,
	Menu_PointerDown,        Screen_PointerUp, Menu_PointerMove,         Screen_TMouseScroll,
	SaveLevelScreen_Layout,  SaveLevelScreen_ContextLost, SaveLevelScreen_ContextRecreated
};
void SaveLevelScreen_Show(void) {
	struct SaveLevelScreen* s = &SaveLevelScreen;
	s->grabsInput = true;
	s->closable   = true;
	s->VTABLE = &SaveLevelScreen_VTABLE;

	Gui_Add((struct Screen*)s, GUI_PRIORITY_MENU);
	TextInputWidget_OpenKeyboard(&s->input, NULL);
}


/*########################################################################################################################*
*---------------------------------------------------TexturePackScreen-----------------------------------------------------*
*#########################################################################################################################*/
static void TexturePackScreen_EntryClick(void* screen, void* widget) {
	struct ListScreen* s = (struct ListScreen*)screen;
	cc_string file = ListScreen_UNSAFE_GetCur(s, widget);
	cc_result res;

	TexturePack_SetDefault(&file);
	TexturePack_Url.length = 0;
	res = TexturePack_ExtractCurrent(true);

	CPE_SendNotifyAction(NOTIFY_ACTION_TEXTURE_PACK_CHANGED, NOTIFY_ACTION_VALUE__TEXTURE_CHANGE_FROM_USER);

	/* FileNotFound error may be because user deleted .zips from disc */
	if (res != ReturnCode_FileNotFound) return;
	Chat_AddRaw("&eRecargando lista de texturas (puede estar desactualizada)");
	ListScreen_Reload(s);
}

static void TexturePackScreen_FilterFiles(const cc_string* path, void* obj, int isDirectory) {
	static const cc_string zip = String_FromConst(".zip");
	cc_string relPath = *path;

	if (isDirectory) {
		Directory_Enum(path, obj, TexturePackScreen_FilterFiles);
	} else if (String_CaselessEnds(path, &zip)) {
		Utils_UNSAFE_TrimFirstDirectory(&relPath);
		StringsBuffer_Add((struct StringsBuffer*)obj, &relPath);
	}
}

static void TexturePackScreen_LoadEntries(struct ListScreen* s) {
	static const cc_string path = String_FromConst("texpacks");
	Directory_Enum(&path, &s->entries, TexturePackScreen_FilterFiles);
	StringsBuffer_Sort(&s->entries);
}

static void TexturePackScreen_UploadCallback(const cc_string* path) {
#ifdef CC_BUILD_WEB
	cc_string relPath = *path;
	Utils_UNSAFE_GetFilename(&relPath);

	ListScreen_Reload(&ListScreen);
	TexturePack_SetDefault(&relPath);
#else
	String_Copy(&TexturePack_Path, path);
#endif
	TexturePack_ExtractCurrent(true);
}

static void TexturePackScreen_ActionFunc(void* s, void* w) {
	static const char* const filters[] = { 
		".zip", NULL 
	};
	static struct OpenFileDialogArgs args = {
		"Paquetes de texturas", filters,
		TexturePackScreen_UploadCallback,
		OFD_UPLOAD_PERSIST, "texpacks"
	};

	cc_result res = Window_OpenFileDialog(&args);
	if (res) Logger_SimpleWarn(res, "mostrando dialogo de abrir");
}

static void TexturePackScreen_ClearCache(void* s, void* w) {
	int count = TextureCache_Clear();
	Chat_Add1("&eCache de texturas limpiada (%i archivos)", &count);
}

void TexturePackScreen_Show(void) {
	struct ListScreen* s = &ListScreen;
	s->titleText   = "Selecciona paquete de texturas";
#ifdef CC_BUILD_WEB
	s->actionText = "Subir";
#else
	s->actionText = "Cargar archivo...";
#endif

	s->ActionClick = TexturePackScreen_ActionFunc;
	s->LoadEntries = TexturePackScreen_LoadEntries;
	s->EntryClick  = TexturePackScreen_EntryClick;
	s->DoneClick   = Menu_SwitchPause;
	s->UpdateEntry = ListScreen_UpdateEntry;
	ListScreen_ShowCore("Limpiar cache", TexturePackScreen_ClearCache);
}


/*########################################################################################################################*
*--------------------------------------------------ScreenshotsScreen------------------------------------------------------*
*#########################################################################################################################*/
#define SHOTS_DIR "screenshots"

static void ScreenshotsScreen_Filter(const cc_string* path, void* obj, int isDirectory) {
	static const cc_string png = String_FromConst(".png");
	cc_string relPath = *path;

	/* Las carpetas dentro de screenshots/ no se revisan */
	if (isDirectory) return;
	if (!String_CaselessEnds(path, &png)) return;

	Utils_UNSAFE_TrimFirstDirectory(&relPath);
	StringsBuffer_Add((struct StringsBuffer*)obj, &relPath);
}

static void ScreenshotsScreen_LoadEntries(struct ListScreen* s) {
	static const cc_string path = String_FromConst(SHOTS_DIR);
	struct StringsBuffer sorted;
	cc_string entry;
	int i;

	Directory_Enum(&path, &s->entries, ScreenshotsScreen_Filter);
	StringsBuffer_Sort(&s->entries);

	/* las mas nuevas primero */
	Mem_Set(&sorted, 0, sizeof(sorted));
	for (i = s->entries.count - 1; i >= 0; i--)
	{
		entry = StringsBuffer_UNSAFE_Get(&s->entries, i);
		StringsBuffer_Add(&sorted, &entry);
	}
	StringsBuffer_Clear(&s->entries);
	s->entries = sorted;
}

static void ScreenshotsScreen_EntryClick(void* screen, void* widget) {
	struct ListScreen* s     = (struct ListScreen*)screen;
	struct ButtonWidget* btn = (struct ButtonWidget*)widget;
	int index = s->currentIndex + btn->meta.val;

	if (index < 0 || index >= s->entries.count) return;
	ImageOverlay_ShowFile(index);
}

static void ScreenshotsScreen_Refresh(void* s, void* w) {
	ListScreen_Reload((struct ListScreen*)s);
}

void ScreenshotsScreen_Show(void) {
	struct ListScreen* s = &ListScreen;
	s->titleText   = "Capturas de pantalla";
	s->actionText  = "Actualizar lista";

	s->ActionClick = ScreenshotsScreen_Refresh;
	s->LoadEntries = ScreenshotsScreen_LoadEntries;
	s->EntryClick  = ScreenshotsScreen_EntryClick;
	s->DoneClick   = Menu_SwitchPause;
	s->UpdateEntry = ListScreen_UpdateEntry;
	ListScreen_Show();
}


/*########################################################################################################################*
*----------------------------------------------------FontListScreen-------------------------------------------------------*
*#########################################################################################################################*/
static void FontListScreen_EntryClick(void* screen, void* widget) {
	struct ListScreen* s = (struct ListScreen*)screen;
	cc_string fontName   = ListScreen_UNSAFE_GetCur(s, widget);

	Options_Set(OPT_FONT_NAME, &fontName);
	SysFont_SetDefault(&fontName);
}

static void FontListScreen_UpdateEntry(struct ListScreen* s, struct ButtonWidget* button, const cc_string* text) {
	struct FontDesc font;
	cc_result res;

	if (String_CaselessEqualsConst(text, LISTSCREEN_EMPTY)) {
		ButtonWidget_Set(button, text, &s->font); return;
	}
	res = SysFont_Make(&font, text, 16, FONT_FLAGS_NONE);

	if (!res) {
		ButtonWidget_Set(button, text, &font);
	} else {
		Logger_SimpleWarn2(res, "creando fuente", text);
		ButtonWidget_Set(button, text, &s->font);
	}
	Font_Free(&font);
}

static void FontListScreen_LoadEntries(struct ListScreen* s) {
	SysFonts_GetNames(&s->entries);
	ListScreen_Select(s, SysFonts_UNSAFE_GetDefault());
}

static void FontListScreen_RegisterCallback(const cc_string* path) {
	Chat_Add1("Fuente cargada de %s", path);
}

static void FontListScreen_UploadCallback(const cc_string* path) { 
	cc_result res = SysFonts_Register(path, FontListScreen_RegisterCallback);

	if (res) {
		Logger_SimpleWarn2(res, "cargando fuente de", path);
	} else {
		SysFonts_SaveCache();
	}
}

static void FontListScreen_ActionFunc(void* s, void* w) {
	static const char* const filters[] = {
		".ttf", ".otf", NULL
	};
	static struct OpenFileDialogArgs args = {
		"Archivos de fuente", filters,
		FontListScreen_UploadCallback,
		OFD_UPLOAD_DELETE, "tmp"
	};

	cc_result res = Window_OpenFileDialog(&args);
	if (res) Logger_SimpleWarn(res, "mostrando dialogo de abrir");
}

void FontListScreen_Show(void) {
	struct ListScreen* s = &ListScreen;
	s->titleText   = "Selecciona una fuente de texto";
	s->actionText  = "Seleccionar fuente...";
	s->ActionClick = FontListScreen_ActionFunc;

	s->LoadEntries = FontListScreen_LoadEntries;
	s->EntryClick  = FontListScreen_EntryClick;
	s->DoneClick   = Menu_SwitchGui;
	s->UpdateEntry = FontListScreen_UpdateEntry;
	ListScreen_Show();
}


/*########################################################################################################################*
*---------------------------------------------------HotkeyListScreen------------------------------------------------------*
*#########################################################################################################################*/
/* TODO: Hotkey added event for CPE */
static void HotkeyListScreen_EntryClick(void* screen, void* widget) {
	struct ListScreen* s = (struct ListScreen*)screen;
	struct HotkeyData h, original = { 0 };
	cc_string text, key, value;
	int trigger;
	int i, mods = 0;

	text = ListScreen_UNSAFE_GetCur(s, widget);

	String_UNSAFE_Separate(&text, '+', &key, &value);
	if (String_ContainsConst(&value, "Ctrl"))  mods |= HOTKEY_MOD_CTRL;
	if (String_ContainsConst(&value, "Shift")) mods |= HOTKEY_MOD_SHIFT;
	if (String_ContainsConst(&value, "Alt"))   mods |= HOTKEY_MOD_ALT;

	trigger = Utils_ParseEnum(&key, INPUT_NONE, Input_DisplayNames, INPUT_COUNT);
	for (i = 0; i < HotkeysText.count; i++) {
		h = HotkeysList[i];
		if (h.trigger == trigger && h.mods == mods) { original = h; break; }
	}

	EditHotkeyScreen_Show(original);
}

static void HotkeyListScreen_MakeFlags(int flags, cc_string* str) {
	if (flags & HOTKEY_MOD_CTRL)  String_AppendConst(str, " Ctrl");
	if (flags & HOTKEY_MOD_SHIFT) String_AppendConst(str, " Shift");
	if (flags & HOTKEY_MOD_ALT)   String_AppendConst(str, " Alt");
}

static void HotkeyListScreen_LoadEntries(struct ListScreen* s) {
	cc_string text; char textBuffer[STRING_SIZE];
	struct HotkeyData hKey;
	int i;
	String_InitArray(text, textBuffer);

	for (i = 0; i < HotkeysText.count; i++) {
		hKey = HotkeysList[i];
		text.length = 0;
		String_AppendConst(&text, Input_DisplayNames[hKey.trigger]);

		if (hKey.mods) {
			String_AppendConst(&text, " +");
			HotkeyListScreen_MakeFlags(hKey.mods, &text);
		}
		StringsBuffer_Add(&s->entries, &text);
	}
	StringsBuffer_Sort(&s->entries);
}

static void HotkeyListScreen_UpdateEntry(struct ListScreen* s, struct ButtonWidget* button, const cc_string* text) {
	if (text->length) ButtonWidget_Set(button, text, &s->font);
}

static void HotkeyListScreen_ActionFunc(void* s, void* w) {
	struct HotkeyData original = { 0 };
	EditHotkeyScreen_Show(original);
}

void HotkeyListScreen_Show(void) {
	struct ListScreen* s = &ListScreen;
	s->titleText   = "Modificar hotkey";
	s->actionText  = "Agregar hotkey...";
	
	s->ActionClick = HotkeyListScreen_ActionFunc;
	s->LoadEntries = HotkeyListScreen_LoadEntries;
	s->EntryClick  = HotkeyListScreen_EntryClick;
	s->DoneClick   = Menu_SwitchPause;
	s->UpdateEntry = HotkeyListScreen_UpdateEntry;
	ListScreen_Show();
}


/*########################################################################################################################*
*----------------------------------------------------LoadLevelScreen------------------------------------------------------*
*#########################################################################################################################*/
static void LoadLevelScreen_EntryClick(void* screen, void* widget) {
	cc_string path; char pathBuffer[FILENAME_SIZE];
	struct ListScreen* s = (struct ListScreen*)screen;
	cc_result res;

	cc_string relPath = ListScreen_UNSAFE_GetCur(s, widget);
	String_InitArray(path, pathBuffer);
	String_Format1(&path, "maps/%s", &relPath);
	res = Map_LoadFrom(&path);

	/* FileNotFound error may be because user deleted maps from disc */
	if (res != ReturnCode_FileNotFound) return;
	Chat_AddRaw("&eRecargando lista de niveles (puede estar desactualizada)");
	ListScreen_Reload(s);
}

static void LoadLevelScreen_FilterFiles(const cc_string* path, void* obj, int isDirectory) {
	struct MapImporter* imp = MapImporter_Find(path);
	cc_string relPath = *path;

	if (isDirectory) {
		Directory_Enum(path, obj, LoadLevelScreen_FilterFiles);
	} else if (imp) {
		Utils_UNSAFE_TrimFirstDirectory(&relPath);
		StringsBuffer_Add((struct StringsBuffer*)obj, &relPath);
	}
}

static void LoadLevelScreen_LoadEntries(struct ListScreen* s) {
	static const cc_string path = String_FromConst("maps");
	Directory_Enum(&path, &s->entries, LoadLevelScreen_FilterFiles);
	StringsBuffer_Sort(&s->entries);
}

static void LoadLevelScreen_UploadCallback(const cc_string* path) { Map_LoadFrom(path); }
static void LoadLevelScreen_ActionFunc(void* s, void* w) {
	static const char* const filters[] = { 
		".cw", ".dat", ".lvl", ".mine", ".fcm", ".mclevel", NULL 
	}; /* TODO not hardcode list */
	static struct OpenFileDialogArgs args = {
		"Archivos de mapa classic", filters,
		LoadLevelScreen_UploadCallback,
		OFD_UPLOAD_DELETE, "tmp"
	};

	cc_result res = Window_OpenFileDialog(&args);
	if (res) Logger_SimpleWarn(res, "mostrando dialogo de abrir");
}

void LoadLevelScreen_Show(void) {
	struct ListScreen* s = &ListScreen;
	s->titleText   = "Cargar nivel";
#ifdef CC_BUILD_WEB
	s->actionText = "Subir";
#else
	s->actionText = "Cargar archivo...";
#endif
	
	s->ActionClick = LoadLevelScreen_ActionFunc;
	s->LoadEntries = LoadLevelScreen_LoadEntries;
	s->EntryClick  = LoadLevelScreen_EntryClick;
	s->DoneClick   = Menu_SwitchPause;
	s->UpdateEntry = ListScreen_UpdateEntry;
	ListScreen_Show();
}


/*########################################################################################################################*
*----------------------------------------------------BindSourcesScreen----------------------------------------------------*
*#########################################################################################################################*/
static struct BindsSourceScreen {
	Screen_Body
	struct ButtonWidget btns[2], cancel;
	struct Widget* __widgets[3];
} BindsSourceScreen;
static struct InputDevice* bind_device;

static void BindsSourceScreen_ModeNormal(void* screen, void* b) {
	bind_device = &NormDevice;
	NormalBindingsScreen_Show();
}

static void BindsSourceScreen_ModeGamepad(void* screen, void* b) {
	bind_device = &Gamepad_Devices[0].base;
	NormalBindingsScreen_Show();
}

static void BindsSourceScreen_ContextRecreated(void* screen) {
	struct BindsSourceScreen* s = (struct BindsSourceScreen*)screen;
	struct FontDesc font;
	Gui_MakeTitleFont(&font);
	Screen_UpdateVb(screen);

	ButtonWidget_SetConst(&s->btns[0], "Teclado/Mouse",     &font);
	ButtonWidget_SetConst(&s->btns[1], "Gamepad/Control", &font);
	ButtonWidget_SetConst(&s->cancel,  "Cancelar",             &font);
	Font_Free(&font);
}

static void BindsSourceScreen_Layout(void* screen) {
	struct BindsSourceScreen* s = (struct BindsSourceScreen*)screen;
	Widget_SetLocation(&s->btns[0], ANCHOR_CENTRE, ANCHOR_CENTRE, 0, -25);
	Widget_SetLocation(&s->btns[1], ANCHOR_CENTRE, ANCHOR_CENTRE, 0,  25);
	Menu_LayoutBack(&s->cancel);
}

static void BindsSourceScreen_Init(void* screen) {
	struct BindsSourceScreen* s = (struct BindsSourceScreen*)screen;

	s->widgets     = s->__widgets;
	s->numWidgets  = 0;
	s->maxWidgets  = Array_Elems(s->__widgets);
	s->selectedI   = -1;

	ButtonWidget_Add(s, &s->btns[0], 300, BindsSourceScreen_ModeNormal);
	ButtonWidget_Add(s, &s->btns[1], 300, BindsSourceScreen_ModeGamepad);
	AddPrimaryButton(s, &s->cancel,       Menu_SwitchPause);

	s->maxVertices = Screen_CalcDefaultMaxVertices(s);
}

static const struct ScreenVTABLE BindsSourceScreen_VTABLE = {
	BindsSourceScreen_Init,    Screen_NullUpdate, Screen_NullFunc,
	MenuScreen_Render2,        Screen_BuildMesh,
	Menu_InputDown,            Screen_InputUp,    Screen_TKeyPress, Screen_TText,
	Menu_PointerDown,          Screen_PointerUp,  Menu_PointerMove, Screen_TMouseScroll,
	BindsSourceScreen_Layout,  Screen_ContextLost, BindsSourceScreen_ContextRecreated,
	Menu_PadAxis
};
void BindsSourceScreen_Show(void) {
	struct BindsSourceScreen* s = &BindsSourceScreen;
	s->grabsInput = true;
	s->closable   = true;
	s->VTABLE     = &BindsSourceScreen_VTABLE;
	Gui_Add((struct Screen*)s, GUI_PRIORITY_MENU);
}

static void SwitchBindsMain(void* s, void* w) {
	if (Input.Sources == (INPUT_SOURCE_NORMAL | INPUT_SOURCE_GAMEPAD)) {
		/* User needs to decide whether to configure mouse/keyboard or gamepad */
		BindsSourceScreen_Show();
	} else if (Input.Sources == INPUT_SOURCE_GAMEPAD) {
		bind_device = &Gamepad_Devices[0].base;
		NormalBindingsScreen_Show();
	} else {
		bind_device = &NormDevice;
		NormalBindingsScreen_Show();
	}
}


/*########################################################################################################################*
*---------------------------------------------------KeyBindsScreen-----------------------------------------------------*
*#########################################################################################################################*/
struct KeyBindsScreen;
typedef void (*InitKeyBindings)(struct KeyBindsScreen* s);
#define KEYBINDS_MAX_BTNS 12

static struct KeyBindsScreen {
	Screen_Body	
	int curI, bindsCount;
	const char* const* descs;
	const cc_uint8* binds;
	Widget_LeftClick leftPage, rightPage;
	int btnWidth, topY, arrowsY, leftLen;
	const char* titleText;
	const char* msgText;
	struct FontDesc titleFont;
	struct TextWidget title, msg;
	struct ButtonWidget back, left, right;
	struct ButtonWidget buttons[KEYBINDS_MAX_BTNS];
	struct Widget* __widgets[KEYBINDS_MAX_BTNS + 5];
} KeyBindsScreen;

static void KeyBindsScreen_Update(struct KeyBindsScreen* s, int i) {
	cc_string text; char textBuffer[STRING_SIZE];
	BindMapping curBind; 

	String_InitArray(text, textBuffer);
	curBind = bind_device->currentBinds[s->binds[i]];

	String_Format4(&text, s->curI == i ? "> %c: %c%c%c <" : "%c: %c%c%c", 
		s->descs[i],
		Input_DisplayNames[curBind.button1],
		curBind.button2 ? " + " : "",
		curBind.button2 ? Input_DisplayNames[curBind.button2] : "");
		
	ButtonWidget_Set(&s->buttons[i], &text, &s->titleFont);
	s->dirty = true;
}

static cc_bool KeyBindsScreen_TriggerBinding(int key, struct InputDevice* device) {
	struct KeyBindsScreen* s = &KeyBindsScreen;
	InputBind bind;
	int idx;
	if (device->type != bind_device->type) return false;
	
	Input.DownHook = NULL;
	if (s->curI == -1) return false;
	bind = s->binds[s->curI];
	
	if (key == device->escapeButton) {
		InputBind_Reset(bind, bind_device);
	} else {
		InputBind_Set(bind, key, bind_device);
	}

	idx         = s->curI;
	s->curI     = -1;
	s->closable = true;
	KeyBindsScreen_Update(s, idx);
	return true;
}

static void KeyBindsScreen_OnBindingClick(void* screen, void* widget) {
	struct KeyBindsScreen* s = (struct KeyBindsScreen*)screen;
	struct ButtonWidget* btn = (struct ButtonWidget*)widget;
	int old;
	
	Input.DownHook = NULL;
	old         = s->curI;
	s->curI     = (int)btn->meta.val;
	s->closable = false;

	KeyBindsScreen_Update(s, s->curI);
	/* previously selected a different button for binding */
	if (old >= 0) KeyBindsScreen_Update(s, old);
	Input.DownHook = KeyBindsScreen_TriggerBinding;
}

static void KeyBindsScreen_ContextLost(void* screen) {
	struct KeyBindsScreen* s = (struct KeyBindsScreen*)screen;
	Font_Free(&s->titleFont);
	Screen_ContextLost(screen);
}

static void KeyBindsScreen_ContextRecreated(void* screen) {
	struct KeyBindsScreen* s = (struct KeyBindsScreen*)screen;
	struct FontDesc textFont;
	int i;

	Screen_UpdateVb(screen);
	Gui_MakeTitleFont(&s->titleFont);
	Gui_MakeBodyFont(&textFont);
	for (i = 0; i < s->bindsCount; i++) { KeyBindsScreen_Update(s, i); }

	TextWidget_SetConst(&s->title, s->titleText, &s->titleFont);
	TextWidget_SetConst(&s->msg,   s->msgText,   &textFont);
	ButtonWidget_SetConst(&s->back, "Listo",      &s->titleFont);

	Font_Free(&textFont);
	if (!s->leftPage && !s->rightPage) return;	
	ButtonWidget_SetConst(&s->left,  "<", &s->titleFont);
	ButtonWidget_SetConst(&s->right, ">", &s->titleFont);
}

static void KeyBindsScreen_Layout(void* screen) {
	struct KeyBindsScreen* s = (struct KeyBindsScreen*)screen;
	int i, x, y, xDir, leftLen;
	x = s->btnWidth / 2 + 5;
	y = s->topY;
	
	leftLen = s->leftLen;
	for (i = 0; i < s->bindsCount; i++) {
		if (i == leftLen) y = s->topY; /* reset y for next column */
		xDir = leftLen == -1 ? 0 : (i < leftLen ? -1 : 1);

		Widget_SetLocation(&s->buttons[i], ANCHOR_CENTRE, ANCHOR_CENTRE, x * xDir, y);
		y += 50; /* distance between buttons */
	}

	Widget_SetLocation(&s->title, ANCHOR_CENTRE, ANCHOR_CENTRE, 0, -180);
	Widget_SetLocation(&s->msg,   ANCHOR_CENTRE, ANCHOR_CENTRE, 0,  100);
	Menu_LayoutBack(&s->back);
	
	Widget_SetLocation(&s->left,  ANCHOR_CENTRE, ANCHOR_CENTRE, -s->btnWidth - 35, s->arrowsY);
	Widget_SetLocation(&s->right, ANCHOR_CENTRE, ANCHOR_CENTRE,  s->btnWidth + 35, s->arrowsY);
}

static void KeyBindsScreen_Init(void* screen) {
	struct KeyBindsScreen* s = (struct KeyBindsScreen*)screen;
	int i;
	s->widgets     = s->__widgets;
	s->numWidgets  = 0;
	s->maxWidgets  = Array_Elems(s->__widgets);
	s->curI        = -1;

	for (i = 0; i < s->bindsCount; i++) 
	{
		ButtonWidget_Add(s, &s->buttons[i], s->btnWidth, KeyBindsScreen_OnBindingClick);
		s->widgets[i] = (struct Widget*)&s->buttons[i];
		s->buttons[i].meta.val = i;
	}

	TextWidget_Add(s,   &s->title);
	TextWidget_Add(s,   &s->msg);
	AddPrimaryButton(s, &s->back, Gui.ClassicMenu ? Menu_SwitchClassicOptions : Menu_SwitchOptions);

	if (s->leftPage || s->rightPage) {
		ButtonWidget_Add(s, &s->left,  40, s->leftPage);
		ButtonWidget_Add(s, &s->right, 40, s->rightPage);
		Widget_SetDisabled(&s->left,   !s->leftPage);
		Widget_SetDisabled(&s->right,  !s->rightPage);
	}

	s->maxVertices = Screen_CalcDefaultMaxVertices(s);
}

static void KeyBindsScreen_Free(void* screen) {
	Input.DownHook = NULL;
}

static const struct ScreenVTABLE KeyBindsScreen_VTABLE = {
	KeyBindsScreen_Init,    Screen_NullUpdate, KeyBindsScreen_Free,  
	MenuScreen_Render2,     Screen_BuildMesh,
	Menu_InputDown,         Screen_InputUp,    Screen_TKeyPress, Screen_TText,
	Menu_PointerDown,       Screen_PointerUp,  Menu_PointerMove, Screen_TMouseScroll,
	KeyBindsScreen_Layout,  KeyBindsScreen_ContextLost, KeyBindsScreen_ContextRecreated,
	Menu_PadAxis
};

static void KeyBindsScreen_Reset(Widget_LeftClick left, Widget_LeftClick right, int btnWidth) {
	struct KeyBindsScreen* s = &KeyBindsScreen;
	s->leftPage  = left;
	s->rightPage = right;
	s->btnWidth  = btnWidth;
	s->msgText   = "";
}
static void KeyBindsScreen_SetLayout(int topY, int arrowsY, int leftLen) {
	struct KeyBindsScreen* s = &KeyBindsScreen;
	s->topY    = topY;
	s->arrowsY = arrowsY;
	s->leftLen = leftLen;
}
static void KeyBindsScreen_Show(int bindsCount, const cc_uint8* binds, const char* const* descs, const char* title) {
	struct KeyBindsScreen* s = &KeyBindsScreen;
	s->grabsInput = true;
	s->closable   = true;
	s->VTABLE     = &KeyBindsScreen_VTABLE;

	s->titleText  = title;
	s->bindsCount = bindsCount;
	s->binds      = binds;
	s->descs      = descs;
	Gui_Add((struct Screen*)s, GUI_PRIORITY_MENU);
}


/*########################################################################################################################*
*------------------------------------------------ClassicBindingsScreen----------------------------------------------------*
*#########################################################################################################################*/
void ClassicBindingsScreen_Show(void) {
	static const cc_uint8 binds[]    = { BIND_FORWARD, BIND_BACK, BIND_JUMP, BIND_CHAT, BIND_SET_SPAWN, BIND_LEFT, BIND_RIGHT, BIND_INVENTORY, BIND_FOG, BIND_RESPAWN };
	static const char* const descs[] = { "Adelante", "Atras", "Saltar", "Chat", "Guardar pos.", "Izquierda", "Derecha", "Construir", "Alt. niebla", "Cargar pos." };
	bind_device = Input.Sources == INPUT_SOURCE_GAMEPAD ? &Gamepad_Devices[0].base : &NormDevice;

	if (Game_ClassicHacks) {
		KeyBindsScreen_Reset(NULL, Menu_SwitchBindsClassicHacks, 260);
	} else {
		KeyBindsScreen_Reset(NULL,                         NULL, 300);
	}
	KeyBindsScreen_SetLayout(-140, -40, 5);
	KeyBindsScreen_Show(Array_Elems(binds), binds, descs, 
						Game_ClassicHacks ? "Controles normales" : "Controles");
}


/*########################################################################################################################*
*----------------------------------------------ClassicHacksBindingsScreen-------------------------------------------------*
*#########################################################################################################################*/
void ClassicHacksBindingsScreen_Show(void) {
	static const cc_uint8 binds[6]    = { BIND_SPEED, BIND_NOCLIP, BIND_HALF_SPEED, BIND_FLY, BIND_FLY_UP, BIND_FLY_DOWN };
	static const char* const descs[6] = { "Velocidad", "Noclip", "Media vel.", "Volar", "Subir", "Bajar" };
	bind_device = Input.Sources == INPUT_SOURCE_GAMEPAD ? &Gamepad_Devices[0].base : &NormDevice;

	KeyBindsScreen_Reset(Menu_SwitchBindsClassic, NULL, 260);
	KeyBindsScreen_SetLayout(-90, -40, 3);
	KeyBindsScreen_Show(Array_Elems(binds), binds, descs, "Controles de trucos");
}


/*########################################################################################################################*
*-------------------------------------------------NormalBindingsScreen----------------------------------------------------*
*#########################################################################################################################*/
void NormalBindingsScreen_Show(void) {
	static const cc_uint8 binds[]    = { BIND_FORWARD, BIND_BACK, BIND_JUMP, BIND_CHAT, BIND_SET_SPAWN, BIND_TABLIST, BIND_LEFT, BIND_RIGHT, BIND_INVENTORY, BIND_FOG, BIND_RESPAWN, BIND_SEND_CHAT };
	static const char* const descs[] = { "Adelante", "Atras", "Saltar", "Chat", "Fijar spawn", "Lista jug.", "Izquierda", "Derecha", "Inventario", "Alt. niebla", "Reaparecer", "Enviar chat" };
	
	KeyBindsScreen_Reset(NULL, Menu_SwitchBindsHacks, 250);
	KeyBindsScreen_SetLayout(-140, 10, 6);
	KeyBindsScreen_Show(Array_Elems(binds), binds, descs, "Controles normales");
}


/*########################################################################################################################*
*--------------------------------------------------HacksBindingsScreen----------------------------------------------------*
*#########################################################################################################################*/
void HacksBindingsScreen_Show(void) {
	static const cc_uint8 binds[]    = { BIND_SPEED, BIND_NOCLIP, BIND_HALF_SPEED, BIND_ZOOM_SCROLL, BIND_FLY, BIND_FLY_UP, BIND_FLY_DOWN, BIND_THIRD_PERSON };
	static const char* const descs[] = { "Velocidad", "Noclip", "Media vel.", "Zoom scroll", "Volar", "Subir", "Bajar", "3ra persona" };
	
	KeyBindsScreen_Reset(Menu_SwitchBindsNormal, Menu_SwitchBindsOther, 260);
	KeyBindsScreen_SetLayout(-40, 10, 4);
	KeyBindsScreen_Show(Array_Elems(binds), binds, descs, "Controles de trucos");
}


/*########################################################################################################################*
*--------------------------------------------------OtherBindingsScreen----------------------------------------------------*
*#########################################################################################################################*/
void OtherBindingsScreen_Show(void) {
	static const cc_uint8 binds[]     = { BIND_EXT_INPUT, BIND_HIDE_FPS, BIND_HIDE_GUI, BIND_HOTBAR_SWITCH, BIND_DROP_BLOCK,BIND_SCREENSHOT, BIND_FULLSCREEN, BIND_AXIS_LINES, BIND_AUTOROTATE, BIND_SMOOTH_CAMERA, BIND_IDOVERLAY, BIND_BREAK_LIQUIDS };
	static const char* const descs[]  = { "Chat extendido", "Ocultar FPS", "Ocultar GUI", "Cambiar hotbar", "Tirar bloque", "Captura", "Pant. completa", "Ver ejes", "Auto-rotar", "Camara suave", "ID de bloques", "Romper liquidos" };
	
	KeyBindsScreen_Reset(Menu_SwitchBindsHacks, Menu_SwitchBindsMouse, 260);
	KeyBindsScreen_SetLayout(-140, 10, 6);
	KeyBindsScreen_Show(Array_Elems(binds), binds, descs, "Otros controles");
}


/*########################################################################################################################*
*--------------------------------------------------MouseBindingsScreen----------------------------------------------------*
*#########################################################################################################################*/
void MouseBindingsScreen_Show(void) {
	static const cc_uint8 binds[]    = { BIND_DELETE_BLOCK, BIND_PICK_BLOCK, BIND_PLACE_BLOCK, BIND_LOOK_UP, BIND_LOOK_DOWN, BIND_LOOK_LEFT, BIND_LOOK_RIGHT };
	static const char* const descs[] = { "Romper bloque", "Copiar bloque", "Poner bloque", "Mirar arriba", "Mirar abajo", "Mirar izq.", "Mirar der." };

	KeyBindsScreen_Reset(Menu_SwitchBindsOther, Menu_SwitchBindsHotbar, 260);
	KeyBindsScreen_SetLayout(-140, 10, 3);
	KeyBindsScreen.msgText = "&ePresiona ESC para restablecer";
	KeyBindsScreen_Show(Array_Elems(binds), binds, descs, "Botones del mouse");
}


/*########################################################################################################################*
*-------------------------------------------------HotbarBindingsScreen----------------------------------------------------*
*#########################################################################################################################*/
void HotbarBindingsScreen_Show(void) {
	static const cc_uint8 binds[] = { BIND_HOTBAR_1,BIND_HOTBAR_2,BIND_HOTBAR_3, BIND_HOTBAR_4,BIND_HOTBAR_5,BIND_HOTBAR_6, BIND_HOTBAR_7,BIND_HOTBAR_8,BIND_HOTBAR_9,
										BIND_HOTBAR_LEFT, BIND_HOTBAR_RIGHT };
	static const char* const descs[] = { "Ranura 1","Ranura 2","Ranura 3", "Ranura 4","Ranura 5","Ranura 6", "Ranura 7","Ranura 8","Ranura 9", "Ranura izq.","Ranura der." };

	KeyBindsScreen_Reset(Menu_SwitchBindsMouse, NULL, 260);
	KeyBindsScreen_SetLayout(-140, 10, 6);
	KeyBindsScreen_Show(Array_Elems(binds), binds, descs, "Controles de hotbar");
}



/*########################################################################################################################*
*--------------------------------------------------MenuInputOverlay-------------------------------------------------------*
*#########################################################################################################################*/
static struct MenuInputOverlay {
	Screen_Body
	cc_bool screenMode;
	struct FontDesc textFont;
	struct ButtonWidget ok, Default;
	struct TextInputWidget input;
	struct MenuInputDesc* desc;
	MenuInputDone onDone;
	cc_string value; char valueBuffer[STRING_SIZE];
	struct Widget* __widgets[2 + 1];
} MenuInputOverlay;

void MenuInputOverlay_Close(cc_bool valid) {
	struct MenuInputOverlay* s = (struct MenuInputOverlay*)&MenuInputOverlay;
	Gui_Remove((struct Screen*)s);
	
	if (s->onDone) s->onDone(&s->input.base.text, valid);
	s->onDone = NULL;
}

static void MenuInputOverlay_EnterInput(struct MenuInputOverlay* s) {
	cc_bool valid = s->desc->VTABLE->IsValidValue(s->desc, &s->input.base.text);
	MenuInputOverlay_Close(valid);
}

static int MenuInputOverlay_KeyPress(void* screen, char keyChar) {
	struct MenuInputOverlay* s = (struct MenuInputOverlay*)screen;
	InputWidget_Append(&s->input.base, keyChar);
	return true;
}

static int MenuInputOverlay_TextChanged(void* screen, const cc_string* str) {
	struct MenuInputOverlay* s = (struct MenuInputOverlay*)screen;
	InputWidget_SetText(&s->input.base, str);
	return true;
}

static int MenuInputOverlay_KeyDown(void* screen, int key, struct InputDevice* device) {
	struct MenuInputOverlay* s = (struct MenuInputOverlay*)screen;

	int handled = Menu_DoInputDown(s, key, device);
	/* Pressing Enter triggers OK click */
	if (!handled && InputDevice_IsEnter(key, device))
		MenuInputOverlay_EnterInput(s);

	return Screen_InputDown(s, key, device);
}

static int MenuInputOverlay_PointerDown(void* screen, int id, int x, int y) {
	struct MenuInputOverlay* s = (struct MenuInputOverlay*)screen;
	return Screen_DoPointerDown(screen, id, x, y) >= 0 || s->screenMode;
}

static int MenuInputOverlay_PointerMove(void* screen, int id, int x, int y) {
	struct MenuInputOverlay* s = (struct MenuInputOverlay*)screen;
	return Menu_DoPointerMove(screen, id, x, y) >= 0 || s->screenMode;
}

static void MenuInputOverlay_OK(void* screen, void* widget) {
	struct MenuInputOverlay* s = (struct MenuInputOverlay*)screen;
	MenuInputOverlay_EnterInput(s);
}

static void MenuInputOverlay_Default(void* screen, void* widget) {
	cc_string value; char valueBuffer[STRING_SIZE];
	struct MenuInputOverlay* s = (struct MenuInputOverlay*)screen;

	String_InitArray(value, valueBuffer);
	s->desc->VTABLE->GetDefault(s->desc, &value);
	InputWidget_SetText(&s->input.base, &value);
}

static void MenuInputOverlay_Init(void* screen) {
	struct MenuInputOverlay* s = (struct MenuInputOverlay*)screen;
	s->widgets     = s->__widgets;
	s->numWidgets  = 0;
	s->maxWidgets  = Array_Elems(s->__widgets);

	ButtonWidget_Add(s,    &s->ok, Input_TouchMode ? 200 : 40, MenuInputOverlay_OK);
	ButtonWidget_Add(s,    &s->Default,              200, MenuInputOverlay_Default);
	TextInputWidget_Add(s, &s->input,                400, &s->value, s->desc);
	Menu_SelectWidget((struct Screen*)s, 2); /* s->input */

	if (s->desc->VTABLE == &IntInput_VTABLE) {
		s->input.onscreenType = KEYBOARD_TYPE_INTEGER;
	} else if (s->desc->VTABLE == &FloatInput_VTABLE) {
		s->input.onscreenType = KEYBOARD_TYPE_NUMBER;
	}

	s->maxVertices = Screen_CalcDefaultMaxVertices(s);
}

static void MenuInputOverlay_Update(void* screen, float delta) {
	struct MenuInputOverlay* s = (struct MenuInputOverlay*)screen;
	s->input.base.caretAccumulator += delta;
}

static void MenuInputOverlay_Render(void* screen, float delta) {
	struct MenuInputOverlay* s = (struct MenuInputOverlay*)screen;
	if (s->screenMode) Menu_RenderBounds();

	Screen_Render2Widgets(screen, delta);
}

static void MenuInputOverlay_Free(void* screen) {
	OnscreenKeyboard_Close();
}

static void MenuInputOverlay_Layout(void* screen) {
	struct MenuInputOverlay* s = (struct MenuInputOverlay*)screen;
	if (!Input_TouchMode) {
		Widget_SetLocation(&s->input,   ANCHOR_CENTRE, ANCHOR_CENTRE,    0, 110);
		Widget_SetLocation(&s->ok,      ANCHOR_CENTRE, ANCHOR_CENTRE,  240, 110);
		Widget_SetLocation(&s->Default, ANCHOR_CENTRE, ANCHOR_CENTRE,    0, 150);
	} else if (Window_Main.SoftKeyboard == SOFT_KEYBOARD_SHIFT) {
		Widget_SetLocation(&s->input,   ANCHOR_CENTRE, ANCHOR_MAX,       0,  65);
		Widget_SetLocation(&s->ok,      ANCHOR_CENTRE, ANCHOR_MAX,     120,  25);
		Widget_SetLocation(&s->Default, ANCHOR_CENTRE, ANCHOR_MAX,    -120,  25);
	} else {
		Widget_SetLocation(&s->input,   ANCHOR_CENTRE, ANCHOR_CENTRE,    0, 110);
		Widget_SetLocation(&s->ok,      ANCHOR_CENTRE, ANCHOR_CENTRE,  120, 150);
		Widget_SetLocation(&s->Default, ANCHOR_CENTRE, ANCHOR_CENTRE, -120, 150);
	}
}

static void MenuInputOverlay_ContextLost(void* screen) {
	struct MenuInputOverlay* s = (struct MenuInputOverlay*)screen;
	Font_Free(&s->textFont);
	Screen_ContextLost(s);
}

static void MenuInputOverlay_ContextRecreated(void* screen) {
	struct MenuInputOverlay* s = (struct MenuInputOverlay*)screen;
	struct FontDesc font;
	Gui_MakeTitleFont(&font);
	Gui_MakeBodyFont(&s->textFont);
	Screen_UpdateVb(s);

	TextInputWidget_SetFont(&s->input, &s->textFont);
	ButtonWidget_SetConst(&s->ok,      "OK",            &font);
	ButtonWidget_SetConst(&s->Default, "Valor por defecto", &font);
	Font_Free(&font);
}

static const struct ScreenVTABLE MenuInputOverlay_VTABLE = {
	MenuInputOverlay_Init,        MenuInputOverlay_Update, MenuInputOverlay_Free,
	MenuInputOverlay_Render,      Screen_BuildMesh,
	MenuInputOverlay_KeyDown,     Screen_InputUp,   MenuInputOverlay_KeyPress,    MenuInputOverlay_TextChanged,
	MenuInputOverlay_PointerDown, Screen_PointerUp, MenuInputOverlay_PointerMove, Screen_TMouseScroll,
	MenuInputOverlay_Layout,      MenuInputOverlay_ContextLost, MenuInputOverlay_ContextRecreated
};
void MenuInputOverlay_Show(struct MenuInputDesc* desc, const cc_string* value, MenuInputDone onDone, cc_bool screenMode) {
	struct MenuInputOverlay* s = &MenuInputOverlay;
	s->grabsInput = true;
	s->closable   = true;
	s->desc       = desc;
	s->onDone     = onDone;
	s->screenMode = screenMode;
	s->VTABLE     = &MenuInputOverlay_VTABLE;

	String_InitArray(s->value, s->valueBuffer);
	String_Copy(&s->value, value);
	Gui_Add((struct Screen*)s, GUI_PRIORITY_MENUINPUT);
}


/*########################################################################################################################*
*---------------------------------------------------------Overlay---------------------------------------------------------*
*#########################################################################################################################*/
static void Overlay_AddLabels(void* screen, struct TextWidget* labels) {
	int i;
	TextWidget_Add(screen, &labels[0]);
	for (i = 1; i < 4; i++) 
	{
		TextWidget_Add(screen, &labels[i]);
		labels[i].color = PackedCol_Make(224, 224, 224, 255);
	}
}

static void Overlay_LayoutLabels(struct TextWidget* labels) {
	int i;
	Widget_SetLocation(&labels[0],     ANCHOR_CENTRE, ANCHOR_CENTRE, 0, -120);
	for (i = 1; i < 4; i++) {
		Widget_SetLocation(&labels[i], ANCHOR_CENTRE, ANCHOR_CENTRE, 0, -70 + 20 * i);
	}
}

static void Overlay_LayoutMainButtons(struct ButtonWidget* btns) {
	Widget_SetLocation(&btns[0], ANCHOR_CENTRE, ANCHOR_CENTRE, -110, 30);
	Widget_SetLocation(&btns[1], ANCHOR_CENTRE, ANCHOR_CENTRE,  110, 30);
}


/*########################################################################################################################*
*------------------------------------------------------TexIdsOverlay------------------------------------------------------*
*#########################################################################################################################*/
static struct TexIdsOverlay {
	Screen_Body
	int xOffset, yOffset, tileSize, textVertices;
	struct TextAtlas idAtlas;
	struct TextWidget title;
	struct Widget* __widgets[1];
} TexIdsOverlay;

#define TEXIDS_MAX_ROWS_PER_PAGE 16
#define TEXIDS_MAX_PER_PAGE      (TEXIDS_MAX_ROWS_PER_PAGE * ATLAS2D_TILES_PER_ROW)
#define TEXIDS_TEXT_VERTICES (10 * 4 + 90 * 8 + 412 * 12) /* '0'-'9' + '10'-'99' + '100'-'511' */
#define TEXIDS_MAX_VERTICES (TEXTWIDGET_MAX + 4 * ATLAS1D_MAX_ATLASES + TEXIDS_TEXT_VERTICES)

static void TexIdsOverlay_Layout(void* screen) {
	struct TexIdsOverlay* s = (struct TexIdsOverlay*)screen;
	int size;

	size = Window_UI.Height / ATLAS2D_TILES_PER_ROW;
	size = (size / 8) * 8;
	Math_Clamp(size, 8, 40);

	s->xOffset  = Gui_CalcPos(ANCHOR_CENTRE, 0, size * Atlas2D.RowsCount,     Window_UI.Width);
	s->yOffset  = Gui_CalcPos(ANCHOR_CENTRE, 0, size * ATLAS2D_TILES_PER_ROW, Window_UI.Height);
	s->tileSize = size;

	/* Can't use vertical centreing here */
	Widget_SetLocation(&s->title, ANCHOR_CENTRE, ANCHOR_MIN, 0, 0);
	s->title.yOffset = s->yOffset - Display_ScaleY(30);
	Widget_Layout(&s->title);
}

static void TexIdsOverlay_ContextLost(void* screen) {
	struct TexIdsOverlay* s = (struct TexIdsOverlay*)screen;
	Screen_ContextLost(s);
	TextAtlas_Free(&s->idAtlas);
}

static void TexIdsOverlay_ContextRecreated(void* screen) {
	static const cc_string chars  = String_FromConst("0123456789");
	static const cc_string prefix = String_FromConst("f");
	struct TexIdsOverlay* s = (struct TexIdsOverlay*)screen;
	struct FontDesc textFont, titleFont;

	Screen_UpdateVb(screen);
	Font_Make(&textFont, 8, FONT_FLAGS_PADDING);
	Font_SetPadding(&textFont, 1);
	TextAtlas_Make(&s->idAtlas, &chars, &textFont, &prefix);
	Font_Free(&textFont);
	
	Gui_MakeTitleFont(&titleFont);
	TextWidget_SetConst(&s->title, "Muestra de referencia de ID de textura", &titleFont);
	Font_Free(&titleFont);
}

static void TexIdsOverlay_BuildTerrain(struct TexIdsOverlay* s, struct VertexTextured** ptr) {
	struct Texture tex;
	int baseLoc, xOffset;
	int i, row, size;

	size    = s->tileSize;
	baseLoc = 0;
	xOffset = s->xOffset;

	tex.uv.u1 = 0.0f; tex.uv.u2 = UV2_Scale;
	tex.width = size; tex.height = size;

	for (row = 0; row < Atlas2D.RowsCount; row += TEXIDS_MAX_ROWS_PER_PAGE) {
		for (i = 0; i < TEXIDS_MAX_PER_PAGE; i++) {

			tex.x = xOffset    + Atlas2D_TileX(i) * size;
			tex.y = s->yOffset + Atlas2D_TileY(i) * size;

			tex.uv.v1 = Atlas1D_RowId(i + baseLoc) * Atlas1D.InvTileSize;
			tex.uv.v2 = tex.uv.v1      + UV2_Scale * Atlas1D.InvTileSize;
			
			Gfx_Make2DQuad(&tex, PACKEDCOL_WHITE, ptr);
		}

		baseLoc += TEXIDS_MAX_PER_PAGE;
		xOffset += size * ATLAS2D_TILES_PER_ROW;
	}
}

static void TexIdsOverlay_BuildText(struct TexIdsOverlay* s, struct VertexTextured** ptr) {
	struct TextAtlas* idAtlas;
	struct VertexTextured* beg;
	int xOffset, size, row;
	int x, y, id = 0;

	size    = s->tileSize;
	xOffset = s->xOffset;
	idAtlas = &s->idAtlas;
	beg     = *ptr;
	
	for (row = 0; row < Atlas2D.RowsCount; row += TEXIDS_MAX_ROWS_PER_PAGE) {
		idAtlas->tex.y = s->yOffset + (size - idAtlas->tex.height);

		for (y = 0; y < ATLAS2D_TILES_PER_ROW; y++) {
			for (x = 0; x < ATLAS2D_TILES_PER_ROW; x++) {
				idAtlas->curX = xOffset + size * x + 3; /* offset text by 3 pixels */
				TextAtlas_AddInt(idAtlas, id++, ptr);
			}
			idAtlas->tex.y += size;
		}
		xOffset += size * ATLAS2D_TILES_PER_ROW;
	}	
	s->textVertices = (int)(*ptr - beg);
}

static void TexIdsOverlay_BuildMesh(void* screen) {
	struct TexIdsOverlay* s = (struct TexIdsOverlay*)screen;
	struct VertexTextured* data;
	struct VertexTextured** ptr;

	data = Screen_LockVb(s);
	ptr  = &data;

	Widget_BuildMesh(&s->title, ptr);
	TexIdsOverlay_BuildTerrain(s, ptr);
	TexIdsOverlay_BuildText(s, ptr);
	Gfx_UnlockDynamicVb(s->vb);
}

static int TexIdsOverlay_RenderTerrain(struct TexIdsOverlay* s, int offset) {
	int i, count = Atlas1D.TilesPerAtlas * 4;
	for (i = 0; i < Atlas1D.Count; i++) 
	{
		Atlas1D_Bind(i);

		Gfx_DrawVb_IndexedTris_Range(count, offset, DRAW_HINT_SPRITE);
		offset += count;
	}
	return offset;
}

static void TexIdsOverlay_OnAtlasChanged(void* screen) {
	struct TexIdsOverlay* s = (struct TexIdsOverlay*)screen;
	s->dirty = true;
	/* Atlas may have 256 or 512 textures, which changes s->xOffset */
	/* This can resize the position of the 'pages', so just re-layout */
	TexIdsOverlay_Layout(screen);
}

static void TexIdsOverlay_Init(void* screen) {
	struct TexIdsOverlay* s = (struct TexIdsOverlay*)screen;
	s->widgets     = s->__widgets;
	s->numWidgets  = 0;
	s->maxWidgets  = Array_Elems(s->__widgets);
	s->maxVertices = TEXIDS_MAX_VERTICES;

	TextWidget_Add(s, &s->title);
	Event_Register_(&TextureEvents.AtlasChanged, s, TexIdsOverlay_OnAtlasChanged);
}

static void TexIdsOverlay_Free(void* screen) {
	struct TexIdsOverlay* s = (struct TexIdsOverlay*)screen;
	Event_Unregister_(&TextureEvents.AtlasChanged, s, TexIdsOverlay_OnAtlasChanged);
}

static void TexIdsOverlay_Render(void* screen, float delta) {
	struct TexIdsOverlay* s = (struct TexIdsOverlay*)screen;
	int offset = 0;
	Menu_RenderBounds();

	Gfx_SetVertexFormat(VERTEX_FORMAT_TEXTURED);
	Gfx_BindDynamicVb(s->vb);

	offset = Widget_Render2(&s->title, offset);
	offset = TexIdsOverlay_RenderTerrain(s, offset);

	Gfx_BindTexture(s->idAtlas.tex.ID);
	Gfx_DrawVb_IndexedTris_Range(s->textVertices, offset, DRAW_HINT_RECT);
}

static int TexIdsOverlay_KeyDown(void* screen, int key, struct InputDevice* device) {
	return false;
}

static const struct ScreenVTABLE TexIdsOverlay_VTABLE = {
	TexIdsOverlay_Init,    Screen_NullUpdate, TexIdsOverlay_Free,
	TexIdsOverlay_Render,  TexIdsOverlay_BuildMesh,
	TexIdsOverlay_KeyDown, Screen_InputUp,    Screen_FKeyPress, Screen_FText,
	Menu_PointerDown,      Screen_PointerUp,  Menu_PointerMove, Screen_TMouseScroll,
	TexIdsOverlay_Layout,  TexIdsOverlay_ContextLost, TexIdsOverlay_ContextRecreated
};
void TexIdsOverlay_Show(void) {
	struct TexIdsOverlay* s = &TexIdsOverlay;
	s->grabsInput = true;
	s->closable   = true;
	s->VTABLE     = &TexIdsOverlay_VTABLE;
	Gui_Add((struct Screen*)s, GUI_PRIORITY_TEXIDS);
}


/*########################################################################################################################*
*-------------------------------------------------------LinkImage---------------------------------------------------------*
*#########################################################################################################################*/
#define LINKIMG_MAX_BYTES   (32 * 1024 * 1024)
#define LINKIMG_MAX_PIXELS  (64 * 1000 * 1000)

enum LinkImageState {
	LINKIMG_NONE, LINKIMG_HEAD, LINKIMG_LOADING, LINKIMG_READY,
	LINKIMG_TOOBIG, LINKIMG_NOSHOW, LINKIMG_FAILED
};

static struct LinkImage {
	int state, reqID;
	int width, height;
	GfxResourceID tex;
	cc_uint8* data;
	cc_uint32 size;
	cc_string url;
	char _urlBuffer[MAX_URL_LEN];
} linkImg;
/* true si la imagen viene de un archivo del disco (por ejemplo, una captura) y no de un enlace */
static cc_bool linkImgLocal;

cc_bool LinkImage_IsImageUrl(const cc_string* url) {
	static const cc_string ext = String_FromConst(".png");
	cc_string path = *url;
	int i;
	if (!Utils_IsUrlPrefix(url)) return false;

	i = String_IndexOf(&path, '?');
	if (i >= 0) path.length = i;
	i = String_IndexOf(&path, '#');
	if (i >= 0) path.length = i;
	return String_CaselessEnds(&path, &ext);
}

static void LinkImage_Free(void) {
	if (linkImg.state == LINKIMG_HEAD || linkImg.state == LINKIMG_LOADING) {
		Http_TryCancel(linkImg.reqID);
	}
	Gfx_DeleteTexture(&linkImg.tex);
	Mem_Free(linkImg.data);

	linkImg.data   = NULL;
	linkImg.size   = 0;
	linkImg.state  = LINKIMG_NONE;
	linkImg.width  = 0;
	linkImg.height = 0;
}

static void LinkImage_Request(const cc_string* url) {
	cc_string tmp; char tmpBuffer[MAX_URL_LEN];
	String_InitArray(tmp, tmpBuffer);
	String_Copy(&tmp, url);

	LinkImage_Free();
	linkImgLocal = false;
	String_InitArray(linkImg.url, linkImg._urlBuffer);
	String_Copy(&linkImg.url, &tmp);

	/* Primero se consulta el tamano con HEAD, para no bajar archivos enormes */
	linkImg.reqID = Http_AsyncGetHeaders(&linkImg.url, HTTP_FLAG_PRIORITY);
	linkImg.state = LINKIMG_HEAD;
}

static int LinkImage_Pow2(int value) {
	int p = 1;
	while (p < value) p <<= 1;
	return p;
}

static int LinkImage_MaxTexWidth(void)  { return Gfx.MaxTexWidth  ? Gfx.MaxTexWidth  : 2048; }
static int LinkImage_MaxTexHeight(void) { return Gfx.MaxTexHeight ? Gfx.MaxTexHeight : 2048; }

/* Crea la textura de la imagen (siempre con tamano potencia de 2) */
static cc_bool LinkImage_MakeTexture(struct Bitmap* src) {
	struct Bitmap dst;
	BitmapCol* srcRow;
	BitmapCol* dstRow;
	int dw, dh, x, y, sx, sy;

	/* Se estira a un tamano potencia de 2 (al dibujarla se vuelve a estirar a su proporcion original) */
	dw = LinkImage_Pow2(src->width);
	dh = LinkImage_Pow2(src->height);

	/* Si es mas grande que lo que soporta la GPU, se reduce (solo pasa con imagenes del disco) */
	while (!Gfx_CheckTextureSize(dw, dh, 0) && (dw > 16 || dh > 16))
	{
		if (dw > 16) dw >>= 1;
		if (dh > 16) dh >>= 1;
	}
	if (!Gfx_CheckTextureSize(dw, dh, 0)) return false;

	Bitmap_Allocate(&dst, dw, dh);
	for (y = 0; y < dh; y++)
	{
		sy     = (int)((cc_int64)y * src->height / dh);
		srcRow = Bitmap_GetRow(src, sy);
		dstRow = Bitmap_GetRow(&dst, y);

		for (x = 0; x < dw; x++)
		{
			sx = (int)((cc_int64)x * src->width / dw);
			dstRow[x] = srcRow[sx];
		}
	}

	linkImg.tex = Gfx_CreateTexture(&dst, TEXTURE_FLAG_MANAGED | TEXTURE_FLAG_BILINEAR, false);
	Mem_Free(dst.scan0);
	return linkImg.tex != 0;
}

static const cc_uint8 pngSig[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };

/* Con el archivo ya en linkImg.data (descargado o leido del disco), revisa que sea PNG */
/*  y crea la textura */
static void LinkImage_Finish(void) {
	struct Stream mem;
	struct Bitmap bmp;
	cc_uint32 w, h;
	cc_result res;

	if (!Mem_Equal(linkImg.data, pngSig, 8)) {
		Mem_Free(linkImg.data);
		linkImg.data  = NULL;
		linkImg.size  = 0;
		linkImg.state = LINKIMG_FAILED;
		return;
	}

	/* Ancho y alto estan en el chunk IHDR, se revisan antes de decodificar */
	w = Mem_ReadU32_BE(linkImg.data + 16);
	h = Mem_ReadU32_BE(linkImg.data + 20);
	linkImg.width  = (int)w;
	linkImg.height = (int)h;

	if (!w || !h) {
		linkImg.state = LINKIMG_NOSHOW;
		return;
	}
	/* Las imagenes de enlaces muy grandes se ofrecen para guardar o abrir en el navegador. */
	/* Las capturas del disco, en cambio, se reducen para poder verlas */
	if ((cc_uint64)w * h > LINKIMG_MAX_PIXELS ||
		(!linkImgLocal && (w > (cc_uint32)LinkImage_MaxTexWidth() || h > (cc_uint32)LinkImage_MaxTexHeight()))) {
		linkImg.state = LINKIMG_TOOBIG;
		return;
	}

	Stream_ReadonlyMemory(&mem, linkImg.data, linkImg.size);
	res = Png_Decode(&bmp, &mem);
	if (res) {
		Mem_Free(bmp.scan0);
		linkImg.state = LINKIMG_NOSHOW;
		return;
	}

	linkImg.state = LinkImage_MakeTexture(&bmp) ? LINKIMG_READY : LINKIMG_TOOBIG;
	Mem_Free(bmp.scan0);
}

/* Lee la imagen desde un archivo del disco */
static void LinkImage_RequestFile(const cc_string* path) {
	cc_string tmp; char tmpBuffer[MAX_URL_LEN];
	struct Stream stream;
	cc_uint32 size = 0;
	cc_result res;

	String_InitArray(tmp, tmpBuffer);
	String_Copy(&tmp, path);

	LinkImage_Free();
	linkImgLocal = true;
	String_InitArray(linkImg.url, linkImg._urlBuffer);
	String_Copy(&linkImg.url, &tmp);
	linkImg.state = LINKIMG_FAILED;

	res = Stream_OpenFile(&stream, &linkImg.url);
	if (res) return;

	res = stream.Length(&stream, &size);
	if (res || size < 24 || size > LINKIMG_MAX_BYTES) { stream.Close(&stream); return; }

	linkImg.data = (cc_uint8*)Mem_TryAlloc(size, 1);
	if (!linkImg.data) { stream.Close(&stream); return; }

	res = Stream_Read(&stream, linkImg.data, size);
	stream.Close(&stream);
	if (res) {
		Mem_Free(linkImg.data);
		linkImg.data = NULL;
		return;
	}

	linkImg.size = size;
	LinkImage_Finish();
}

static void LinkImage_Poll(void) {
	struct HttpRequest item;

	if (linkImg.state == LINKIMG_HEAD) {
		if (!Http_GetResult(linkImg.reqID, &item)) return;

		if (item.success && item.contentLength > LINKIMG_MAX_BYTES) {
			HttpRequest_Free(&item);
			linkImg.state = LINKIMG_FAILED;
			return;
		}
		HttpRequest_Free(&item);

		linkImg.reqID = Http_AsyncGetData(&linkImg.url, HTTP_FLAG_PRIORITY);
		linkImg.state = LINKIMG_LOADING;
		return;
	}
	if (linkImg.state != LINKIMG_LOADING) return;
	if (!Http_GetResult(linkImg.reqID, &item)) return;

	if (!item.success || item.size < 24 || item.size > LINKIMG_MAX_BYTES || !Mem_Equal(item.data, pngSig, 8)) {
		HttpRequest_Free(&item);
		linkImg.state = LINKIMG_FAILED;
		return;
	}

	/* Se guarda una copia del archivo, para poder guardarlo en disco despues */
	linkImg.data = (cc_uint8*)Mem_TryAlloc(item.size, 1);
	if (!linkImg.data) {
		HttpRequest_Free(&item);
		linkImg.state = LINKIMG_FAILED;
		return;
	}
	Mem_Copy(linkImg.data, item.data, item.size);
	linkImg.size = item.size;
	HttpRequest_Free(&item);

	LinkImage_Finish();
}

static void LinkImage_DrawTexture(GfxResourceID id, int x, int y, int w, int h) {
	struct Texture tex;
	tex.ID = id;
	tex.x  = x; tex.width  = w;
	tex.y  = y; tex.height = h;
	tex.uv.u1 = 0.0f; tex.uv.u2 = UV2_Scale;
	tex.uv.v1 = 0.0f; tex.uv.v2 = UV2_Scale;

	Gfx_Draw2DFlat(x - 2, y - 2, w + 4, h + 4, PackedCol_Make(255, 255, 255, 255));
	Gfx_SetVertexFormat(VERTEX_FORMAT_TEXTURED);
	Texture_Render(&tex);
}

/* Genera un nombre de archivo a partir de la URL */
static void LinkImage_FileName(cc_string* name) {
	cc_string path = linkImg.url, file;
	int i;
	char c;

	i = String_IndexOf(&path, '?');
	if (i >= 0) path.length = i;
	i = String_IndexOf(&path, '#');
	if (i >= 0) path.length = i;

	i = String_LastIndexOf(&path, '/');
	file = i >= 0 ? String_UNSAFE_SubstringAt(&path, i + 1) : path;
	i = String_LastIndexOf(&file, '.');
	if (i > 0) file.length = i;

	for (i = 0; i < file.length && name->length < 40; i++)
	{
		c = file.buffer[i];
		if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_') {
			String_Append(name, c);
		} else {
			String_Append(name, '_');
		}
	}
	if (!name->length) String_AppendConst(name, "imagen");
}


/*########################################################################################################################*
*------------------------------------------------------ImageOverlay-------------------------------------------------------*
*#########################################################################################################################*/
static struct ImageOverlay {
	Screen_Body
	int lastState;
	cc_bool fileMode;
	int fileIndex;
	struct ButtonWidget save, browser, close;
	struct TextWidget title, status, hint;
	cc_string msg;
	char _msgBuffer[STRING_SIZE];
	struct Widget* __widgets[6];
} ImageOverlay;

static void ImageOverlay_UpdateStatus(struct ImageOverlay* s);

static void ImageOverlay_Close(void* screen, void* b) {
	Gui_Remove((struct Screen*)screen);
}

static void ImageOverlay_Step(struct ImageOverlay* s, int delta);

static void ImageOverlay_Browser(void* screen, void* b) {
	struct ImageOverlay* s = (struct ImageOverlay*)screen;
	cc_result res;
	if (s->fileMode) { ImageOverlay_Step(s, 1); return; }
	s->msg.length = 0;

	if (!Process_OpenSupported) {
		String_AppendConst(&s->msg, "&cNo se puede abrir el navegador aqui");
	} else {
		res = Process_StartOpen(&linkImg.url);
		if (res) Logger_SimpleWarn2(res, "abriendo URL en el navegador", &linkImg.url);
		else String_AppendConst(&s->msg, "&aAbierta en el navegador");
	}
	ImageOverlay_UpdateStatus(s);
}

static void ImageOverlay_Save(void* screen, void* b) {
	struct ImageOverlay* s = (struct ImageOverlay*)screen;
	cc_string name; char nameBuffer[STRING_SIZE];
	cc_string path; char pathBuffer[FILENAME_SIZE];
	cc_filepath raw;
	struct Stream stream;
	cc_result res;
	int i;

	if (s->fileMode) { ImageOverlay_Step(s, -1); return; }
	s->msg.length = 0;
	if (!linkImg.data) {
		String_AppendConst(&s->msg, "&cNo hay imagen para guardar");
		ImageOverlay_UpdateStatus(s); return;
	}
	if (!Utils_EnsureDirectory("images")) {
		String_AppendConst(&s->msg, "&cNo se pudo crear la carpeta images");
		ImageOverlay_UpdateStatus(s); return;
	}

	String_InitArray(name, nameBuffer);
	LinkImage_FileName(&name);

	/* Si ya existe un archivo con ese nombre, se le agrega un numero */
	for (i = 0; i < 1000; i++)
	{
		String_InitArray(path, pathBuffer);
		if (i == 0) {
			String_Format1(&path, "images/%s.png", &name);
		} else {
			String_Format2(&path, "images/%s-%i.png", &name, &i);
		}
		Platform_EncodePath(&raw, &path);
		if (!File_Exists(&raw)) break;
	}

	res = Stream_CreatePath(&stream, &raw);
	if (res) {
		Logger_IOWarn2(res, "Creando", &raw);
		String_AppendConst(&s->msg, "&cNo se pudo guardar la imagen");
		ImageOverlay_UpdateStatus(s); return;
	}

	res = Stream_Write(&stream, linkImg.data, linkImg.size);
	if (res) {
		Logger_IOWarn2(res, "Guardando en", &raw);
		stream.Close(&stream);
		String_AppendConst(&s->msg, "&cNo se pudo guardar la imagen");
		ImageOverlay_UpdateStatus(s); return;
	}

	res = stream.Close(&stream);
	if (res) Logger_IOWarn2(res, "Cerrando", &raw);

	String_Format1(&s->msg, "&aGuardada en %s", &path);
	ImageOverlay_UpdateStatus(s);
}

static void ImageOverlay_Layout(void* screen) {
	struct ImageOverlay* s = (struct ImageOverlay*)screen;
	cc_bool showing = linkImg.state == LINKIMG_READY;

	Widget_SetLocation(&s->title, ANCHOR_CENTRE, ANCHOR_MIN, 0, 15);
	if (showing) {
		/* el mensaje va abajo para no tapar la imagen */
		Widget_SetLocation(&s->status, ANCHOR_CENTRE, ANCHOR_MAX, 0, 75);
		Widget_SetLocation(&s->hint,   ANCHOR_CENTRE, ANCHOR_MAX, 0, 100);
	} else {
		Widget_SetLocation(&s->status, ANCHOR_CENTRE, ANCHOR_CENTRE, 0, -15);
		Widget_SetLocation(&s->hint,   ANCHOR_CENTRE, ANCHOR_CENTRE, 0,  15);
	}

	Widget_SetLocation(&s->save,    ANCHOR_CENTRE, ANCHOR_MAX, -170, 25);
	Widget_SetLocation(&s->browser, ANCHOR_CENTRE, ANCHOR_MAX,    0, 25);
	Widget_SetLocation(&s->close,   ANCHOR_CENTRE, ANCHOR_MAX,  170, 25);
}

static void ImageOverlay_UpdateStatus(struct ImageOverlay* s) {
	struct FontDesc font;
	cc_string str;  char strBuffer[STRING_SIZE];
	cc_string hint; char hintBuffer[STRING_SIZE];
	String_InitArray(str,  strBuffer);
	String_InitArray(hint, hintBuffer);

	switch (linkImg.state)
	{
	case LINKIMG_READY:
		String_Format2(&str, "%i x %i", &linkImg.width, &linkImg.height);
		if (s->fileMode) {
			int n = s->fileIndex + 1, total = ListScreen.entries.count;
			String_Format2(&str, "   (%i/%i)", &n, &total);
		}
		break;
	case LINKIMG_TOOBIG:
		String_Format2(&str, "&eLa imagen (%i x %i) es muy grande para tu GPU", &linkImg.width, &linkImg.height);
		if (!s->fileMode) String_AppendConst(&hint, "Quieres abrirla en el navegador o guardarla?");
		break;
	case LINKIMG_NOSHOW:
		String_AppendConst(&str,  "&eNo se puede mostrar esta imagen");
		if (!s->fileMode) String_AppendConst(&hint, "Quieres abrirla en el navegador o guardarla?");
		break;
	case LINKIMG_FAILED:
		String_AppendConst(&str, "&cNo se pudo cargar la imagen");
		break;
	default:
		String_AppendConst(&str, "&eDescargando imagen...");
		break;
	}

	/* un mensaje de Guardar/Navegador reemplaza al texto normal */
	if (s->msg.length) {
		str = s->msg;
		hint.length = 0;
	}

	Gui_MakeBodyFont(&font);
	ImageOverlay_Layout(s);
	TextWidget_Set(&s->status, &str,  &font);
	TextWidget_Set(&s->hint,   &hint, &font);
	Font_Free(&font);

	s->lastState = linkImg.state;
	s->dirty     = true;
}

static void ImageOverlay_Update(void* screen, float delta) {
	struct ImageOverlay* s = (struct ImageOverlay*)screen;
	LinkImage_Poll();
	if (s->lastState != linkImg.state) ImageOverlay_UpdateStatus(s);
}

static void ImageOverlay_SetTitle(struct ImageOverlay* s, struct FontDesc* font) {
	cc_string name;
	if (s->fileMode) {
		name = StringsBuffer_UNSAFE_Get(&ListScreen.entries, s->fileIndex);
		TextWidget_Set(&s->title, &name, font);
	} else {
		TextWidget_SetConst(&s->title, "Vista de imagen", font);
	}
}

static void ImageOverlay_ContextRecreated(void* screen) {
	struct ImageOverlay* s = (struct ImageOverlay*)screen;
	struct FontDesc titleFont;
	Screen_UpdateVb(screen);

	Gui_MakeTitleFont(&titleFont);
	ImageOverlay_SetTitle(s, &titleFont);
	ButtonWidget_SetConst(&s->save,    s->fileMode ? "Anterior"  : "Guardar",   &titleFont);
	ButtonWidget_SetConst(&s->browser, s->fileMode ? "Siguiente" : "Navegador", &titleFont);
	ButtonWidget_SetConst(&s->close,   "Cerrar",    &titleFont);
	Font_Free(&titleFont);

	ImageOverlay_UpdateStatus(s);
}

static void ImageOverlay_Render(void* screen, float delta) {
	int ax, ay, aw, ah, w, h;
	float scale;

	MenuScreen_Render2(screen, delta);
	if (linkImg.state != LINKIMG_READY) return;

	/* area disponible entre el titulo y los botones */
	ax = Display_ScaleX(20);
	ay = Display_ScaleY(55);
	aw = max(16, Window_UI.Width  - Display_ScaleX(40));
	ah = max(16, Window_UI.Height - Display_ScaleY(175));

	scale = min(aw / (float)linkImg.width, ah / (float)linkImg.height);
	if (scale > 4.0f) scale = 4.0f;
	w = max(1, (int)(linkImg.width  * scale));
	h = max(1, (int)(linkImg.height * scale));

	LinkImage_DrawTexture(linkImg.tex, ax + (aw - w) / 2, ay + (ah - h) / 2, w, h);
}

static void ImageOverlay_Init(void* screen) {
	struct ImageOverlay* s = (struct ImageOverlay*)screen;
	s->widgets     = s->__widgets;
	s->numWidgets  = 0;
	s->maxWidgets  = Array_Elems(s->__widgets);
	s->lastState   = -1;

	TextWidget_Add(s, &s->title);
	TextWidget_Add(s, &s->status);
	TextWidget_Add(s, &s->hint);
	ButtonWidget_Add(s, &s->save,    160, ImageOverlay_Save);
	ButtonWidget_Add(s, &s->browser, 160, ImageOverlay_Browser);
	ButtonWidget_Add(s, &s->close,   160, ImageOverlay_Close);

	s->maxVertices = Screen_CalcDefaultMaxVertices(s);
}

static void ImageOverlay_Free(void* screen) {
	/* Al cerrar el visor se libera la imagen */
	LinkImage_Free();
}

static const struct ScreenVTABLE ImageOverlay_VTABLE = {
	ImageOverlay_Init,   ImageOverlay_Update, ImageOverlay_Free,
	ImageOverlay_Render, Screen_BuildMesh,
	Menu_InputDown,      Screen_InputUp,      Screen_TKeyPress, Screen_TText,
	Menu_PointerDown,    Screen_PointerUp,    Menu_PointerMove, Screen_TMouseScroll,
	ImageOverlay_Layout, Screen_ContextLost,  ImageOverlay_ContextRecreated,
	Menu_PadAxis
};
void ImageOverlay_Show(const cc_string* url) {
	struct ImageOverlay* s = &ImageOverlay;
	LinkImage_Request(url);

	String_InitArray(s->msg, s->_msgBuffer);
	s->fileMode   = false;
	s->grabsInput = true;
	s->closable   = true;
	s->VTABLE     = &ImageOverlay_VTABLE;
	Gui_Add((struct Screen*)s, GUI_PRIORITY_URLWARNING);
}

/* Carga la captura de la posicion fileIndex de la lista de capturas */
static void ImageOverlay_LoadIndex(struct ImageOverlay* s) {
	cc_string name, path; char pathBuffer[FILENAME_SIZE];
	name = StringsBuffer_UNSAFE_Get(&ListScreen.entries, s->fileIndex);

	String_InitArray(path, pathBuffer);
	String_Format1(&path, SHOTS_DIR "/%s", &name);
	LinkImage_RequestFile(&path);
}

static void ImageOverlay_Step(struct ImageOverlay* s, int delta) {
	struct FontDesc font;
	int count = ListScreen.entries.count;
	if (count <= 1) return;

	s->fileIndex = (s->fileIndex + delta + count) % count;
	ImageOverlay_LoadIndex(s);
	s->msg.length = 0;

	Gui_MakeTitleFont(&font);
	ImageOverlay_SetTitle(s, &font);
	Font_Free(&font);
	ImageOverlay_UpdateStatus(s);
}

void ImageOverlay_ShowFile(int index) {
	struct ImageOverlay* s = &ImageOverlay;
	if (index < 0 || index >= ListScreen.entries.count) return;

	String_InitArray(s->msg, s->_msgBuffer);
	s->fileMode  = true;
	s->fileIndex = index;
	ImageOverlay_LoadIndex(s);

	s->grabsInput = true;
	s->closable   = true;
	s->VTABLE     = &ImageOverlay_VTABLE;
	Gui_Add((struct Screen*)s, GUI_PRIORITY_URLWARNING);
}


/*########################################################################################################################*
*---------------------------------------------------ScreenshotPreview-----------------------------------------------------*
*#########################################################################################################################*/
#define GUI_PRIORITY_SSHOTPREVIEW 16
#define SSHOT_SHOW_SECS   5.0
#define SSHOT_ANIM_SECS   0.5
#define SSHOT_TEX_SIZE    256
#define SSHOT_MAX_VISIBLE 3
#define SSHOT_MAX_ITEMS   8

struct ScreenshotItem {
	GfxResourceID tex;
	int width, height;
	double startAt, hideAt;
	float y;
	cc_bool placed;
};

static struct ScreenshotPreview {
	Screen_Body
	int count;
	struct ScreenshotItem items[SSHOT_MAX_ITEMS];
} ScreenshotPreview;

static void ScreenshotItem_GetSize(const struct ScreenshotItem* item, int* w, int* h) {
	int maxW = min(Display_ScaleX(200), Window_UI.Width  / 4);
	int maxH = min(Display_ScaleY(125), Window_UI.Height / 4);
	float scale = min(maxW / (float)item->width, maxH / (float)item->height);

	*w = max(1, (int)(item->width  * scale));
	*h = max(1, (int)(item->height * scale));
}

/* Una vista previa se esta ocultando (o ya se oculto) cuando pasa su hora de salida */
static cc_bool ScreenshotItem_IsHiding(const struct ScreenshotItem* item) {
	return Game.Time >= item->hideAt;
}

static cc_bool ScreenshotItem_GetRect(const struct ScreenshotItem* item, int* x, int* y, int* w, int* h) {
	double now  = Game.Time;
	double tIn  = now - item->startAt;
	double tOut = now - item->hideAt;
	double p = 1.0, pOut;
	int margin, shift;

	if (!item->placed || tIn < 0 || tOut >= SSHOT_ANIM_SECS) return false;
	ScreenshotItem_GetSize(item, w, h);

	/* animacion: entra desde la derecha, y al final vuelve a salir */
	if (tIn < SSHOT_ANIM_SECS) p = tIn / SSHOT_ANIM_SECS;
	if (tOut > 0) {
		pOut = 1.0 - tOut / SSHOT_ANIM_SECS;
		if (pOut < p) p = pOut;
	}
	p = 1.0 - (1.0 - p) * (1.0 - p) * (1.0 - p);

	margin = Display_ScaleX(12);
	shift  = (int)((1.0 - p) * (*w + margin + 4));
	*x = Window_UI.Width - *w - margin + shift;
	*y = (int)item->y;
	return true;
}

static void ScreenshotPreview_Remove(struct ScreenshotPreview* s, int index) {
	int i;
	Gfx_DeleteTexture(&s->items[index].tex);
	for (i = index; i < s->count - 1; i++) s->items[i] = s->items[i + 1];
	s->count--;
}

/* Las vistas previas se apilan hacia abajo, las que se ocultan ya no ocupan lugar */
static void ScreenshotPreview_Layout(struct ScreenshotPreview* s, float delta) {
	int i, w, h;
	int y   = Display_ScaleY(12);
	int gap = Display_ScaleY(8);
	float blend = delta * 12.0f;
	if (blend > 1.0f) blend = 1.0f;

	for (i = 0; i < s->count; i++)
	{
		struct ScreenshotItem* item = &s->items[i];
		if (ScreenshotItem_IsHiding(item)) continue;

		ScreenshotItem_GetSize(item, &w, &h);
		if (!item->placed) {
			item->y = (float)y;
			item->placed = true;
		} else {
			item->y += (y - item->y) * blend;
		}
		y += h + gap;
	}
}

static void ScreenshotPreview_Init(void* screen) { }

static void ScreenshotPreview_Update(void* screen, float delta) {
	struct ScreenshotPreview* s = (struct ScreenshotPreview*)screen;
	double now = Game.Time;
	int i;

	for (i = s->count - 1; i >= 0; i--)
	{
		if (now >= s->items[i].hideAt + SSHOT_ANIM_SECS) ScreenshotPreview_Remove(s, i);
	}
	ScreenshotPreview_Layout(s, delta);
}

static void ScreenshotPreview_Free(void* screen) {
	struct ScreenshotPreview* s = (struct ScreenshotPreview*)screen;
	while (s->count) ScreenshotPreview_Remove(s, s->count - 1);
}

static void ScreenshotPreview_Render(void* screen, float delta) {
	struct ScreenshotPreview* s = (struct ScreenshotPreview*)screen;
	int i, x, y, w, h;

	/* no se dibujan al tomar una captura, para que no salgan en la imagen */
	if (Game_ScreenshotRequested) return;

	for (i = 0; i < s->count; i++)
	{
		if (!ScreenshotItem_GetRect(&s->items[i], &x, &y, &w, &h)) continue;
		LinkImage_DrawTexture(s->items[i].tex, x, y, w, h);
	}
}

/* Al hacer clic en una vista previa, se quita */
static int ScreenshotPreview_PointerDown(void* screen, int id, int px, int py) {
	struct ScreenshotPreview* s = (struct ScreenshotPreview*)screen;
	int i, x, y, w, h;

	for (i = s->count - 1; i >= 0; i--)
	{
		if (ScreenshotItem_IsHiding(&s->items[i])) continue;
		if (!ScreenshotItem_GetRect(&s->items[i], &x, &y, &w, &h)) continue;
		if (!Gui_Contains(x - 2, y - 2, w + 4, h + 4, px, py)) continue;

		s->items[i].hideAt = Game.Time;
		return TOUCH_TYPE_GUI;
	}
	return false;
}

static const struct ScreenVTABLE ScreenshotPreview_VTABLE = {
	ScreenshotPreview_Init,        ScreenshotPreview_Update, ScreenshotPreview_Free,
	ScreenshotPreview_Render,      Screen_NullFunc,
	Screen_FInput,                 Screen_InputUp,           Screen_FKeyPress, Screen_FText,
	ScreenshotPreview_PointerDown, Screen_PointerUp,         Screen_FPointer,  Screen_FMouseScroll,
	Screen_NullFunc,               Screen_NullFunc,          Screen_NullFunc
};

/* Lee la captura guardada y la reduce a una miniatura */
cc_bool ScreenshotPreview_Show(const cc_string* path) {
	struct ScreenshotPreview* s = &ScreenshotPreview;
	struct ScreenshotItem* item;
	struct Stream stream;
	struct Bitmap src, dst;
	BitmapCol* dstRow;
	BitmapCol* srcRow;
	BitmapCol c;
	GfxResourceID tex;
	double now;
	int i, x, y, x0, x1, y0, y1, sx, sy, stepX, stepY;
	int r, g, b, n, visible, oldest;
	cc_result res;

	if (Gfx.LostContext) return false;
	res = Stream_OpenFile(&stream, path);
	if (res) return false;

	res = Png_Decode(&src, &stream);
	stream.Close(&stream);
	if (res || src.width < 1 || src.height < 1) { Mem_Free(src.scan0); return false; }

	Bitmap_Allocate(&dst, SSHOT_TEX_SIZE, SSHOT_TEX_SIZE);
	for (y = 0; y < SSHOT_TEX_SIZE; y++)
	{
		y0 = (int)((cc_int64)y * src.height / SSHOT_TEX_SIZE);
		y1 = (int)((cc_int64)(y + 1) * src.height / SSHOT_TEX_SIZE);
		if (y1 <= y0) y1 = y0 + 1;
		stepY  = max(1, (y1 - y0) / 4);
		dstRow = Bitmap_GetRow(&dst, y);

		for (x = 0; x < SSHOT_TEX_SIZE; x++)
		{
			x0 = (int)((cc_int64)x * src.width / SSHOT_TEX_SIZE);
			x1 = (int)((cc_int64)(x + 1) * src.width / SSHOT_TEX_SIZE);
			if (x1 <= x0) x1 = x0 + 1;
			stepX = max(1, (x1 - x0) / 4);

			/* promedio de unos cuantos pixeles de la zona original */
			r = 0; g = 0; b = 0; n = 0;
			for (sy = y0; sy < y1 && sy < src.height; sy += stepY)
			{
				srcRow = Bitmap_GetRow(&src, sy);
				for (sx = x0; sx < x1 && sx < src.width; sx += stepX)
				{
					c = srcRow[sx];
					r += BitmapCol_R(c); g += BitmapCol_G(c); b += BitmapCol_B(c);
					n++;
				}
			}
			if (!n) n = 1;
			dstRow[x] = BitmapColor_RGB(r / n, g / n, b / n);
		}
	}

	tex = Gfx_CreateTexture(&dst, TEXTURE_FLAG_MANAGED | TEXTURE_FLAG_BILINEAR, false);
	Mem_Free(dst.scan0);
	if (!tex) { Mem_Free(src.scan0); return false; }

	if (Gui_GetScreen(GUI_PRIORITY_SSHOTPREVIEW) != (struct Screen*)s) {
		s->count      = 0;
		s->grabsInput = false;
		s->closable   = false;
		s->VTABLE     = &ScreenshotPreview_VTABLE;
		Gui_Add((struct Screen*)s, GUI_PRIORITY_SSHOTPREVIEW);
	}

	/* Solo se ven 3 a la vez: si ya hay 3, la mas antigua se oculta */
	now = Game.Time;
	visible = 0; oldest = -1;
	for (i = 0; i < s->count; i++)
	{
		if (ScreenshotItem_IsHiding(&s->items[i])) continue;
		visible++;
		if (oldest < 0) oldest = i;
	}
	if (visible >= SSHOT_MAX_VISIBLE && oldest >= 0) s->items[oldest].hideAt = now;
	if (s->count == SSHOT_MAX_ITEMS) ScreenshotPreview_Remove(s, 0);

	item = &s->items[s->count++];
	item->tex     = tex;
	item->width   = src.width;
	item->height  = src.height;
	item->startAt = now;
	item->hideAt  = now + SSHOT_SHOW_SECS - SSHOT_ANIM_SECS;
	item->y       = 0.0f;
	item->placed  = false;

	Mem_Free(src.scan0);
	return true;
}


/*########################################################################################################################*
*---------------------------------------------------PlayerInfoScreen------------------------------------------------------*
*#########################################################################################################################*/
/* Ventana con la informacion de la cuenta de ClassiCube de un jugador conectado (API oficial de ClassiCube). */
/* A la izquierda esta la lista de jugadores y a la derecha la tarjeta del seleccionado. Todo se dibuja en una */
/* sola textura, con un estilo oscuro de paneles redondeados y un color de acento. */
#define PI_API_URL   "https://www.classicube.net/api/player/"
#define PI_MAX_CACHE 8
#define PI_MAX_FLAGS 8

enum PlayerInfoState { PI_NONE, PI_LOADING, PI_OK, PI_MISSING, PI_ERROR, PI_SLOWDOWN };

struct PlayerInfoData {
	int state, reqID, id, flagCount;
	cc_bool premium;
	cc_uint64 registered; /* segundos desde 1970 */
	cc_string name, title;
	char nameBuffer[24], titleBuffer[STRING_SIZE];
	char flags[PI_MAX_FLAGS];
};
static struct PlayerInfoData piCache[PI_MAX_CACHE];
static int piCacheNext;
static struct PlayerInfoData* piParsing;

struct PIRect { int x, y, w, h; };

static struct PlayerInfoScreen {
	Screen_Body
	struct Texture tex;
	struct PlayerInfoData* cur;
	cc_bool rebuild;
	cc_uint8 ids[256];
	int count, scroll, visible, hover;
	float wheelAcc;
	int px, py, pw, ph;
	struct PIRect close, copy, items[16];
} PlayerInfoScreen;

#define PI_HOVER_NONE  -1
#define PI_HOVER_CLOSE -2
#define PI_HOVER_COPY  -3

/* colores del estilo oscuro */
#define PI_COL_PANEL   BitmapCol_Make(16, 17, 24, 245)
#define PI_COL_HEADER  BitmapCol_Make(26, 27, 38, 255)
#define PI_COL_SIDE    BitmapCol_Make(22, 23, 32, 255)
#define PI_COL_CARD    BitmapCol_Make(30, 32, 45, 255)
#define PI_COL_ITEM    BitmapCol_Make(40, 42, 58, 255)
#define PI_COL_ACCENT  BitmapCol_Make(88, 130, 255, 255)
#define PI_COL_GREEN   BitmapCol_Make(52, 168, 98, 255)
#define PI_COL_GRAY    BitmapCol_Make(70, 73, 92, 255)
#define PI_COL_RED     BitmapCol_Make(200, 70, 70, 255)

static cc_uint64 PI_ParseU64(const cc_string* str) {
	cc_uint64 value = 0;
	int i;
	for (i = 0; i < str->length; i++)
	{
		if (str->buffer[i] < '0' || str->buffer[i] > '9') break;
		value = value * 10 + (str->buffer[i] - '0');
	}
	return value;
}

static void PI_OnValue(struct JsonContext* ctx, const cc_string* v) {
	struct PlayerInfoData* d = piParsing;
	if (String_CaselessEqualsConst(&ctx->curKey, "id")) {
		d->id = (int)PI_ParseU64(v);
	} else if (String_CaselessEqualsConst(&ctx->curKey, "registered")) {
		d->registered = PI_ParseU64(v);
	} else if (String_CaselessEqualsConst(&ctx->curKey, "premium")) {
		d->premium = String_CaselessEqualsConst(v, "true");
	} else if (String_CaselessEqualsConst(&ctx->curKey, "username")) {
		d->name.length = 0;
		String_Copy(&d->name, v);
	} else if (String_CaselessEqualsConst(&ctx->curKey, "forum_title")) {
		d->title.length = 0;
		String_Copy(&d->title, v);
	} else if (String_CaselessEqualsConst(&ctx->curKey, "flags")) {
		if (v->length && d->flagCount < PI_MAX_FLAGS) d->flags[d->flagCount++] = v->buffer[0];
	} else if (String_CaselessEqualsConst(&ctx->curKey, "error")) {
		d->state = PI_MISSING;
	}
}

static void PI_Request(struct PlayerInfoData* d) {
	cc_string url; char urlBuffer[MAX_URL_LEN];
	String_InitArray(url, urlBuffer);
	String_Format1(&url, PI_API_URL "%s", &d->name);

	d->reqID = Http_AsyncGetData(&url, 0);
	d->state = PI_LOADING;
}

/* Busca (o crea) los datos de ese jugador. Si no estaban, se piden a la API */
static struct PlayerInfoData* PI_Select(const cc_string* name) {
	struct PlayerInfoData* d;
	int i;

	for (i = 0; i < PI_MAX_CACHE; i++)
	{
		d = &piCache[i];
		if (d->state != PI_NONE && String_CaselessEquals(&d->name, name)) {
			if (d->state == PI_ERROR || d->state == PI_SLOWDOWN) PI_Request(d);
			return d;
		}
	}

	d = &piCache[piCacheNext];
	piCacheNext = (piCacheNext + 1) % PI_MAX_CACHE;
	if (d->state == PI_LOADING) Http_TryCancel(d->reqID);

	Mem_Set(d, 0, sizeof(*d));
	String_InitArray(d->name,  d->nameBuffer);
	String_InitArray(d->title, d->titleBuffer);
	String_Copy(&d->name, name);

	if (!Faces_ValidName(name)) { d->state = PI_MISSING; return d; }
	PI_Request(d);
	return d;
}

/* Revisa si ya llego la respuesta de la API */
static cc_bool PI_Poll(struct PlayerInfoData* d) {
	struct HttpRequest item;
	struct JsonContext ctx;
	cc_bool ok;

	if (!d || d->state != PI_LOADING) return false;
	if (!Http_GetResult(d->reqID, &item)) return false;

	d->state = PI_ERROR;
	if (item.statusCode == 429) {
		d->state = PI_SLOWDOWN;
	} else if (item.success && item.size > 2) {
		d->name.length = 0;
		piParsing = d;
		Json_Init(&ctx, (char*)item.data, (int)item.size);
		ctx.OnValue = PI_OnValue;
		ok = Json_Parse(&ctx);

		if (d->state == PI_MISSING) { /* la API respondio "user not found" */ }
		else if (ok && d->id > 0) d->state = PI_OK;
		else d->state = PI_ERROR;
	}
	HttpRequest_Free(&item);
	return true;
}

static void PI_Round(struct Context2D* ctx, int x, int y, int w, int h, int r, BitmapCol col) {
	int row, inset, d;
	if (r * 2 > h) r = h / 2;

	for (row = 0; row < h; row++)
	{
		inset = 0;
		if (row < r) {
			d = r - row;
			inset = r - (int)Math_SqrtF((float)(r * r - d * d));
		} else if (row >= h - r) {
			d = row - (h - r) + 1;
			inset = r - (int)Math_SqrtF((float)(r * r - d * d));
		}
		if (w - 2 * inset > 0) Context2D_Clear(ctx, col, x + inset, y + row, w - 2 * inset, 1);
	}
}

static void PI_Text(struct Context2D* ctx, struct FontDesc* font, const char* text, int x, int y) {
	cc_string str = String_FromReadonly(text);
	struct DrawTextArgs args;
	DrawTextArgs_Make(&args, &str, font, false);
	Context2D_DrawText(ctx, &args, x, y);
}

static void PI_TextStr(struct Context2D* ctx, struct FontDesc* font, const cc_string* str, int x, int y) {
	struct DrawTextArgs args;
	DrawTextArgs_Make(&args, str, font, false);
	Context2D_DrawText(ctx, &args, x, y);
}

static int PI_TextWidth(struct FontDesc* font, const cc_string* str) {
	struct DrawTextArgs args;
	DrawTextArgs_Make(&args, str, font, false);
	return Drawer2D_TextWidth(&args);
}

/* Pastilla con texto, devuelve el ancho que ocupo */
static int PI_Chip(struct Context2D* ctx, struct FontDesc* font, const cc_string* text, int x, int y, int h, BitmapCol col) {
	int w = PI_TextWidth(font, text) + 16;
	PI_Round(ctx, x, y, w, h, h / 2, col);
	PI_TextStr(ctx, font, text, x + 8, y + 2);
	return w;
}

static void PI_CivilFromDays(cc_int64 z, int* y, int* m, int* d) {
	cc_int64 era, doe, yoe, doy, mp;
	z  += 719468;
	era = (z >= 0 ? z : z - 146096) / 146097;
	doe = z - era * 146097;
	yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	mp  = (5 * doy + 2) / 153;

	*d = (int)(doy - (153 * mp + 2) / 5 + 1);
	*m = (int)(mp < 10 ? mp + 3 : mp - 9);
	*y = (int)(yoe + era * 400);
	if (*m <= 2) (*y)++;
}

static const char* PI_FlagName(char flag) {
	switch (flag)
	{
	case 'a': return "&fAdmin del sitio";
	case 'b': return "&cBaneado de los foros viejos";
	case 'd': return "&bDesarrollador de ClassiCube";
	case 'e': return "&fEditor del blog";
	case 'm': return "&aModerador del foro";
	case 'p': return "&6Patrocinador de ClassiCube";
	case 'r': return "&eCuenta en recuperacion";
	case 'u': return "&7Sin verificar";
	}
	return NULL;
}

static void PI_LoadPlayers(struct PlayerInfoScreen* s) {
	cc_string a, b;
	int id, i, j, tmp;

	s->count = 0;
	for (id = 0; id < 256; id++)
	{
		if (!TabList.NameOffsets[id]) continue;
		s->ids[s->count++] = (cc_uint8)id;
	}

	/* orden alfabetico */
	for (i = 1; i < s->count; i++)
	{
		for (j = i; j > 0; j--)
		{
			a = TabList_UNSAFE_GetPlayer(s->ids[j - 1]);
			b = TabList_UNSAFE_GetPlayer(s->ids[j]);
			if (String_Compare(&a, &b) <= 0) break;
			tmp = s->ids[j - 1]; s->ids[j - 1] = s->ids[j]; s->ids[j] = (cc_uint8)tmp;
		}
	}
}

static void PI_Layout(struct PlayerInfoScreen* s) {
	int k = max(1, Display_ScaleX(100) / 100);
	int i, listY;

	s->pw = min(Window_UI.Width  - 30 * k, 640 * k);
	s->ph = min(Window_UI.Height - 30 * k, 390 * k);
	s->px = (Window_UI.Width  - s->pw) / 2;
	s->py = (Window_UI.Height - s->ph) / 2;

	s->close.x = s->pw - 40 * k; s->close.y = 8 * k; s->close.w = 28 * k; s->close.h = 28 * k;
	s->copy.w  = 128 * k; s->copy.h = 30 * k;
	s->copy.x  = (12 + 190 + 12) * k + 16 * k; s->copy.y = s->ph - 12 * k - 16 * k - 30 * k;

	listY = 56 * k + 34 * k;
	s->visible = (s->ph - listY - 18 * k) / (30 * k);
	s->visible = min(max(s->visible, 1), Array_Elems(s->items));
	for (i = 0; i < s->visible; i++)
	{
		s->items[i].x = 18 * k; s->items[i].y = listY + i * 30 * k;
		s->items[i].w = 178 * k; s->items[i].h = 26 * k;
	}
	if (s->scroll > s->count - s->visible) s->scroll = s->count - s->visible;
	if (s->scroll < 0) s->scroll = 0;
}

static void PI_DrawCard(struct PlayerInfoScreen* s, struct Context2D* ctx, struct FontDesc* body, struct FontDesc* title, int k) {
	struct PlayerInfoData* d = s->cur;
	cc_string str; char buffer[STRING_SIZE * 2];
	struct Bitmap* face;
	int cx = (12 + 190 + 12) * k, cy = 56 * k;
	int cw = s->pw - cx - 12 * k, ch = s->ph - cy - 12 * k;
	int x, y, i, n, row, days, years, months;
	cc_uint64 now;

	PI_Round(ctx, cx, cy, cw, ch, 10 * k, PI_COL_CARD);

	if (!d) {
		PI_Text(ctx, body, "&7Elige un jugador de la lista", cx + 24 * k, cy + 30 * k);
		PI_Text(ctx, body, "&7para ver su informacion", cx + 24 * k, cy + 52 * k);
		return;
	}

	/* cara grande con un marco del color de acento */
	PI_Round(ctx, cx + 14 * k, cy + 14 * k, 72 * k, 72 * k, 8 * k, PI_COL_ACCENT);
	PI_Round(ctx, cx + 17 * k, cy + 17 * k, 66 * k, 66 * k, 6 * k, PI_COL_SIDE);
	face = Faces_Get(&d->name);
	if (face) Faces_Draw(ctx, face, cx + 20 * k, cy + 20 * k, 60 * k);

	x = cx + 100 * k;
	str = d->name;
	String_InitArray(str, buffer);
	String_Format1(&str, "&f%s", &d->name);
	PI_TextStr(ctx, title, &str, x, cy + 16 * k);

	if (d->state == PI_LOADING) {
		PI_Text(ctx, body, "&eConsultando la API de ClassiCube...", x, cy + 50 * k);
		return;
	} else if (d->state == PI_MISSING) {
		PI_Text(ctx, body, "&cNo se encontro ese usuario en ClassiCube", x, cy + 50 * k);
		return;
	} else if (d->state == PI_SLOWDOWN) {
		PI_Text(ctx, body, "&cDemasiadas consultas, espera un momento", x, cy + 50 * k);
		PI_Text(ctx, body, "&7y vuelve a elegir al jugador", x, cy + 70 * k);
		return;
	} else if (d->state == PI_ERROR) {
		PI_Text(ctx, body, "&cNo se pudo obtener la informacion", x, cy + 50 * k);
		return;
	}

	/* etiquetas: ID y premium */
	String_InitArray(str, buffer);
	String_Format1(&str, "&fID %i", &d->id);
	n = PI_Chip(ctx, body, &str, x, cy + 52 * k, 24 * k, PI_COL_GRAY);
	str.length = 0;
	String_AppendConst(&str, d->premium ? "&fPremium" : "&7Sin premium");
	PI_Chip(ctx, body, &str, x + n + 8 * k, cy + 52 * k, 24 * k, d->premium ? PI_COL_GREEN : PI_COL_GRAY);

	/* fecha de registro */
	y = cy + 100 * k;
	row = 44 * k;
	PI_Text(ctx, body, "&7Registrado", cx + 20 * k, y);
	{
		cc_int64 secs = (cc_int64)d->registered;
		int yy, mm, dd, hh, mi;
		PI_CivilFromDays(secs / 86400, &yy, &mm, &dd);
		hh = (int)((secs % 86400) / 3600);
		mi = (int)((secs % 3600) / 60);
		String_InitArray(str, buffer);
		String_Format3(&str, "&f%p2/%p2/%i", &dd, &mm, &yy);
		String_Format2(&str, "  &7%p2:%p2 UTC", &hh, &mi);
		PI_TextStr(ctx, body, &str, cx + 20 * k, y + 18 * k);
	}

	/* tiempo transcurrido */
	now = DateTime_CurrentUTC() - UNIX_EPOCH_SECONDS;
	days = (int)((now > d->registered ? now - d->registered : 0) / 86400);
	years = days / 365; days %= 365;
	months = days / 30; days %= 30;
	PI_Text(ctx, body, "&7Cuenta creada hace", cx + 20 * k + cw / 2, y);
	String_InitArray(str, buffer);
	String_AppendConst(&str, "&f");
	if (years)  String_Format1(&str, "%i anio(s) ", &years);
	if (months) String_Format1(&str, "%i mes(es) ", &months);
	String_Format1(&str, "%i dia(s)", &days);
	PI_TextStr(ctx, body, &str, cx + 20 * k + cw / 2, y + 18 * k);

	/* banderas */
	y += row;
	PI_Text(ctx, body, "&7Banderas", cx + 20 * k, y);
	x = cx + 20 * k;
	if (!d->flagCount) PI_Text(ctx, body, "&fNinguna", x, y + 18 * k);
	for (i = 0, n = 0; i < d->flagCount; i++)
	{
		const char* name = PI_FlagName(d->flags[i]);
		if (!name) continue;
		str = String_FromReadonly(name);
		if (x + PI_TextWidth(body, &str) + 24 * k > cx + cw - 12 * k) break;
		x += PI_Chip(ctx, body, &str, x, y + 16 * k, 22 * k, PI_COL_ITEM) + 6 * k;
		n++;
	}

	/* titulo del foro y skin */
	y += row;
	PI_Text(ctx, body, "&7Titulo del foro", cx + 20 * k, y);
	if (d->title.length) {
		String_InitArray(str, buffer);
		String_Format1(&str, "&f%s", &d->title);
		PI_TextStr(ctx, body, &str, cx + 20 * k, y + 18 * k);
	} else {
		PI_Text(ctx, body, "&fSin titulo", cx + 20 * k, y + 18 * k);
	}

	PI_Text(ctx, body, "&7Skin", cx + 20 * k + cw / 2, y);
	String_InitArray(str, buffer);
	String_Format1(&str, "&bclassicube.net/skin/%s.png", &d->name);
	PI_TextStr(ctx, body, &str, cx + 20 * k + cw / 2, y + 18 * k);
}

/* Dibuja toda la ventana en una textura */
static void PI_Rebuild(struct PlayerInfoScreen* s) {
	struct Context2D ctx;
	struct FontDesc body, title;
	cc_string str; char buffer[STRING_SIZE];
	cc_string name;
	struct Bitmap* face;
	int k = max(1, Display_ScaleX(100) / 100);
	int i, idx;

	PI_Layout(s);
	Gfx_DeleteTexture(&s->tex.ID);

	Gui_MakeBodyFont(&body);
	Gui_MakeTitleFont(&title);
	Context2D_Alloc(&ctx, s->pw, s->ph);

	PI_Round(&ctx, 0, 0, s->pw, s->ph, 14 * k, PI_COL_PANEL);
	PI_Round(&ctx, 0, 0, s->pw, 44 * k, 14 * k, PI_COL_HEADER);
	Context2D_Clear(&ctx, PI_COL_HEADER, 0, 24 * k, s->pw, 20 * k);
	Context2D_Clear(&ctx, PI_COL_ACCENT, 0, 44 * k, s->pw, 2 * k);
	PI_Text(&ctx, &title, "&fInformacion de jugador", 16 * k, 10 * k);

	/* boton de cerrar */
	PI_Round(&ctx, s->close.x, s->close.y, s->close.w, s->close.h, 8 * k, s->hover == PI_HOVER_CLOSE ? PI_COL_RED : PI_COL_ITEM);
	PI_Text(&ctx, &body, "&fx", s->close.x + 10 * k, s->close.y + 4 * k);

	/* lista de jugadores */
	PI_Round(&ctx, 12 * k, 56 * k, 190 * k, s->ph - 56 * k - 12 * k, 10 * k, PI_COL_SIDE);
	String_InitArray(str, buffer);
	String_Format1(&str, "&7Jugadores (%i)", &s->count);
	PI_TextStr(&ctx, &body, &str, 22 * k, 62 * k);

	for (i = 0; i < s->visible; i++)
	{
		idx = s->scroll + i;
		if (idx >= s->count) break;

		name = TabList_UNSAFE_GetPlayer(s->ids[idx]);
		if (s->cur && String_CaselessEquals(&s->cur->name, &name)) {
			PI_Round(&ctx, s->items[i].x, s->items[i].y, s->items[i].w, s->items[i].h, 6 * k, PI_COL_ACCENT);
		} else if (s->hover == i) {
			PI_Round(&ctx, s->items[i].x, s->items[i].y, s->items[i].w, s->items[i].h, 6 * k, PI_COL_ITEM);
		}

		face = Faces_Get(&name);
		if (face) Faces_Draw(&ctx, face, s->items[i].x + 4 * k, s->items[i].y + 3 * k, 20 * k);
		str = name;
		String_InitArray(str, buffer);
		String_Format1(&str, "&f%s", &name);
		PI_TextStr(&ctx, &body, &str, s->items[i].x + 30 * k, s->items[i].y + 3 * k);
	}
	if (s->scroll > 0)                    PI_Text(&ctx, &body, "&7^", 186 * k, 62 * k);
	if (s->scroll + s->visible < s->count) PI_Text(&ctx, &body, "&7v", 186 * k, s->ph - 36 * k);

	PI_DrawCard(s, &ctx, &body, &title, k);

	/* boton de copiar el nombre */
	if (s->cur) {
		PI_Round(&ctx, s->copy.x, s->copy.y, s->copy.w, s->copy.h, 8 * k, s->hover == PI_HOVER_COPY ? PI_COL_ACCENT : PI_COL_ITEM);
		PI_Text(&ctx, &body, "&fCopiar nombre", s->copy.x + 12 * k, s->copy.y + 5 * k);
	}

	Context2D_MakeTexture(&s->tex, &ctx);
	s->tex.x = s->px;
	s->tex.y = s->py;
	Context2D_Free(&ctx);
	Font_Free(&body);
	Font_Free(&title);
	s->rebuild = false;
}

static cc_bool PI_Inside(const struct PIRect* r, int x, int y) {
	return x >= r->x && x < r->x + r->w && y >= r->y && y < r->y + r->h;
}

static int PI_HitTest(struct PlayerInfoScreen* s, int x, int y) {
	int i;
	x -= s->px; y -= s->py;

	if (PI_Inside(&s->close, x, y)) return PI_HOVER_CLOSE;
	if (s->cur && PI_Inside(&s->copy, x, y)) return PI_HOVER_COPY;
	for (i = 0; i < s->visible; i++)
	{
		if (s->scroll + i < s->count && PI_Inside(&s->items[i], x, y)) return i;
	}
	return PI_HOVER_NONE;
}

static void PlayerInfoScreen_Init(void* screen) {
	struct PlayerInfoScreen* s = (struct PlayerInfoScreen*)screen;
	s->widgets    = NULL;
	s->numWidgets = 0;
	s->maxWidgets = 0;
	s->maxVertices = 0;
	s->scroll = 0;
	s->hover  = PI_HOVER_NONE;
	s->cur    = NULL;
	s->tex.ID = 0;
	s->rebuild  = true;
	PI_LoadPlayers(s);
}

static void PlayerInfoScreen_Free(void* screen) {
	struct PlayerInfoScreen* s = (struct PlayerInfoScreen*)screen;
	Gfx_DeleteTexture(&s->tex.ID);
}

static void PlayerInfoScreen_Update(void* screen, float delta) {
	struct PlayerInfoScreen* s = (struct PlayerInfoScreen*)screen;
	if (Faces_Poll()) s->rebuild = true;
	if (PI_Poll(s->cur)) s->rebuild = true;
	if (s->rebuild) PI_Rebuild(s);
}

static void PlayerInfoScreen_Render(void* screen, float delta) {
	struct PlayerInfoScreen* s = (struct PlayerInfoScreen*)screen;
	PackedCol dim = PackedCol_Make(0, 0, 0, 150);
	Gfx_Draw2DGradient(0, 0, Window_UI.Width, Window_UI.Height, dim, dim);

	if (!s->tex.ID) return;
	Gfx_SetVertexFormat(VERTEX_FORMAT_TEXTURED);
	Texture_Render(&s->tex);
}

static int PlayerInfoScreen_InputDown(void* screen, int key, struct InputDevice* device) {
	return Screen_InputDown(screen, key, device);
}

static int PlayerInfoScreen_PointerMove(void* screen, int id, int x, int y) {
	struct PlayerInfoScreen* s = (struct PlayerInfoScreen*)screen;
	int hit = PI_HitTest(s, x, y);
	if (hit != s->hover) { s->hover = hit; s->rebuild = true; }
	return true;
}

static int PlayerInfoScreen_PointerDown(void* screen, int id, int x, int y) {
	struct PlayerInfoScreen* s = (struct PlayerInfoScreen*)screen;
	int hit = PI_HitTest(s, x, y);
	cc_string name;

	if (hit == PI_HOVER_CLOSE) {
		Menu_SwitchPause(NULL, NULL); /* vuelve al menu de pausa */
	} else if (hit == PI_HOVER_COPY && s->cur) {
		Clipboard_SetText(&s->cur->name);
	} else if (hit >= 0) {
		name   = TabList_UNSAFE_GetPlayer(s->ids[s->scroll + hit]);
		s->cur = PI_Select(&name);
		s->rebuild = true;
	}
	return TOUCH_TYPE_GUI;
}

static int PlayerInfoScreen_MouseScroll(void* screen, float delta) {
	struct PlayerInfoScreen* s = (struct PlayerInfoScreen*)screen;
	int steps = Utils_AccumulateWheelDelta(&s->wheelAcc, delta);
	if (steps) {
		s->scroll -= steps;
		if (s->scroll > s->count - s->visible) s->scroll = s->count - s->visible;
		if (s->scroll < 0) s->scroll = 0;
		s->rebuild = true;
	}
	return true;
}

static void PlayerInfoScreen_Layout(void* screen) {
	struct PlayerInfoScreen* s = (struct PlayerInfoScreen*)screen;
	s->rebuild = true;
}

static void PlayerInfoScreen_ContextLost(void* screen) {
	struct PlayerInfoScreen* s = (struct PlayerInfoScreen*)screen;
	Gfx_DeleteTexture(&s->tex.ID);
}

static void PlayerInfoScreen_ContextRecreated(void* screen) {
	struct PlayerInfoScreen* s = (struct PlayerInfoScreen*)screen;
	s->rebuild = true;
}

static const struct ScreenVTABLE PlayerInfoScreen_VTABLE = {
	PlayerInfoScreen_Init,        PlayerInfoScreen_Update, PlayerInfoScreen_Free,
	PlayerInfoScreen_Render,      Screen_NullFunc,
	PlayerInfoScreen_InputDown,   Screen_InputUp,          Screen_TKeyPress, Screen_TText,
	PlayerInfoScreen_PointerDown, Screen_PointerUp,        PlayerInfoScreen_PointerMove, PlayerInfoScreen_MouseScroll,
	PlayerInfoScreen_Layout,      PlayerInfoScreen_ContextLost, PlayerInfoScreen_ContextRecreated
};

void PlayerInfoScreen_Show(void) {
	struct PlayerInfoScreen* s = &PlayerInfoScreen;
	s->grabsInput = true;
	s->closable   = true;
	s->VTABLE     = &PlayerInfoScreen_VTABLE;
	Gui_Add((struct Screen*)s, GUI_PRIORITY_MENU);
}


/*########################################################################################################################*
*----------------------------------------------------UrlWarningOverlay----------------------------------------------------*
*#########################################################################################################################*/
static struct UrlWarningOverlay {
	Screen_Body
	cc_string url;
	struct ButtonWidget btns[2];
	struct TextWidget   lbls[4];
	char _urlBuffer[STRING_SIZE * 4];
	struct Widget* __widgets[4 + 2];
} UrlWarningOverlay;

static void UrlWarningOverlay_OpenUrl(void* screen, void* b) {
	struct UrlWarningOverlay* s = (struct UrlWarningOverlay*)screen;
	cc_result res = Process_StartOpen(&s->url);
	if (res) Logger_SimpleWarn2(res, "abriendo URL en el navegador", &s->url);
	Gui_Remove((struct Screen*)s);
}

static void UrlWarningOverlay_AppendUrl(void* screen, void* b) {
	struct UrlWarningOverlay* s = (struct UrlWarningOverlay*)screen;
	if (Gui.ClickableChat) ChatScreen_AppendInput(&s->url);
	Gui_Remove((struct Screen*)s);
}

static void UrlWarningOverlay_ContextRecreated(void* screen) {
	struct UrlWarningOverlay* s = (struct UrlWarningOverlay*)screen;
	struct FontDesc titleFont, textFont;
	Screen_UpdateVb(screen);

	Gui_MakeTitleFont(&titleFont);
	Gui_MakeBodyFont(&textFont);

	TextWidget_SetConst(&s->lbls[0], "&eEstas seguro de abrir este enlace?", &titleFont);
	TextWidget_Set(&s->lbls[1],      &s->url,                                      &textFont);
	TextWidget_SetConst(&s->lbls[2], "Cuidado: los enlaces de extranos pueden ser sitios web que", &textFont);
	TextWidget_SetConst(&s->lbls[3], " contienen virus o cosas que quizas no quieras abrir/ver.", &textFont);

	ButtonWidget_SetConst(&s->btns[0], "Si", &titleFont);
	ButtonWidget_SetConst(&s->btns[1], "No",  &titleFont);
	Font_Free(&titleFont);
	Font_Free(&textFont);
}

static void UrlWarningOverlay_Layout(void* screen) {
	struct UrlWarningOverlay* s = (struct UrlWarningOverlay*)screen;
	Overlay_LayoutLabels(s->lbls);
	Overlay_LayoutMainButtons(s->btns);
}

static void UrlWarningOverlay_Init(void* screen) {
	struct UrlWarningOverlay* s = (struct UrlWarningOverlay*)screen;
	s->widgets     = s->__widgets;
	s->numWidgets  = 0;
	s->maxWidgets  = Array_Elems(s->__widgets);

	Overlay_AddLabels(s, s->lbls);
	ButtonWidget_Add(s, &s->btns[0], 160, UrlWarningOverlay_OpenUrl);
	ButtonWidget_Add(s, &s->btns[1], 160, UrlWarningOverlay_AppendUrl);

	s->maxVertices = Screen_CalcDefaultMaxVertices(s);
}

static const struct ScreenVTABLE UrlWarningOverlay_VTABLE = {
	UrlWarningOverlay_Init,   Screen_NullUpdate,  Screen_NullFunc,  
	MenuScreen_Render2,       Screen_BuildMesh,
	Menu_InputDown,           Screen_InputUp,     Screen_TKeyPress, Screen_TText,
	Menu_PointerDown,         Screen_PointerUp,   Menu_PointerMove, Screen_TMouseScroll,
	UrlWarningOverlay_Layout, Screen_ContextLost, UrlWarningOverlay_ContextRecreated,
	Menu_PadAxis
};
void UrlWarningOverlay_Show(const cc_string* url) {
	struct UrlWarningOverlay* s = &UrlWarningOverlay;
	s->grabsInput = true;
	s->closable   = true;
	s->VTABLE     = &UrlWarningOverlay_VTABLE;

	String_InitArray(s->url, s->_urlBuffer);
	String_Copy(&s->url, url);
	Gui_Add((struct Screen*)s, GUI_PRIORITY_URLWARNING);
}


/*########################################################################################################################*
*-----------------------------------------------------TexPackOverlay------------------------------------------------------*
*#########################################################################################################################*/
static struct TexPackOverlay {
	Screen_Body
	cc_bool deny, alwaysDeny, gotContent;
	cc_uint32 contentLength;
	cc_string url;
	int reqID;
	struct FontDesc textFont;
	struct ButtonWidget btns[4];
	struct TextWidget   lbls[4];
	char _urlBuffer[MAX_URL_LEN];
	struct Widget* __widgets[4 + 4];
} TexPackOverlay;

static cc_bool TexPackOverlay_IsAlways(void* screen, void* w) { 
	struct ButtonWidget* btn = (struct ButtonWidget*)w;
	return btn->meta.val != 0;
}

static void TexPackOverlay_YesClick(void* screen, void* widget) {
	struct TexPackOverlay* s = (struct TexPackOverlay*)screen;
	TexturePack_Extract(&s->url);
	if (TexPackOverlay_IsAlways(s, widget)) TextureUrls_Accept(&s->url);
	Gui_Remove((struct Screen*)s);

	if (TexPackOverlay_IsAlways(s, widget)) CPE_SendNotifyAction(NOTIFY_ACTION_TEXTURE_PROMPT_RESPONSE, NOTIFY_ACTION_VALUE__TEXTURE_PROMPT_RESPONSE_ACCEPTED);
	else CPE_SendNotifyAction(NOTIFY_ACTION_TEXTURE_PROMPT_RESPONSE, NOTIFY_ACTION_VALUE__TEXTURE_PROMPT_RESPONSE_ACCEPTED);
}

static void TexPackOverlay_NoClick(void* screen, void* widget) {
	struct TexPackOverlay* s = (struct TexPackOverlay*)screen;
	s->alwaysDeny = TexPackOverlay_IsAlways(s, widget);
	s->deny       = true;
	Gui_Refresh((struct Screen*)s);
}

static void TexPackOverlay_ConfirmNoClick(void* screen, void* b) {
	struct TexPackOverlay* s = (struct TexPackOverlay*)screen;
	if (s->alwaysDeny) TextureUrls_Deny(&s->url);
	Gui_Remove((struct Screen*)s);

	if (s->alwaysDeny) CPE_SendNotifyAction(NOTIFY_ACTION_TEXTURE_PROMPT_RESPONSE, NOTIFY_ACTION_VALUE__TEXTURE_PROMPT_RESPONSE_DENIED);
	else CPE_SendNotifyAction(NOTIFY_ACTION_TEXTURE_PROMPT_RESPONSE, NOTIFY_ACTION_VALUE__TEXTURE_PROMPT_RESPONSE_DENIED);
}

static void TexPackOverlay_GoBackClick(void* screen, void* b) {
	struct TexPackOverlay* s = (struct TexPackOverlay*)screen;
	s->deny = false;
	Gui_Refresh((struct Screen*)s);
}

static void TexPackOverlay_UpdateLine2(struct TexPackOverlay* s) {
	static const cc_string https = String_FromConst("https://");
	static const cc_string http  = String_FromConst("http://");
	cc_string url = String_Empty;

	if (!s->deny) {
		url = s->url;
		if (String_CaselessStarts(&url, &https)) {
			url = String_UNSAFE_SubstringAt(&url, https.length);
		}
		if (String_CaselessStarts(&url, &http)) {
			url = String_UNSAFE_SubstringAt(&url, http.length);
		}
	}
	TextWidget_Set(&s->lbls[2], &url, &s->textFont);
}

static void TexPackOverlay_UpdateLine3(struct TexPackOverlay* s) {
	cc_string contents; char contentsBuffer[STRING_SIZE];
	float contentLengthMB;

	if (s->deny) {
		TextWidget_SetConst(&s->lbls[3], "Seguro de no descargar el paquete de texturas?", &s->textFont);
	} else if (s->contentLength) {
		String_InitArray(contents, contentsBuffer);
		contentLengthMB = s->contentLength / (1024.0f * 1024.0f);
		String_Format1(&contents, "Peso de descarga: %f3 MB", &contentLengthMB);
		TextWidget_Set(&s->lbls[3], &contents, &s->textFont);
	} else if (s->gotContent) {
		TextWidget_SetConst(&s->lbls[3], "Peso de descarga: desconocido", &s->textFont);
	} else {
		TextWidget_SetConst(&s->lbls[3], "Peso de descarga: determinando...", &s->textFont);
	}
}

static void TexPackOverlay_Update(void* screen, float delta) {
	struct TexPackOverlay* s = (struct TexPackOverlay*)screen;
	struct HttpRequest item;
	if (!Http_GetResult(s->reqID, &item)) return;

	s->dirty         = true;
	s->gotContent    = true;
	s->contentLength = item.contentLength;

	TexPackOverlay_UpdateLine3(s);
	HttpRequest_Free(&item);
}

static void TexPackOverlay_ContextLost(void* screen) {
	struct TexPackOverlay* s = (struct TexPackOverlay*)screen;
	Font_Free(&s->textFont);
	Screen_ContextLost(screen);
}

static void TexPackOverlay_ContextRecreated(void* screen) {
	struct TexPackOverlay* s = (struct TexPackOverlay*)screen;
	struct FontDesc titleFont;
	Screen_UpdateVb(screen);

	Gui_MakeTitleFont(&titleFont);
	Gui_MakeBodyFont(&s->textFont);

	TextWidget_SetConst(&s->lbls[0], s->deny  ? "&ePuede que te lo estes perdiendo." 
		: "Quieres descargar el paquete de texturas del servidor?", &titleFont);
	TextWidget_SetConst(&s->lbls[1], !s->deny ? "URL de la textura:"
		: "Los paquetes de texturas son vitales para la apariencia de los mapas.", &s->textFont);
	TexPackOverlay_UpdateLine2(s);
	TexPackOverlay_UpdateLine3(s);

	ButtonWidget_SetConst(&s->btns[0], s->deny ? "Estoy seguro" : "Si", &titleFont);
	ButtonWidget_SetConst(&s->btns[1], s->deny ? "Volver"  : "No",  &titleFont);
	s->btns[0].MenuClick = s->deny ? TexPackOverlay_ConfirmNoClick : TexPackOverlay_YesClick;
	s->btns[1].MenuClick = s->deny ? TexPackOverlay_GoBackClick    : TexPackOverlay_NoClick;

	if (!s->deny) {
		ButtonWidget_SetConst(&s->btns[2], "Siempre si", &titleFont);
		ButtonWidget_SetConst(&s->btns[3], "Siempre no",  &titleFont);
		s->btns[2].MenuClick = TexPackOverlay_YesClick;
		s->btns[3].MenuClick = TexPackOverlay_NoClick;
		s->btns[2].meta.val  = 1;
		s->btns[3].meta.val  = 1;
	}

	s->numWidgets = s->deny ? 6 : 8;
	Font_Free(&titleFont);
}

static void TexPackOverlay_Layout(void* screen) {
	struct TexPackOverlay* s = (struct TexPackOverlay*)screen;
	Overlay_LayoutLabels(s->lbls);
	Overlay_LayoutMainButtons(s->btns);
	Widget_SetLocation(&s->btns[2], ANCHOR_CENTRE, ANCHOR_CENTRE, -110, 85);
	Widget_SetLocation(&s->btns[3], ANCHOR_CENTRE, ANCHOR_CENTRE,  110, 85);
}

static void TexPackOverlay_Init(void* screen) {
	struct TexPackOverlay* s = (struct TexPackOverlay*)screen;
	s->widgets     = s->__widgets;
	s->numWidgets  = 0;
	s->maxWidgets  = Array_Elems(s->__widgets);

	s->contentLength = 0;
	s->gotContent    = false;
	s->deny          = false;
	Overlay_AddLabels(s, s->lbls);

	ButtonWidget_Add(s, &s->btns[0], 160, NULL);
	ButtonWidget_Add(s, &s->btns[1], 160, NULL);
	ButtonWidget_Add(s, &s->btns[2], 160, NULL);
	ButtonWidget_Add(s, &s->btns[3], 160, NULL);

	s->maxVertices = Screen_CalcDefaultMaxVertices(s);
}

static const struct ScreenVTABLE TexPackOverlay_VTABLE = {
	TexPackOverlay_Init,   TexPackOverlay_Update, Screen_NullFunc,
	MenuScreen_Render2,    Screen_BuildMesh,
	Menu_InputDown,        Screen_InputUp,        Screen_TKeyPress, Screen_TText,
	Menu_PointerDown,      Screen_PointerUp,      Menu_PointerMove, Screen_TMouseScroll,
	TexPackOverlay_Layout, TexPackOverlay_ContextLost, TexPackOverlay_ContextRecreated
};
void TexPackOverlay_Show(const cc_string* url) {
	struct TexPackOverlay* s = &TexPackOverlay;
	s->grabsInput = true;
	/* Too easy to accidentally ESC this important dialog */
	/* s->closable= true; */
	s->VTABLE     = &TexPackOverlay_VTABLE;
	
	String_InitArray(s->url, s->_urlBuffer);
	String_Copy(&s->url, url);

	s->reqID = Http_AsyncGetHeaders(url, HTTP_FLAG_PRIORITY);
	Gui_Add((struct Screen*)s, GUI_PRIORITY_TEXPACK);

	CPE_SendNotifyAction(NOTIFY_ACTION_TEXTURE_PROMPT_RESPONSE, NOTIFY_ACTION_VALUE__TEXTURE_PROMPT_RESPONSE_OPENED);
}


/*########################################################################################################################*
*--------------------------------------------------NostalgiaMenuScreen-----------------------------------------------------*
*#########################################################################################################################*/
static struct NostalgiaMenuScreen {
	Screen_Body
	struct ButtonWidget btnA, btnF, done;
	struct TextWidget title;
	struct Widget* __widgets[4];
} NostalgiaMenuScreen;

static void NostalgiaMenuScreen_Appearance(void* a, void* b)    { NostalgiaAppearanceScreen_Show(); }
static void NostalgiaMenuScreen_Functionality(void* a, void* b) { NostalgiaFunctionalityScreen_Show(); }

static void NostalgiaMenuScreen_SwitchBack(void* a, void* b) {
	if (Gui.ClassicMenu) { Menu_SwitchPause(a, b); } else { Menu_SwitchOptions(a, b); }
}

static void NostalgiaMenuScreen_ContextRecreated(void* screen) {
	struct NostalgiaMenuScreen* s = (struct NostalgiaMenuScreen*)screen;
	struct FontDesc titleFont;
	Screen_UpdateVb(screen);
	Gui_MakeTitleFont(&titleFont);

	TextWidget_SetConst(&s->title, "Opciones de nostalgia", &titleFont);
	ButtonWidget_SetConst(&s->btnA, "Apariencia",       &titleFont);
	ButtonWidget_SetConst(&s->btnF, "Funcionalidad",    &titleFont);
	ButtonWidget_SetConst(&s->done,    "Listo",          &titleFont);

	Font_Free(&titleFont);
}

static void NostalgiaMenuScreen_Layout(void* screen) {
	struct NostalgiaMenuScreen* s = (struct NostalgiaMenuScreen*)screen;
	Widget_SetLocation(&s->title, ANCHOR_CENTRE, ANCHOR_CENTRE, 0, -100);
	Widget_SetLocation(&s->btnA,  ANCHOR_CENTRE, ANCHOR_CENTRE, 0,  -25);
	Widget_SetLocation(&s->btnF,  ANCHOR_CENTRE, ANCHOR_CENTRE, 0,   25);
	Menu_LayoutBack(&s->done);
}

static void NostalgiaMenuScreen_Init(void* screen) {
	struct NostalgiaMenuScreen* s = (struct NostalgiaMenuScreen*)screen;

	s->widgets     = s->__widgets;
	s->numWidgets  = 0;
	s->maxWidgets  = Array_Elems(s->__widgets);

	ButtonWidget_Add(s, &s->btnA, 400, NostalgiaMenuScreen_Appearance);
	ButtonWidget_Add(s, &s->btnF, 400, NostalgiaMenuScreen_Functionality);
	ButtonWidget_Add(s, &s->done, 400, NostalgiaMenuScreen_SwitchBack);
	TextWidget_Add(s,   &s->title);

	s->maxVertices = Screen_CalcDefaultMaxVertices(s);
}

static const struct ScreenVTABLE NostalgiaMenuScreen_VTABLE = {
	NostalgiaMenuScreen_Init,  Screen_NullUpdate, Screen_NullFunc,
	MenuScreen_Render2,        Screen_BuildMesh,
	Menu_InputDown,            Screen_InputUp,    Screen_TKeyPress, Screen_TText,
	Menu_PointerDown,          Screen_PointerUp,  Menu_PointerMove, Screen_TMouseScroll,
	NostalgiaMenuScreen_Layout, Screen_ContextLost, NostalgiaMenuScreen_ContextRecreated,
	Menu_PadAxis
};
void NostalgiaMenuScreen_Show(void) {
	struct NostalgiaMenuScreen* s = &NostalgiaMenuScreen;
	s->grabsInput = true;
	s->closable   = true;
	s->VTABLE     = &NostalgiaMenuScreen_VTABLE;
	Gui_Add((struct Screen*)s, GUI_PRIORITY_MENU);
}
#else
void TexIdsOverlay_Show(void) { }
void UrlWarningOverlay_Show(const cc_string* url) { }
void PlayerInfoScreen_Show(void) { }
cc_bool LinkImage_IsImageUrl(const cc_string* url) { return false; }
void ImageOverlay_Show(const cc_string* url) { }
void ImageOverlay_ShowFile(int index) { }
cc_bool ScreenshotPreview_Show(const cc_string* path) { return false; }
#endif