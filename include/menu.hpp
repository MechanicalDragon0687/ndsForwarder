#include <filesystem>
#include <vector>
#include <queue>
#include "builder.hpp"
#include "config.hpp"
extern "C" {
#include "nds.h"
}
//#include "menu.h"
#define ATTRIB_DIR 1
#define ATTRIB_HIDDEN 1<<1

enum MenuAction {
    NoAction,
    OpenFolder,
    ReturnToMenu,
    Install,
    Install_All,
    OpenInstaller,
    OpenInstalledTitles,
    OpenSettings,
    UninstallTitle
};

enum MenuScreen {
    HomeScreen,
    FileBrowserScreen,
    InstalledTitlesScreen,
    SettingsScreen
};

class MenuSelection {
    public:
        std::filesystem::path path;
        std::string display;
        MenuAction action;
        u64 titleId = 0;
        u64 titleSize = 0;
        u16 titleVersion = 0;
        FS_MediaType mediaType = MEDIATYPE_NAND;
        std::string productCode;
        tNDSIcon icon = {};
    MenuSelection(std::string s="",std::filesystem::path p=std::filesystem::path("/"));
    MenuSelection(MenuSelection* old);
    MenuSelection* setPath(std::filesystem::path p);
    MenuSelection* setDisplay(std::string s);

};
class Menu {
    private:
        std::vector<MenuSelection*>::iterator selection;
        std::vector<MenuSelection*>::iterator top;
        std::vector<MenuSelection*> entries;
        std::queue<MenuSelection> queue;
        u64 scrollStartTime = 0;
        MenuScreen screen = FileBrowserScreen;
    public:
        std::filesystem::path currentDirectory;
        Menu(std::vector<MenuSelection*> entries, MenuScreen screen=FileBrowserScreen);
        Menu();
        ~Menu();
        Menu* addEntry(MenuSelection* s);
        
//        Menu* setSelections(std::vector<MenuSelection> s);
//        std::vector<MenuSelection> getSelections();
        void drawMenu();
        void refreshStrings();
        void init();
        void down();
        void pageDown();
        void up();
        void pageUp();
        void action();
        Menu* back();
        Menu* handleQueue(Builder* builder, C3D_RenderTarget* target=nullptr, Config* config =nullptr);
        bool hasQueue();
        MenuScreen getScreen() const;

};
Menu* generateHomeMenu(Menu* prev=nullptr);
Menu* generateMenu(std::filesystem::path path, Menu* prev);
Menu* generateInstalledTitlesMenu(Menu* prev);
Menu* generateSettingsMenu(Menu* prev);
bool sortMenuSelections(MenuSelection* a, MenuSelection* b);
std::string shorten(std::string s, u16 len);
