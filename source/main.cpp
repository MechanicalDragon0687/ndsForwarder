#include <3ds.h>
#include <citro2d.h>
#include <stdio.h>
#include <string>
#include <string.h>
#include <iostream>
#include <vector>
#include <algorithm>
#include <filesystem>
extern "C" {
#include "nds.h"
#include "graphics.h"
}
#include "lang.hpp"
#include "image.hpp"
#include "menu.hpp"
#include "builder.hpp"
#include "settings.hpp"
#include "config.hpp"
#include "helpers.hpp"
namespace fs = std::filesystem;

void denit() {
	amExit();
	cfguExit();
	romfsExit();
	fsExit();
	psExit();
	C2D_Fini();
	C3D_Fini();
	gfxExit();
	
}
int failWait(std::string message) {
	consoleInit(GFX_BOTTOM, NULL);
	std::cout << message << '\n';
	std::cout << "\x1b[21;16H" << ((gLang.isReady())?gLang.getString("main_exit"):"Press Start to exit.") << "\n";
	while (aptMainLoop()) {
		hidScanInput();
		if (hidKeysDown() & KEY_START) break; 
	}
	denit();
	return -1;
}
void drawBottomInfo(MenuScreen screen) {
	drawPanelWithTitle(0,0,0,320,240,MENU_BORDER_HEIGHT,BGColor,BORDER_COLOR,VERSION,BORDER_FOREGROUND);
	std::string title = gLang.getString("home_title");
	std::string controls = gLang.getString("home_selectHint") + "   " + gLang.getString("main_exit");
	if (screen == FileBrowserScreen) {
		title = gLang.getString("home_install");
		controls = gLang.getString("home_installHint") + "   " + gLang.getString("home_backHint");
	} else if (screen == InstalledTitlesScreen) {
		title = gLang.getString("home_manage");
		controls = gLang.getString("home_manageHint") + "   " + gLang.getString("home_backHint");
	}
	const std::string visibleTitle = scrollingTextToWidth(title,284,getFontScale(0.67),osGetTime());
	drawText(160,120,0,0.67,0,FOREGROUND_COLOR,visibleTitle.c_str(),C2D_AlignCenter);
	drawStatusBar(0,240-STATUS_BAR_HEIGHT,0,320,STATUS_BAR_HEIGHT,
		BORDER_COLOR,BGColor,BORDER_FOREGROUND,controls.c_str());
}

Result init() {
	gfxInitDefault();
	C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
	C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
	C2D_Prepare();

	if (R_FAILED(fsInit())) {
		return failWait("Failed to init fs\n");
	}
	if (R_FAILED(cfguInit())) {
		return failWait("Failed to init cfgu\n");
	}
	if (R_FAILED(psInit())) {
		return failWait("Failed to init ps\n");
	}
	if (R_FAILED(romfsInit())) {
		return failWait("Failed to init romfs\n");
	}
	if (R_FAILED(amInit())) {
		return failWait("Failed to init am\n");
	}
	if (!fileExists(FORWARDER_DIR)) {
		std::filesystem::create_directories(std::filesystem::path(FORWARDER_DIR));
	}

	return 0;
}

int main()
{
	if (R_FAILED(init()))
		return -1;
	
	Config* config = new Config();
	config->dsiwareCount=getDsiWareCount();

	u8 language=0;
	if (config->selectedLanguage == 12) {
		CFGU_GetSystemLanguage(&language);
	} else {
		language = config->selectedLanguage;
	}
	gLang.loadStrings(language);

	C3D_RenderTarget* top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
	C3D_RenderTarget* bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
	
	Menu* menu = generateHomeMenu();
	Builder b;
	b.initialize();

	while (aptMainLoop())
	{

		//Scan all the inputs. This should be done once for each frame
		hidScanInput();
		u32 kDown = hidKeysDown();

		// Touch Handling
		touchPosition touch;
		hidTouchRead(&touch);
		
		if (menu->getScreen() == SettingsScreen && (kDown & KEY_TOUCH)) {
			config->interact(&touch);
			menu->refreshStrings();
		}
			// Button Handling

		if (kDown & KEY_START) break; // break in order to return to hbmenu

		if (menu->getScreen() == SettingsScreen) {
			if (kDown & KEY_L) {
				config->selectedLanguage--;
				if (config->selectedLanguage < 0) config->selectedLanguage = 12;
				u8 langIdx = config->selectedLanguage;
				if (langIdx == 12) CFGU_GetSystemLanguage(&langIdx);
				gLang.loadStrings(langIdx);
				menu->refreshStrings();
			}
			if (kDown & KEY_R) {
				config->selectedLanguage++;
				if (config->selectedLanguage > 12) config->selectedLanguage = 0;
				u8 langIdx = config->selectedLanguage;
				if (langIdx == 12) CFGU_GetSystemLanguage(&langIdx);
				gLang.loadStrings(langIdx);
				menu->refreshStrings();
			}
			config->interactKey(&kDown);
			if (kDown & KEY_B) menu = menu->back();
		}else{

			if (kDown & KEY_DOWN) menu->down();

			else if (kDown & KEY_UP) menu->up();
			
			else if (kDown & KEY_RIGHT) menu->pageDown();

			else if (kDown & KEY_LEFT) menu->pageUp();

			else if(kDown & KEY_A) menu->action();


			else if(kDown & KEY_B) menu = menu->back();
		}
		// Draw Screens

		C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
		C2D_TargetClear(top, BGColor);
		C2D_TargetClear(bottom, C2D_Color32f(0,0,0,1));
		C2D_SceneBegin(top);	
		menu->drawMenu();
		C2D_SceneBegin(bottom);
		if (menu->getScreen() == SettingsScreen) {
			config->draw();
		} else {
			drawBottomInfo(menu->getScreen());
		}
		C3D_FrameEnd(0);

		// Process queue
		menu = menu->handleQueue(&b,bottom,config);

	}
	config->save();
	denit();
	return 0;


}
