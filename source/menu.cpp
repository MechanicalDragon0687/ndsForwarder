#include <3ds.h>
#include <3ds/services/ns.h>
#include <citro2d.h>
#include <filesystem>
#include <vector>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <map>
#include <sstream>
#include <json.hpp>
#include "menu.hpp"
extern "C" {
#include "graphics.h"
#include "nds.h"
}
#include "builder.hpp"
#include "dialog.hpp"
#include "settings.hpp"
#include "config.hpp"
#include "helpers.hpp"
#include "lang.hpp"

#define MAX_DSIWARE 40

namespace {
    struct InstallOptions {
        bool randomTid = false;
        bool forceInstall = false;
        bool customTitleEnabled = false;
        std::string customTitle;
    };

    bool enterCustomTitle(std::string* title, const std::string& hint) {
        if (title == nullptr) return false;

        char titleBuffer[0x51] = {};
        std::strncpy(titleBuffer, title->c_str(), sizeof(titleBuffer) - 1);
        SwkbdState keyboard;
        swkbdInit(&keyboard, SWKBD_TYPE_NORMAL, 2, 0x50);
        swkbdSetHintText(&keyboard, hint.c_str());
        if (!title->empty()) swkbdSetInitialText(&keyboard, title->c_str());
        swkbdSetFeatures(&keyboard, SWKBD_MULTILINE | SWKBD_DEFAULT_QWERTY);
        if (swkbdInputText(&keyboard, titleBuffer, sizeof(titleBuffer)) != SWKBD_BUTTON_CONFIRM) {
            return false;
        }

        *title = titleBuffer;
        return true;
    }

    void drawInstallOptions(C3D_RenderTarget* target, const InstallOptions& options,
                            bool batchInstall, size_t selected, u64 scrollStartTime) {
        const std::string enabled = gLang.getString("menu_yes");
        const std::string disabled = gLang.getString("menu_no");
        const std::string customTitleValue = batchInstall
            ? (options.customTitleEnabled ? enabled : disabled)
            : (options.customTitle.empty() ? gLang.getString("installOptions_default") : options.customTitle);
        const std::vector<std::string> rows = {
            gLang.getString("config_randomTID") + ": " + (options.randomTid ? enabled : disabled),
            gLang.getString("config_forceInstall") + ": " + (options.forceInstall ? enabled : disabled),
            gLang.getString("config_customTitle") + ": " + customTitleValue,
            gLang.getString("installOptions_start"),
            gLang.getString("menu_cancel")
        };

        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        C2D_SceneBegin(target);
        drawPanelWithTitle(0,0,0,320,240,MENU_BORDER_HEIGHT,BGColor,BORDER_COLOR,
            gLang.getString("installOptions_title").c_str(),BORDER_FOREGROUND);
        const float scale = getFontScale(0.60f);
        for (size_t i = 0; i < rows.size(); i++) {
            const float y = 55.0f + (i * 32.0f);
            const bool highlighted = i == selected;
            if (highlighted) C2D_DrawRectSolid(12,y-13,0,296,27,HIGHLIGHT_BGCOLOR);
            const std::string visibleText = scrollingTextToWidth(
                rows[i], 280, scale, highlighted ? osGetTime() - scrollStartTime : 0);
            drawText(160,y,0,0.60f,0,
                highlighted ? HIGHLIGHT_FOREGROUND : FOREGROUND_COLOR,
                visibleText.c_str(),C2D_AlignCenter);
        }
        drawStatusBar(0,240-STATUS_BAR_HEIGHT,0,320,STATUS_BAR_HEIGHT,
            BORDER_COLOR,BGColor,BORDER_FOREGROUND,
            gLang.getString("installOptions_controls").c_str());
        C3D_FrameEnd(0);
    }

    bool showInstallOptions(C3D_RenderTarget* target, InstallOptions* options, bool batchInstall) {
        if (target == nullptr || options == nullptr) return false;

        size_t selected = 0;
        u64 scrollStartTime = osGetTime();
        while (aptMainLoop()) {
            hidScanInput();
            const u32 keys = hidKeysDown();
            if (keys & KEY_B) return false;
            if (keys & KEY_UP) {
                selected = selected == 0 ? 4 : selected - 1;
                scrollStartTime = osGetTime();
            } else if (keys & KEY_DOWN) {
                selected = (selected + 1) % 5;
                scrollStartTime = osGetTime();
            } else if (keys & KEY_A) {
                switch (selected) {
                    case 0:
                        options->randomTid = !options->randomTid;
                        break;
                    case 1:
                        options->forceInstall = !options->forceInstall;
                        break;
                    case 2:
                        if (batchInstall) {
                            options->customTitleEnabled = !options->customTitleEnabled;
                        } else if (enterCustomTitle(&options->customTitle, gLang.getString("menu_customTitleQ"))) {
                            options->customTitleEnabled = !options->customTitle.empty();
                        }
                        break;
                    case 3:
                        return true;
                    case 4:
                        return false;
                }
                scrollStartTime = osGetTime();
            }
            drawInstallOptions(target, *options, batchInstall, selected, scrollStartTime);
        }
        return false;
    }

    std::string readHeaderText(const char* data, size_t size) {
        std::string value(data, size);
        size_t nullPos = value.find('\0');
        if (nullPos != std::string::npos) value.erase(nullPos);

        while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back()))) {
            value.pop_back();
        }
        for (char& c : value) {
            unsigned char byte = static_cast<unsigned char>(c);
            if (byte < 0x20 || byte > 0x7E) c = '?';
        }
        return value.empty() ? "-" : value;
    }

    std::string formatFileSize(u64 bytes) {
        std::ostringstream size;
        if (bytes >= 1024 * 1024) {
            size << std::fixed << std::setprecision(2) << (bytes / (1024.0 * 1024.0)) << " MB";
        } else if (bytes >= 1024) {
            size << std::fixed << std::setprecision(2) << (bytes / 1024.0) << " KB";
        } else {
            size << bytes << " B";
        }
        return size.str();
    }

    std::string formatTitleId(u64 titleId) {
        std::ostringstream value;
        value << std::uppercase << std::hex << std::setw(16) << std::setfill('0') << titleId;
        return value.str();
    }

    std::string titleCode(u64 titleId) {
        const u32 low = static_cast<u32>(titleId);
        char code[5] = {
            static_cast<char>((low >> 24) & 0xFF),
            static_cast<char>((low >> 16) & 0xFF),
            static_cast<char>((low >> 8) & 0xFF),
            static_cast<char>(low & 0xFF),
            '\0'
        };
        for (size_t i = 0; i < 4; i++) {
            if (!std::isprint(static_cast<unsigned char>(code[i]))) {
                return formatTitleId(titleId).substr(8);
            }
        }
        return std::string(code);
    }

    nlohmann::json loadInstalledRegistry() {
        const std::string registryPath = FORWARDER_DIR + "/installed.json";
        std::ifstream file(registryPath);
        if (!file) return nlohmann::json::object();
        nlohmann::json registry = nlohmann::json::parse(file, nullptr, false);
        return registry.is_object() ? registry : nlohmann::json::object();
    }

    void saveInstalledRegistry(const nlohmann::json& registry) {
        std::ofstream file(FORWARDER_DIR + "/installed.json");
        if (file) file << registry.dump(2) << std::endl;
    }

    void rememberInstalledTitle(u64 titleId, const std::filesystem::path& path, const std::string& customTitle) {
        if (titleId == 0) return;
        nlohmann::json registry = loadInstalledRegistry();
        const std::string key = formatTitleId(titleId);
        registry[key]["name"] = customTitle.empty() ? path.filename().generic_string() : customTitle;
        registry[key]["path"] = path.generic_string();
        saveInstalledRegistry(registry);
    }

    void forgetInstalledTitle(u64 titleId) {
        nlohmann::json registry = loadInstalledRegistry();
        registry.erase(formatTitleId(titleId));
        saveInstalledRegistry(registry);
    }

    std::string compactBannerTitle(const std::string& title) {
        std::string compact;
        bool pendingSpace = false;
        for (unsigned char c : title) {
            if (c == '\r' || c == '\n' || c == '\t' || c == ' ') {
                pendingSpace = !compact.empty();
            } else {
                if (pendingSpace) compact.push_back(' ');
                compact.push_back(static_cast<char>(c));
                pendingSpace = false;
            }
        }
        return compact;
    }

    std::string bannerTitleAt(const tNDSBannerEx& banner, u8 language) {
        if (language >= 16) return "";
        u16 safeTitle[129] = {};
        memcpy(safeTitle, banner.titles[language], sizeof(banner.titles[language]));
        char utf8Title[512] = {};
        utf16_to_utf8(reinterpret_cast<u8*>(utf8Title), safeTitle, sizeof(utf8Title) - 1);
        return compactBannerTitle(utf8Title);
    }

    std::string selectedBannerTitle(const tNDSBannerEx& banner) {
        u8 systemLanguage = CFG_LANGUAGE_EN;
        CFGU_GetSystemLanguage(&systemLanguage);

        bool checked[16] = {};
        const u8 preferred[] = {systemLanguage, CFG_LANGUAGE_EN, CFG_LANGUAGE_JP};
        for (u8 language : preferred) {
            if (language >= 16 || checked[language]) continue;
            checked[language] = true;
            const std::string title = bannerTitleAt(banner, language);
            if (!title.empty()) return title;
        }
        for (u8 language = 0; language < 16; language++) {
            if (checked[language]) continue;
            const std::string title = bannerTitleAt(banner, language);
            if (!title.empty()) return title;
        }
        return "";
    }

    std::string installedTitleName(u64 titleId, const nlohmann::json& registry, const std::string& bannerTitle) {
        if (!bannerTitle.empty()) return bannerTitle;
        const std::string key = formatTitleId(titleId);
        if (registry.contains(key) && registry[key].is_object() &&
            registry[key].contains("name") && registry[key]["name"].is_string()) {
            return registry[key]["name"].get<std::string>();
        }
        return titleCode(titleId) + "  [" + key.substr(8) + "]";
    }

    std::string formatRomType(u8 unitCode) {
        switch (unitCode) {
            case 0x00:
                return gLang.getString("ndsInfo_typeNDS");
            case 0x02:
                return gLang.getString("ndsInfo_typeDSiEnhanced");
            case 0x03:
                return gLang.getString("ndsInfo_typeDSiExclusive");
            default:
                return gLang.parseString("ndsInfo_typeUnknown", static_cast<unsigned int>(unitCode));
        }
    }

    bool installedTitlesMetadataReady(const std::vector<u64>& titleIds) {
        if (titleIds.empty()) return true;

        std::vector<u64> queryTitleIds(titleIds);
        std::vector<AM_TitleInfo> titleInfo(titleIds.size());
        if (R_FAILED(AM_GetTitleInfo(
                MEDIATYPE_NAND, static_cast<u32>(queryTitleIds.size()), queryTitleIds.data(), titleInfo.data()))) {
            return false;
        }

        for (u64 titleId : titleIds) {
            tNDSBannerEx banner = {};
            if (R_FAILED(FSUSER_GetLegacyBannerData(MEDIATYPE_NAND, titleId, &banner))) {
                return false;
            }
        }
        return true;
    }

    bool waitForInstalledTitlesMetadata(const std::vector<u64>& titleIds, u64 timeoutMs = 3000) {
        const u64 startTime = osGetTime();
        do {
            if (installedTitlesMetadataReady(titleIds)) return true;
            svcSleepThread(100000000LL);
        } while (osGetTime() - startTime < timeoutMs);
        return installedTitlesMetadataReady(titleIds);
    }

    void showInstallCompletion(C3D_RenderTarget* target, Config* config, bool metadataReady) {
        if (metadataReady) {
            Dialog(target,0,0,320,240,gLang.getString("menu_installComplete"),
                {gLang.getString("menu_ok")}).handle();
            return;
        }

        const int choice = Dialog(
            target, 0, 0, 320, 240,
            {gLang.getString("menu_installComplete"), gLang.getString("menu_iconRefreshDelayed"),
             gLang.getString("menu_refreshHomeQ")},
            {gLang.getString("menu_yes"), gLang.getString("menu_no")}, 1).handle();
        if (choice != 0) return;

        if (config != nullptr) config->save();
        Result result = nsInit();
        if (R_SUCCEEDED(result)) {
            result = NS_RebootSystem();
            if (R_SUCCEEDED(result)) {
                svcSleepThread(1000000000LL);
            }
            nsExit();
        }
        if (R_FAILED(result)) {
            Dialog(target,0,0,320,240,
                {gLang.getString("menu_rebootFailed"), gLang.parseString("format_hex", static_cast<u32>(result))},
                {gLang.getString("menu_ok")}).handle();
        }
    }

    std::vector<std::string> getNDSInfoLines(const std::filesystem::path& path, const std::string& heading) {
        std::vector<std::string> lines = { heading };

        tNDSHeader header = {};
        std::ifstream file(path, std::ios::binary);
        if (!file.read(reinterpret_cast<char*>(&header), sizeof(header))) {
            lines.push_back(gLang.getString("ndsInfo_unavailable"));
            return lines;
        }

        std::string title = readHeaderText(header.gameTitle, sizeof(header.gameTitle));
        std::string gameCode = readHeaderText(header.gameCode, sizeof(header.gameCode));
        std::string makerCode = readHeaderText(header.makercode, sizeof(header.makercode));
        std::string type = formatRomType(header.unitCode);
        std::string size = formatFileSize(fileSize(path.generic_string()));

        lines.push_back(gLang.parseString("ndsInfo_title", title.c_str()));
        lines.push_back(gLang.parseString("ndsInfo_gameCode", gameCode.c_str()));
        lines.push_back(gLang.parseString("ndsInfo_makerCode", makerCode.c_str()));
        lines.push_back(gLang.parseString("ndsInfo_type", type.c_str()));
        lines.push_back(gLang.parseString("ndsInfo_fileSize", size.c_str()));
        lines.push_back(gLang.parseString("ndsInfo_romVersion", static_cast<unsigned int>(header.romversion)));
        return lines;
    }
}
//class MenuSelection {

    MenuSelection::MenuSelection(std::string s,std::filesystem::path p) {
        this->display=s;
        this->path=p;
        this->action=NoAction;
    }
    MenuSelection::MenuSelection(MenuSelection* old) {
        this->display=old->display;
        this->path=old->path;
        this->action=old->action;
        this->titleId=old->titleId;
        this->titleSize=old->titleSize;
        this->titleVersion=old->titleVersion;
        this->mediaType=old->mediaType;
        this->productCode=old->productCode;
        this->icon=old->icon;
    }
    MenuSelection* MenuSelection::setPath(std::filesystem::path p) {
        this->path=p;
        return this;
    }
    MenuSelection* MenuSelection::setDisplay(std::string s) {
        this->display=s;
        return this;
    }


    Menu::~Menu() {
        for (auto item : this->entries) {
            if (item->icon.loaded) FreeNDSIcon(&item->icon);
            delete item;
        }
        this->entries.clear();
    }
    Menu::Menu() {

    }
    Menu::Menu(std::vector<MenuSelection*> entries, MenuScreen screen) {
        this->entries=entries;
        this->screen=screen;
    }
    Menu* Menu::addEntry(MenuSelection* s) {
        this->entries.push_back(s);
        return this;
    }
    void Menu::refreshStrings() {
        for (auto entry : this->entries) {
            switch (entry->action) {
                case Install_All: entry->display = gLang.getString("menu_installAll"); break;
                case OpenInstaller: entry->display = gLang.getString("home_install"); break;
                case OpenInstalledTitles: entry->display = gLang.getString("home_manage"); break;
                case OpenSettings: entry->display = gLang.getString("home_settings"); break;
                default: break;
            }
        }
    }
    void Menu::drawMenu() {
			//draw
            std::string title;
            switch (this->screen) {
                case HomeScreen: title = gLang.getString("home_title"); break;
                case InstalledTitlesScreen: title = gLang.getString("home_manage"); break;
                case SettingsScreen: title = gLang.getString("home_settings"); break;
                default: title = shorten(this->currentDirectory.generic_string(),30); break;
            }
            drawPanelWithTitle(0,0,0.50, 400,240,MENU_BORDER_HEIGHT,0, BORDER_COLOR,title.c_str(),BORDER_FOREGROUND);
            if (this->screen == SettingsScreen) {
                drawText(200,120,0,0.67,0,FOREGROUND_COLOR,gLang.getString("home_settingsHint").c_str(),C2D_AlignCenter);
                return;
            }
            u16 offset = 0;
            u8 counter=0;
            for (std::vector<MenuSelection*>::iterator entry=this->top;entry!=this->entries.end() && counter < MAX_ENTRY_COUNT;entry++) {
                C2D_DrawRectSolid(MENU_BORDER_HEIGHT,MENU_HEADING_HEIGHT+offset,0,400-MENU_BORDER_HEIGHT,ENTRY_HEIGHT,(entry==this->selection)?HIGHLIGHT_BGCOLOR:BGColor);
                C2DExtra_DrawRectHollow(0,MENU_HEADING_HEIGHT+offset,0,400,ENTRY_HEIGHT,1,BORDER_COLOR);
                C2D_TextBuf buf = C2D_TextBufNew(4096);
                C2D_Text text;
                C2D_Font font = getFont();
                float scale = getFontScale(0.67);
                float textheight=0;
                const u64 elapsedMs = entry == this->selection ? osGetTime() - this->scrollStartTime : 0;
                std::string visibleText = scrollingTextToWidth((*entry)->display, 345, scale, elapsedMs);
                float textX = 40;
                if ((*entry)->icon.loaded) {
                    C2D_DrawImageAt((*entry)->icon.image,8,MENU_HEADING_HEIGHT+offset+8,0,NULL,1.0f,1.0f);
                    textX = 48;
                }
                if (font) {
                    C2D_TextFontParse(&text, font, buf, visibleText.c_str());
                } else {
                    C2D_TextParse(&text,buf,visibleText.c_str());
                }
                C2D_TextGetDimensions(&text,scale,scale,NULL,&textheight);
                C2D_TextOptimize(&text);
                C2D_DrawText(&text, C2D_WithColor,textX,MENU_HEADING_HEIGHT+offset+(ENTRY_HEIGHT/2)-(textheight/2),0,scale,scale,(entry==this->selection)?HIGHLIGHT_FOREGROUND:FOREGROUND_COLOR);
                C2D_TextBufDelete(buf);
                offset+=ENTRY_HEIGHT;
                counter++;
            }

    }
    bool validExtension(const char* extension) {
        char extensions[][5] = {".nds", ".srl", ".ids"};
        for (int i=0;i<3;i++) {
            if (strcasecmp(extension,extensions[i])==0) return true;
        }
        return false;
    }
    Menu* generateMenu(std::filesystem::path path, Menu* prev) {
        delete prev;
        std::vector<MenuSelection*> entries;
        
        bool ndsFilesVisible=false;
        for (const auto & entry : std::filesystem::directory_iterator(path)) {
            std::string filename = entry.path().filename();
            if (
                filename[0]=='.' || 
                !(entry.is_directory() || validExtension(entry.path().extension().c_str())) ||
                (filename=="_nds" && path.generic_string()=="/")
            )
                continue;
            MenuSelection* menuEntry = new MenuSelection();
            menuEntry->path=entry.path();
            menuEntry->display=filename;
            if (entry.is_directory())  {
                menuEntry->action=OpenFolder;
                
            }else{
                menuEntry->action=Install;
                ndsFilesVisible=true;
                
            }
            entries.push_back(menuEntry);
        }
        std::sort(entries.begin(), entries.end(), sortMenuSelections);
        
        if (path.has_parent_path() && path.parent_path().compare(path)) {
            MenuSelection* prevFolder = new MenuSelection();
            prevFolder->display="..";
            prevFolder->action=OpenFolder;
            prevFolder->path=path.parent_path();
            entries.insert(entries.begin(),prevFolder);
        }
        if (ndsFilesVisible) {
            MenuSelection* installAll = new MenuSelection();
            installAll->action=Install_All;
            installAll->display=gLang.getString("menu_installAll");
            installAll->path=path;
            entries.insert(entries.begin(),installAll);
        }
        Menu* menu = new Menu(entries,FileBrowserScreen);
        menu->currentDirectory=path.generic_string();
        menu->init();
        return menu;
    }
    Menu* generateHomeMenu(Menu* prev) {
        delete prev;
        std::vector<MenuSelection*> entries;

        MenuSelection* install = new MenuSelection(gLang.getString("home_install"));
        install->action = OpenInstaller;
        entries.push_back(install);

        MenuSelection* manage = new MenuSelection(gLang.getString("home_manage"));
        manage->action = OpenInstalledTitles;
        entries.push_back(manage);

        MenuSelection* settings = new MenuSelection(gLang.getString("home_settings"));
        settings->action = OpenSettings;
        entries.push_back(settings);

        Menu* menu = new Menu(entries,HomeScreen);
        menu->init();
        return menu;
    }

    Menu* generateInstalledTitlesMenu(Menu* prev) {
        delete prev;
        std::vector<MenuSelection*> entries;
        u32 titleCount = 0;
        std::vector<u64> installedTitleIds;
        if (R_SUCCEEDED(AM_GetTitleCount(MEDIATYPE_NAND, &titleCount)) && titleCount > 0) {
            std::vector<u64> allTitleIds(titleCount);
            u32 titlesRead = 0;
            if (R_SUCCEEDED(AM_GetTitleList(&titlesRead, MEDIATYPE_NAND, titleCount, allTitleIds.data()))) {
                for (u32 i = 0; i < titlesRead; i++) {
                    const u64 titleId = allTitleIds[i];
                    const u16 category = static_cast<u16>((titleId >> 32) & 0xFFFF);
                    if (category == 0x8004 && !isSystemDsiWare(titleId)) installedTitleIds.push_back(titleId);
                }
            }
        }

        const nlohmann::json registry = loadInstalledRegistry();
        std::vector<AM_TitleInfo> titleInfo(installedTitleIds.size());
        if (!installedTitleIds.empty()) {
            AM_GetTitleInfo(MEDIATYPE_NAND, installedTitleIds.size(), installedTitleIds.data(), titleInfo.data());
        }
        for (size_t i = 0; i < installedTitleIds.size(); i++) {
            tNDSBannerEx banner = {};
            const bool hasBanner = R_SUCCEEDED(FSUSER_GetLegacyBannerData(
                MEDIATYPE_NAND, installedTitleIds[i], &banner));
            const std::string bannerTitle = hasBanner ? selectedBannerTitle(banner) : "";
            MenuSelection* installed = new MenuSelection(
                installedTitleName(installedTitleIds[i], registry, bannerTitle));
            installed->action = UninstallTitle;
            installed->titleId = installedTitleIds[i];
            installed->titleSize = titleInfo[i].size;
            installed->titleVersion = titleInfo[i].version;
            installed->mediaType = MEDIATYPE_NAND;
            char productCode[0x11] = {};
            if (R_SUCCEEDED(AM_GetTitleProductCode(MEDIATYPE_NAND, installedTitleIds[i], productCode))) {
                installed->productCode = productCode;
            }
            if (hasBanner) LoadIconFromBanner(&banner, &installed->icon);
            entries.push_back(installed);
        }
        std::sort(entries.begin(), entries.end(), sortMenuSelections);

        if (entries.empty()) {
            MenuSelection* empty = new MenuSelection(gLang.getString("home_noInstalled"));
            empty->action = NoAction;
            entries.push_back(empty);
        }

        Menu* menu = new Menu(entries,InstalledTitlesScreen);
        menu->init();
        return menu;
    }

    Menu* generateSettingsMenu(Menu* prev) {
        delete prev;
        Menu* menu = new Menu({},SettingsScreen);
        menu->init();
        return menu;
    }
    void Menu::init() {
        this->top=entries.begin();
        this->selection=entries.begin();
        this->scrollStartTime=osGetTime();
    }
    void Menu::down() {
        if (this->entries.empty()) return;
        if (this->selection+1 == this->entries.end()) {
            this->selection=this->entries.begin();
            this->top=this->entries.begin();
        }else{
            if (this->selection+1==this->top+MAX_ENTRY_COUNT) {
                top++;
            }
            this->selection++;
        }
        this->scrollStartTime=osGetTime();
    }
    void Menu::up() {
        if (this->entries.empty()) return;
        if (this->selection == this->entries.begin()) {
            this->selection=this->entries.end()-1;
            if (this->entries.size() > MAX_ENTRY_COUNT)
                this->top=this->entries.end()-MAX_ENTRY_COUNT;
        }else{
            if (this->selection==this->top) {
                this->top--;
            }
            this->selection--;
        }
        this->scrollStartTime=osGetTime();
    }
    void Menu::action() {
        if (this->entries.empty()) return;
        this->queue.push(MenuSelection(*this->selection));
    }
    void Menu::pageDown() { 
        if (this->entries.empty()) return;
        if (this->top+MAX_ENTRY_COUNT == this->entries.end()) {

            this->selection=this->entries.end()-1;

        } else {
            
            for (int i=0;i < MAX_ENTRY_COUNT && this->top+MAX_ENTRY_COUNT != this->entries.end(); i++) {
                this->top++;
                this->selection++;
            }
        }
        this->scrollStartTime=osGetTime();
     }
    void Menu::pageUp() {
        if (this->entries.empty()) return;
        if (this->top==this->entries.begin()) {
            this->selection=this->entries.begin();
        }else{
            for (int i=0;i<MAX_ENTRY_COUNT && this->top!=this->entries.begin();i++) {
                this->top--;
                this->selection--;
            }
        }
        this->scrollStartTime=osGetTime();
    }
    Menu* Menu::back() {
        if (this->screen == HomeScreen) return this;
        if (this->screen == FileBrowserScreen && this->currentDirectory != std::filesystem::path("/")) {
            return generateMenu(this->currentDirectory.parent_path(),this);
        }
        return generateHomeMenu(this);
    }
    bool Menu::hasQueue() {
        return this->queue.size() > 0;
    }
    MenuScreen Menu::getScreen() const {
        return this->screen;
    }
    Menu* Menu::handleQueue(Builder* builder, C3D_RenderTarget* target, Config* config) {
        if (!this->hasQueue())
            return this;
        if (target==nullptr)
            target = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
        while (queue.size() > 0) {
            MenuSelection entry = this->queue.front();
            switch (entry.action) {
                case OpenInstaller:
                    while (!this->queue.empty()) this->queue.pop();
                    return generateMenu(std::filesystem::path("/"),this);
                case OpenInstalledTitles:
                    while (!this->queue.empty()) this->queue.pop();
                    return generateInstalledTitlesMenu(this);
                case OpenSettings:
                    while (!this->queue.empty()) this->queue.pop();
                    return generateSettingsMenu(this);
                case ReturnToMenu:
                    while (!this->queue.empty()) this->queue.pop();
                    return generateHomeMenu(this);
                case Install: {
                    if (config->dsiwareCount >= MAX_DSIWARE) {
                        Dialog(target,0,0,320,240,{gLang.getString("menu_tooManyDSiWare"),std::to_string(config->dsiwareCount)},{gLang.getString("menu_ok")}).handle();
                        break;
                    }
                    ReturnResult* templateResult = builder->loadTemplate(config->templates.at(config->currentTemplate));
                    if (!templateResult->isSuccess()) {
                        Dialog(target,0,0,320,240,{gLang.getString("menu_installFailed"),gLang.getString("menu_noTemplate")},{gLang.getString("menu_ok")}).handle();
                        delete templateResult;
                        break;
                    }
                    delete templateResult;
                    std::vector<std::string> infoLines = getNDSInfoLines(entry.path, gLang.getString("menu_installTitleQ"));
                    tNDSIcon icon = {};
                    const std::string ndsPath = entry.path.generic_string();
                    const bool hasIcon = R_SUCCEEDED(LoadIconFromNDS(ndsPath.c_str(), &icon));
                    Dialog infoDialog(target,0,0,320,240,infoLines,{gLang.getString("menu_yes"),gLang.getString("menu_no")});
                    infoDialog.setScrollingSubtitle(entry.path.filename().generic_string());
                    if (hasIcon) infoDialog.setIcon(&icon.image);
                    const int installChoice = infoDialog.handle();
                    if (hasIcon) FreeNDSIcon(&icon);
                    if (installChoice==0) {
                        InstallOptions installOptions;
                        if (!showInstallOptions(target, &installOptions, false)) break;

                        ReturnResult* buildResult=nullptr;
                        const std::string customTitle = installOptions.customTitle;
                        const bool randomTID = installOptions.randomTid;
                        const bool forceInstall = installOptions.forceInstall;
                        buildResult = builder->buildCIA(
                            entry.path.generic_string(), randomTID, customTitle, forceInstall);
                        
                        if (buildResult != nullptr && buildResult->code == ERROR_INSTALL_ALREADY_EXISTS) {
                            if (Dialog(target,0,0,320,240,{gLang.getString("error_030102"),gLang.getString("menu_overwriteQ")},{gLang.getString("menu_yes"),gLang.getString("menu_no")}).handle()==0) {
                                delete buildResult;
                                buildResult = builder->buildCIA(entry.path.generic_string(), randomTID, customTitle, true);
                            }
                        }

                        if (buildResult->isSuccess()) {
                            const u64 installedTitleId = builder->getLastTitleId();
                            rememberInstalledTitle(installedTitleId, entry.path, customTitle);
                            if (config != nullptr) config->dsiwareCount = getDsiWareCount();
                            const bool metadataReady = waitForInstalledTitlesMetadata({installedTitleId});
                            showInstallCompletion(target, config, metadataReady);
                        }else{
                            Dialog(target,0,0,320,240,{gLang.getString("menu_installFailed"),gLang.getErrorString(buildResult->code),gLang.parseString("format_hex",(u32)buildResult->code)},{gLang.getString("menu_ok")}).handle();
                        }
                        delete buildResult;
                    }
                    break;
                }
                case Install_All:
                    if (Dialog(target,0,0,320,240,{gLang.getString("menu_installTitleQ"),gLang.getString("menu_allForwarders"),(!entry.path.filename().generic_string().empty())?entry.path.filename().generic_string():"/"},{gLang.getString("menu_yes"),gLang.getString("menu_no")}).handle()==0) {
                        bool installedAny = false;
                        std::vector<u64> installedTitleIds;
                        ReturnResult* templateResult = builder->loadTemplate(config->templates.at(config->currentTemplate));
                        if (!templateResult->isSuccess()) {
                            Dialog(target,0,0,320,240,{gLang.getString("menu_installFailed"),gLang.getString("menu_noTemplate")},{gLang.getString("menu_ok")}).handle();
                            delete templateResult;
                            break;
                        }
                        delete templateResult;
                        InstallOptions installOptions;
                        if (!showInstallOptions(target, &installOptions, true)) break;

                        for (const auto & dEntry : std::filesystem::directory_iterator(entry.path)) {
                            if (config->dsiwareCount >= MAX_DSIWARE) {
                                Dialog(target,0,0,320,240,{gLang.getString("menu_tooManyDSiWare"),std::to_string(config->dsiwareCount)},{gLang.getString("menu_ok")}).handle();
                                break;
                            }
                            std::string filename = dEntry.path().filename();
                            if (filename[0]=='.' || !validExtension(dEntry.path().extension().c_str()))
                                continue;
                            std::string shortname = shorten(dEntry.path().filename().generic_string(),25);
                            std::vector<std::string> infoLines = getNDSInfoLines(dEntry.path(), gLang.getString("menu_installing"));
                            tNDSIcon icon = {};
                            const std::string ndsPath = dEntry.path().generic_string();
                            const bool hasIcon = R_SUCCEEDED(LoadIconFromNDS(ndsPath.c_str(), &icon));
                            Dialog progressDialog(target,0,0,320,240,infoLines,{},0);
                            progressDialog.setScrollingSubtitle(dEntry.path().filename().generic_string());
                            if (hasIcon) progressDialog.setIcon(&icon.image);
                            progressDialog.handle();
                            if (hasIcon) FreeNDSIcon(&icon);
                            ReturnResult* buildResult=nullptr;
                            std::string customTitle="";
                            const bool randomTID = installOptions.randomTid;
                            const bool forceInstall = installOptions.forceInstall;
                            if (installOptions.customTitleEnabled) {
                                enterCustomTitle(&customTitle, shortname);
                            }
                            buildResult = builder->buildCIA(
                                dEntry.path().generic_string(), randomTID, customTitle, forceInstall);

                            if (buildResult != nullptr && buildResult->code == ERROR_INSTALL_ALREADY_EXISTS) {
                                if (Dialog(target,0,0,320,240,{gLang.getString("error_030102"),shortname,gLang.getString("menu_overwriteQ")},{gLang.getString("menu_yes"),gLang.getString("menu_no")}).handle()==0) {
                                    delete buildResult;
                                    buildResult = builder->buildCIA(dEntry.path().generic_string(), randomTID, customTitle, true);
                                }
                            }

                            if (!buildResult->isSuccess()) {
                                Dialog(target,0,0,320,240,{gLang.getString("menu_installFailed"),shortname,gLang.getErrorString(buildResult->code),gLang.parseString("format_hex",(u32)buildResult->code)},{gLang.getString("menu_ok")}).handle();
                            }else{
                                const u64 installedTitleId = builder->getLastTitleId();
                                rememberInstalledTitle(installedTitleId, dEntry.path(), customTitle);
                                config->dsiwareCount = getDsiWareCount();
                                installedTitleIds.push_back(installedTitleId);
                                installedAny = true;
                            }
                            delete buildResult;
                        }
                        if (installedAny) {
                            const bool metadataReady = waitForInstalledTitlesMetadata(installedTitleIds);
                            showInstallCompletion(target, config, metadataReady);
                        } else {
                            Dialog(target,0,0,320,240,gLang.getString("menu_installComplete"),{gLang.getString("menu_ok")}).handle();
                        }
                    }
                    break;
                case UninstallTitle: {
                    const std::string titleId = formatTitleId(entry.titleId);
                    std::vector<std::string> details = {
                        gLang.getString("manage_uninstallQ"),
                    };
                    if (!entry.productCode.empty()) {
                        details.push_back(gLang.parseString("ndsInfo_gameCode", entry.productCode.c_str()));
                    }
                    details.push_back(gLang.parseString("manage_titleId", titleId.c_str()));
                    details.push_back(gLang.parseString("manage_size", formatFileSize(entry.titleSize).c_str()));
                    details.push_back(gLang.parseString("manage_version", static_cast<unsigned int>(entry.titleVersion)));
                    details.push_back(gLang.getString("manage_warning"));
                    Dialog uninstallDialog(target,0,0,320,240,details,{gLang.getString("menu_yes"),gLang.getString("menu_no")},1);
                    uninstallDialog.setScrollingSubtitle(entry.display);
                    if (entry.icon.loaded) uninstallDialog.setIcon(&entry.icon.image);
                    if (uninstallDialog.handle()==0) {
                        Result result = AM_DeleteUserTitle(entry.mediaType, entry.titleId);
                        if (R_SUCCEEDED(result)) {
                            AM_DeleteTicket(entry.titleId);
                            forgetInstalledTitle(entry.titleId);
                            if (config != nullptr) config->dsiwareCount = getDsiWareCount();
                            Dialog(target,0,0,320,240,gLang.getString("manage_uninstallComplete"),{gLang.getString("menu_ok")}).handle();
                            while (!this->queue.empty()) this->queue.pop();
                            return generateInstalledTitlesMenu(this);
                        }
                        Dialog(target,0,0,320,240,{gLang.getString("manage_uninstallFailed"),gLang.parseString("format_hex",(u32)result)},{gLang.getString("menu_ok")}).handle();
                    }
                    break;
                }
                case OpenFolder:
                    while (this->queue.size() > 0) this->queue.pop();
                    return generateMenu(entry.path,this);
                default:
                    break; 
            }
            this->queue.pop();
        }
        return this;
    }
    bool sortMenuSelections(MenuSelection* a, MenuSelection* b) {
        std::string aDisplay = toLowerCase(a->display);
        std::string bDisplay = toLowerCase(b->display);
        const bool aIsFolder = a->action == OpenFolder;
        const bool bIsFolder = b->action == OpenFolder;
        if (aIsFolder == bIsFolder) return aDisplay < bDisplay;
        return aIsFolder;
    }
std::string shorten(std::string s, u16 len) {
    if (len > 8 && s.length() > len) {
        return s.substr(0,5)+"..."+s.substr(s.length()-(len-8));
    }
    return s;
}
