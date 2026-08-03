#include <3ds.h>
#include <citro2d.h>
#include "config.hpp"
#include "graphics.h"
#include "settings.hpp"
#include <vector>
#include <filesystem>
#include <algorithm>
#include <fstream>
#include "logger.hpp"
#include "lang.hpp"
#include "helpers.hpp"
Logger configLogger("Config");

static const char* langNames[] = {
    "日本語",
    "English",
    "Français",
    "Deutsch",
    "Italiano",
    "Español",
    "简体中文",
    "한국어",
    "Nederlands",
    "Português",
    "Русский",
    "繁體中文",
    "System"
};

Config::Config() {
    this->selectedLanguage=12; // System
    this->load();
    this->dsiwareCount=0;
    this->templates = std::vector<std::string>();
    this->templates.push_back("sdcard");
    for (const auto & entry : std::filesystem::directory_iterator(ROMFS_TEMPLATE_DIR)) {
        std::string filename = entry.path().filename();
        if (entry.path().extension().generic_string() != ".fwd") continue;
        configLogger.info(gLang.parseString("config_foundTemplate",filename.c_str(),"romfs"));
        this->templates.push_back(filename.substr(0,filename.find_last_of('.')));
    }

    configLogger.info(gLang.parseString("config_searchTemplates","SD"));
    std::filesystem::create_directories(SDCARD_TEMPLATE_DIR);
    for (const auto & entry : std::filesystem::directory_iterator(SDCARD_TEMPLATE_DIR)) {
        std::string filename = entry.path().filename();
        configLogger.info(filename);
        if (entry.path().extension().generic_string() != ".fwd") continue;
        configLogger.info(gLang.parseString("config_foundTemplate",filename.c_str(),"sd"));
        //configLogger.info("Found "+filename+" on sdmc");
        this->templates.push_back(filename.substr(0,filename.find_last_of('.')));
    }
    //deduplicate
    configLogger.info(gLang.getString("config_deduplicating"));

    std::sort( this->templates.begin(), this->templates.end() );
    this->templates.erase( std::unique( this->templates.begin(), this->templates.end() ), this->templates.end() );
    if (this->templates.size() <= 0)
        configLogger.warn(gLang.getString("config_noTemplates"));
    this->currentTemplate=0;
}
void Config::draw(bool interactive) {
    drawPanelWithTitle(0,0,0,320,240,MENU_BORDER_HEIGHT,BGColor,BORDER_COLOR,VERSION,BORDER_FOREGROUND);
    drawText(MENU_BORDER_HEIGHT+10,MENU_BORDER_HEIGHT+MENU_HEADING_HEIGHT+20,0,0.67,BGColor,FOREGROUND_COLOR,gLang.getString("config_language").c_str(),0);
    drawArrow(MENU_BORDER_HEIGHT+10,MENU_BORDER_HEIGHT+MENU_HEADING_HEIGHT+45,0,10,10,FOREGROUND_COLOR,false);
    drawArrow(MENU_BORDER_HEIGHT+25,MENU_BORDER_HEIGHT+MENU_HEADING_HEIGHT+45,0,10,10,FOREGROUND_COLOR,true);
    const char* langName = (this->selectedLanguage==12)?gLang.getString("config_system").c_str():langNames[this->selectedLanguage];
    drawText(MENU_BORDER_HEIGHT+50,MENU_BORDER_HEIGHT+MENU_HEADING_HEIGHT+49,0,0.67,BORDER_COLOR,BORDER_FOREGROUND,langName,0);

    if (this->templates.size() > 1) {
        drawText(MENU_BORDER_HEIGHT+10,MENU_BORDER_HEIGHT+MENU_HEADING_HEIGHT+90,0,0.67,BGColor,FOREGROUND_COLOR,gLang.getString("config_template").c_str(),0);
        drawArrow(MENU_BORDER_HEIGHT+10,MENU_BORDER_HEIGHT+MENU_HEADING_HEIGHT+115,0,10,10,FOREGROUND_COLOR,false);
        drawArrow(MENU_BORDER_HEIGHT+25,MENU_BORDER_HEIGHT+MENU_HEADING_HEIGHT+115,0,10,10,FOREGROUND_COLOR,true);
        drawText(MENU_BORDER_HEIGHT+50,MENU_BORDER_HEIGHT+MENU_HEADING_HEIGHT+119,0,0.67,BORDER_COLOR,BORDER_FOREGROUND,this->templates.at(this->currentTemplate).c_str(),0);
    }
    const std::string controls = gLang.getString("home_settingsControls") + "   " + gLang.getString("home_backHint");
    drawStatusBar(0,240-STATUS_BAR_HEIGHT,0,320,STATUS_BAR_HEIGHT,
        BORDER_COLOR,BGColor,BORDER_FOREGROUND,controls.c_str());
}
void Config::interact(touchPosition *touch) {
    // Language selection
    if (touch->py >= MENU_BORDER_HEIGHT+MENU_HEADING_HEIGHT+35 && touch->py <= MENU_BORDER_HEIGHT+MENU_HEADING_HEIGHT+65) {
        if (touch->px >= MENU_BORDER_HEIGHT+10 && touch->px <= MENU_BORDER_HEIGHT+20) {
            this->selectedLanguage--;
            if (this->selectedLanguage < 0) this->selectedLanguage = 12;
            u8 langIdx = this->selectedLanguage;
            if (langIdx == 12) CFGU_GetSystemLanguage(&langIdx);
            gLang.loadStrings(langIdx);
        }
        if (touch->px >= MENU_BORDER_HEIGHT+25 && touch->px <= MENU_BORDER_HEIGHT+35) {
            this->selectedLanguage++;
            if (this->selectedLanguage > 12) this->selectedLanguage = 0;
            u8 langIdx = this->selectedLanguage;
            if (langIdx == 12) CFGU_GetSystemLanguage(&langIdx);
            gLang.loadStrings(langIdx);
        }
    }
    // Template selection
    if (touch->py >= MENU_BORDER_HEIGHT+MENU_HEADING_HEIGHT+105 && touch->py <= MENU_BORDER_HEIGHT+MENU_HEADING_HEIGHT+135) {
        if (touch->px >= MENU_BORDER_HEIGHT+10 && touch->px <= MENU_BORDER_HEIGHT+20) {
                if (this->currentTemplate > 0)
                    this->currentTemplate--;
                else if(this->templates.size() > 0)
                    this->currentTemplate=this->templates.size()-1;
        }
        if (touch->px >= MENU_BORDER_HEIGHT+25 && touch->px <= MENU_BORDER_HEIGHT+35) {
                if (this->templates.size() > this->currentTemplate+1)
                    this->currentTemplate++;
                else
                    this->currentTemplate=0;
        }
    }
        

}

void Config::interactKey(u32* key) {
    if (*key & KEY_LEFT) {
        if (this->currentTemplate == 0) {
            this->currentTemplate = this->templates.size()-1;
        } else {
            this->currentTemplate--;
        }
    }
    if (*key & KEY_RIGHT) {
        this->currentTemplate++;
        if (this->currentTemplate >= this->templates.size()) {
            this->currentTemplate = 0;
        }
    }
}

void Config::save() {
    nlohmann::json j;
    j["selectedLanguage"] = this->selectedLanguage;
    
    std::ofstream o(FORWARDER_DIR + "/config.json");
    o << j.dump(4) << std::endl;
}

void Config::load() {
    std::string path = FORWARDER_DIR + "/config.json";
    if (!fileExists(path)) return;
    
    std::ifstream i(path);
    nlohmann::json j;
    i >> j;
    
    if (j.contains("selectedLanguage")) this->selectedLanguage = j["selectedLanguage"];
}
